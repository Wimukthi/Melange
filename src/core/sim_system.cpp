// src/core/sim_system.cpp - the modified nodal analysis system: numbering, loading and Newton.
#include "sim_system.h"

#include "sim_devices.h"
#include "sim_digital.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <utility>

namespace ohm::sim {
namespace {

constexpr double kNodeTol = 1e-6, kBranchTol = 1e-9;

}  // namespace

System::System(const Circuit& circuit) {
    bool hasX = false;
    for (const Component& comp : circuit.components) hasX = hasX || comp.type == "X";
    const Circuit flat = hasX ? flatten(circuit) : Circuit();
    const Circuit& c = hasX ? flat : circuit;
    for (const Component& comp : c.components) {
        const std::string error = checkComponent(comp);
        if (!error.empty()) throw CircuitError(error);
    }
    if (!(c.temp > -kCtoK && c.temp < 1000)) throw CircuitError("The circuit temperature must be above -273.15 C and below 1000 C");
    for (size_t i = 0; i < c.components.size(); ++i)
        for (size_t j = i + 1; j < c.components.size(); ++j)
            if (c.components[i].id == c.components[j].id)
                throw CircuitError("Two parts named " + c.components[i].id);

    nodeIndex["0"] = -1;
    std::vector<std::string> nodeNames;
    bool groundUsed = false;
    devices.reserve(c.components.size());
    for (const Component& comp : c.components) {
        std::unique_ptr<Device> d = makeDevice(comp);
        d->temp = c.temp + kCtoK;
        for (const std::string& node : comp.nodes) {
            if (node == "0") {
                d->pins.push_back(-1);
                groundUsed = true;
            } else {
                auto it = nodeIndex.find(node);
                if (it == nodeIndex.end()) {
                    nodeNames.push_back(node);
                    it = nodeIndex.emplace(node, nodes_).first;
                    ++nodes_;
                }
                d->pins.push_back(it->second);
            }
        }
        deviceIndex[comp.id] = static_cast<int>(devices.size());
        devices.push_back(std::move(d));
    }
    if (!groundUsed) throw CircuitError("The circuit does not use the ground node \"0\"");

    outer_ = nodes_;
    for (std::unique_ptr<Device>& d : devices) {   // the internal nodes, after the circuit's own
        const int count = d->internalNodeCount();
        d->inner.resize(static_cast<size_t>(count));
        for (int k = 0; k < count; ++k) {
            d->inner[static_cast<size_t>(k)] = nodes_++;
            nodeNames.push_back(d->comp.id + " (inside)");
        }
    }
    int branch = 0;
    for (std::unique_ptr<Device>& d : devices) {
        const int count = d->branchCount();
        d->branches.resize(static_cast<size_t>(count));
        for (int k = 0; k < count; ++k) d->branches[static_cast<size_t>(k)] = nodes_ + branch++;
    }
    dim_ = nodes_ + branch;

    unknownNames.reserve(static_cast<size_t>(dim_));
    for (int k = 0; k < nodes_; ++k) unknownNames.push_back("node " + nodeNames[static_cast<size_t>(k)]);
    for (const std::unique_ptr<Device>& d : devices)
        for (int k = 0; k < static_cast<int>(d->branches.size()); ++k)
            unknownNames.push_back("the current of " + d->comp.id);

    pattern_ = std::make_unique<Pattern>(dim_);
    rhs_.assign(static_cast<size_t>(dim_), 0.0);
    lastMove_.assign(static_cast<size_t>(dim_), 0.0);
    scale_.assign(static_cast<size_t>(dim_), 0.0);
    diag_.resize(static_cast<size_t>(nodes_));
    for (int k = 0; k < nodes_; ++k) diag_[static_cast<size_t>(k)] = pattern_->slot(k, k);

    for (std::unique_ptr<Device>& d : devices) d->link(*this);
    for (const std::unique_ptr<Device>& d : devices)
        if ((d->logic() != nullptr || d->micro() != nullptr) && !digital) digital = std::make_shared<Digital>(*this);
    int stateCount = 0;
    Setup setup(*pattern_, stateCount);
    for (std::unique_ptr<Device>& d : devices) {
        d->read();
        d->setup(setup);
    }
    // The sparse LU is made after every device has asked for its slots: its values() has exactly
    // one entry per slot of the finished pattern.
    lu_ = std::make_unique<SparseLU<double>>(*pattern_);
    now.assign(static_cast<size_t>(stateCount), 0.0);
    prev.assign(static_cast<size_t>(stateCount), 0.0);
    if (digital) digital->ready(static_cast<size_t>(dim_));
}

void System::load(const Pass& p, const std::vector<double>& x, bool& limited) {
    matrix().clear();
    std::fill(rhs_.begin(), rhs_.end(), 0.0);
    double* const A = matrix().values().data();
    for (int k = 0; k < nodes_; ++k) {
        A[static_cast<size_t>(diag_[static_cast<size_t>(k)])] += p.gmin;  // every node leaks to ground
        if (p.anchorX != nullptr) {
            A[static_cast<size_t>(diag_[static_cast<size_t>(k)])] += p.anchorG;
            rhs_[static_cast<size_t>(k)] += p.anchorG * (*p.anchorX)[static_cast<size_t>(k)];
        }
    }
    Load l;
    l.pass = &p;
    l.x = x.data();
    l.A = A;
    l.rhs = rhs_.data();
    l.now = now.data();
    l.prev = prev.data();
    l.prev2 = prev2.data();
    l.limited = false;
    for (std::unique_ptr<Device>& d : devices) d->load(l);
    if (!noiseRhs.empty() && p.mode == Pass::Mode::Transient)
        for (size_t k = 0; k < noiseRhs.size(); ++k) rhs_[k] += noiseRhs[k];
    limited = l.limited;
}

bool System::newton(const Pass& p, std::vector<double>& x, int maxIterations, bool throwSingular) {
    // Behavioural sources have corners (min, max), and the two sides of one can send Newton to each other for ever.
    // With p.search, a run that has not settled after kWait iterations is watched.  When a step turns back on the one before, the
    // solution is sought between their ends by bisection: every next step may go half as far as the one before, in
    // the direction Newton gives.  After kHalvings the search has ended and the steps are whole again until the next
    // turn.  A run that turned back once gets more iterations.
    constexpr int kWait = 12, kHalvings = 24;
    // In a step of picoseconds a capacitor's C / h times its rounded voltage is noise that no iteration removes: the
    // currents may then differ by up to 100 times more (1e-7 A, what the step control allows as an error anyway).
    const double branchTol = p.mode == Pass::Mode::Transient && p.h > 0 ? kBranchTol * (1.0 + std::min(99.0, 1e-11 / p.h)) : kBranchTol;
    double reach = 0;           // the length allowed, in the units of scale_
    int halvings = kHalvings;   // of the present search; kHalvings: there is none
    bool turned = false;
    // Only linear parts (and no gates): the first solve is the solution, a second would only confirm it.  Asked at
    // every run, as update() may give a part a nonlinear option.
    bool linear = !digital;
    for (size_t d = 0; d < devices.size() && linear; ++d) linear = devices[d]->linear();
    for (int it = 0; it < (turned ? 4 * maxIterations : maxIterations); ++it) {
        bool limited = false;
        load(p, x, limited);
        if (!matrix().factor()) {
            if (!throwSingular) return false;
            const int k = matrix().singularUnknown();
            throw CircuitError(k >= 0
                                   ? unknownNames[static_cast<size_t>(k)] +
                                         " cannot be solved: voltage sources, inductors or op-amp outputs may "
                                         "form a loop without resistance"
                                   : "The circuit cannot be solved: an unknown has no pivot");
        }
        matrix().solve(rhs_);  // rhs_ becomes the solution of this iteration
        bool converged = !limited;
        for (int k = 0; k < dim_ && converged && !linear; ++k) {
            const double tol =
                (k < nodes_ ? kNodeTol : branchTol) + 1e-6 * std::fabs(x[static_cast<size_t>(k)]);
            // Written as !(<=) so that a NaN never passes for converged.
            if (!(std::fabs(rhs_[static_cast<size_t>(k)] - x[static_cast<size_t>(k)]) <= tol)) converged = false;
        }
        for (int k = 0; k < dim_; ++k)   // an overflow (an expression's exp, a division by 0) ends this Newton run
            if (!std::isfinite(rhs_[static_cast<size_t>(k)])) return false;
        if (p.search && !converged && it >= kWait - 1) {
            const bool searching = halvings < kHalvings;
            double dot = 0, now2 = 0, last2 = 0;
            for (size_t u = 0; u < x.size(); ++u) {
                // Relative changes, so that the branch currents count as the voltages do; one scale for a whole search.
                if (!searching) scale_[u] = 1.0 / (1e-3 + std::fabs(x[u]) + std::fabs(rhs_[u]));
                const double d = (rhs_[u] - x[u]) * scale_[u], before = lastMove_[u] * scale_[u];
                dot += d * before;
                now2 += d * d;
                last2 += before * before;
            }
            const double length = std::sqrt(now2);
            if (!searching && it >= kWait && dot < -0.2 * length * std::sqrt(last2)) {
                halvings = 0;
                reach = std::sqrt(last2);
                turned = true;
            }
            double part = 1.0;
            if (halvings < kHalvings) {
                ++halvings;
                reach *= 0.5;
                if (length > reach) part = reach / length;
            }
            for (size_t u = 0; u < x.size(); ++u) {
                lastMove_[u] = part * (rhs_[u] - x[u]);
                x[u] += lastMove_[u];
            }
        } else {
            x = rhs_;
        }
        if (converged) {
            // The device state (charges, fluxes and their derivatives, junction voltages) was written by the load
            // at the guess, not at the solution just accepted.  One more load at the solution makes them agree;
            // without it trapezoidal integration feeds the difference back and doubles it on every step, up to
            // the convergence tolerance.  The matrix this load builds is not used.
            bool unused = false;
            load(p, x, unused);
            return true;
        }
    }
    return false;
}

double System::current(const Device& d, const std::vector<double>& x, const Pass& p) const {
    Load l;
    l.pass = &p;
    l.x = x.data();
    l.now = const_cast<double*>(now.data());
    l.prev = const_cast<double*>(prev.data());
    return d.current(l);
}

void System::resetGuess() {
    for (std::unique_ptr<Device>& d : devices) d->resetGuess(now.data());
}

void System::startTransient(std::vector<double>& x, bool fromOperatingPoint) {
    for (std::unique_ptr<Device>& d : devices) d->startTransient(prev.data(), x.data(), fromOperatingPoint);
    now = prev;
    prev2 = prev;
}

}  // namespace ohm::sim