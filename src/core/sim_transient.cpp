// src/core/sim_transient.cpp - the live transient simulation: fixed step, trapezoidal with backward Euler
// for the first step and for the step after a change; failed steps are retried as backward Euler substeps.
#include "circuit.h"
#include "sim_devices.h"
#include "sim_settle.h"
#include "sim_snap.h"
#include "sim_system.h"

#include <cmath>
#include <memory>
#include <utility>

namespace ohm {

namespace {

struct State {
    explicit State(const Circuit& c)
        : sys(c), x(static_cast<size_t>(sys.dim()), 0.0), saveX(x), stepX(x),
          saveV0(sys.devices.size(), 0.0), saveI0(sys.devices.size(), 0.0),
          saveJ(sys.devices.size() * 2, 0.0), stepJ(sys.devices.size() * 2, 0.0) {
        for (sim::Device& d : sys.devices) {
            if (d.c.kind == Kind::C) {
                d.v0 = d.c.ic;
                d.i0 = 0.0;
                // The simulation starts from the ic values: put the initial capacitor voltage into
                // the guess x as well, so the first stamp sees the real starting state and not a
                // flat zero that hides it.
                if (d.p[0] >= 0) x[static_cast<size_t>(d.p[0])] = d.c.ic;
                if (d.p[1] >= 0) x[static_cast<size_t>(d.p[1])] = 0.0;
            } else if (d.c.kind == Kind::L) {
                d.v0 = 0.0;
                d.i0 = d.c.ic;
            }
            if (d.c.kind == Kind::OpAmp) opAmps = true;
        }
    }

    void save() {
        saveX = x;
        for (size_t i = 0; i < sys.devices.size(); ++i) {
            saveV0[i] = sys.devices[i].v0;
            saveI0[i] = sys.devices[i].i0;
            saveJ[2 * i] = sys.devices[i].j[0];
            saveJ[2 * i + 1] = sys.devices[i].j[1];
        }
        savedTime = time;
    }

    void restore() {
        x = saveX;
        for (size_t i = 0; i < sys.devices.size(); ++i) {
            sys.devices[i].v0 = saveV0[i];
            sys.devices[i].i0 = saveI0[i];
            sys.devices[i].j[0] = saveJ[2 * i];
            sys.devices[i].j[1] = saveJ[2 * i + 1];
        }
        time = savedTime;
    }

    /// One step of size h; backwardEuler picks the stiff integration.  True when it converged.
    /// `mayFlip` also looks for a state far from the present one, see sim_settle.h.
    bool runStep(double h, bool backwardEuler, bool mayFlip = false) {
        sim::Pass p;
        p.mode = sim::Pass::Mode::Transient;
        p.t = time + h;  // sources are evaluated at the end of the step
        p.h = h;
        p.trapezoidal = !backwardEuler;
        p.gmin = sim::kGmin;
        p.sourceScale = 1;
        stepX = x;  // the starting state, for the op-amp snap retry below
        for (size_t i = 0; i < sys.devices.size(); ++i) {
            stepJ[2 * i] = sys.devices[i].j[0];
            stepJ[2 * i + 1] = sys.devices[i].j[1];
        }
        bool ok = sys.newton(p, x, 50, false);
        // Positive feedback can make Newton jump for ever between the linear region and a limit:
        // try again from the starting state with every op-amp at a rail, and accept the result
        // only when it is a true solution.
        if (!ok && opAmps) ok = sim::snapRetry(sys, p, x, stepX, stepJ, 50, false);
        if (!ok && mayFlip) {
            x = stepX;
            for (size_t i = 0; i < sys.devices.size(); ++i) { sys.devices[i].j[0] = stepJ[2 * i]; sys.devices[i].j[1] = stepJ[2 * i + 1]; }
            ok = sim::settle(sys, p, x, settleBuffers);
        }
        if (!ok) return false;
        // Accept: the state of every C and L moves to the end of the step.
        for (sim::Device& d : sys.devices) {
            const double va = d.p[0] >= 0 ? x[static_cast<size_t>(d.p[0])] : 0.0;
            const double vb = d.p[1] >= 0 ? x[static_cast<size_t>(d.p[1])] : 0.0;
            const double v1 = va - vb;
            if (d.c.kind == Kind::C) {
                const double g = backwardEuler ? d.c.value / h : 2.0 * d.c.value / h;
                d.i0 = backwardEuler ? g * (v1 - d.v0) : g * (v1 - d.v0) - d.i0;
                d.v0 = v1;
            } else if (d.c.kind == Kind::L) {
                d.v0 = v1;
                d.i0 = x[static_cast<size_t>(d.br)];
            }
        }
        time += h;
        return true;
    }

    /// The same span of time as `count` backward Euler substeps.
    bool runSubsteps(double h, int count, bool mayFlip) {
        for (int k = 0; k < count; ++k)
            if (!runStep(h / static_cast<double>(count), true, mayFlip)) return false;
        return true;
    }

    sim::System sys;
    std::vector<double> x, saveX, stepX, saveV0, saveI0, saveJ, stepJ;
    double time = 0, savedTime = 0;
    long long stepCount = 0;
    sim::SettleBuffers settleBuffers;
    bool opAmps = false;
    bool beNext = true;  // the first step, and the step after update(), is backward Euler
};

}  // namespace

struct Simulator::Impl {
    Impl(const Circuit& c, double step) : st(c), dt(step) {
        if (!(dt > 0) || !std::isfinite(dt)) throw CircuitError("The time step must be a positive number");
    }
    State st;
    double dt;
};

Simulator::Simulator(const Circuit& c, double dt) : p(std::make_unique<Impl>(c, dt)) {}

Simulator::~Simulator() = default;
Simulator::Simulator(Simulator&&) noexcept = default;
Simulator& Simulator::operator=(Simulator&&) noexcept = default;

void Simulator::step() {
    State& st = p->st;
    st.save();
    const bool be = st.beNext;
    st.beNext = false;
    if (st.runStep(p->dt, be)) {
        ++st.stepCount;
        st.time = static_cast<double>(st.stepCount) * p->dt;  // no sum of small numbers
        return;
    }
    st.restore();
    if (st.runSubsteps(p->dt, 8, true)) {
        ++st.stepCount;
        st.time = static_cast<double>(st.stepCount) * p->dt;
        return;
    }
    st.restore();
    if (st.runSubsteps(p->dt, 64, true)) {
        ++st.stepCount;
        st.time = static_cast<double>(st.stepCount) * p->dt;
        return;
    }
    st.restore();  // a step that fails for good leaves no half-finished state behind
    throw CircuitError("The simulation step did not converge; try a smaller time step");
}

double Simulator::time() const { return static_cast<double>(p->st.stepCount) * p->dt; }

double Simulator::voltage(const std::string& node) const {
    const auto& sys = p->st.sys;
    auto it = sys.nodeIndex.find(node);
    if (it == sys.nodeIndex.end()) throw CircuitError("There is no node named " + node);
    return it->second >= 0 ? p->st.x[static_cast<size_t>(it->second)] : 0.0;
}

double Simulator::current(const std::string& id) const {
    const auto& sys = p->st.sys;
    auto it = sys.deviceIndex.find(id);
    if (it == sys.deviceIndex.end()) throw CircuitError("There is no part named " + id);
    const sim::Device& d = sys.devices[static_cast<size_t>(it->second)];
    sim::Pass pass;
    pass.mode = sim::Pass::Mode::Transient;
    pass.t = p->st.time;
    pass.h = p->dt;
    pass.trapezoidal = true;
    pass.gmin = sim::kGmin;
    pass.sourceScale = 1;
    return sys.current(d, p->st.x, pass);
}

void Simulator::update(const Component& changed) {
    State& st = p->st;
    auto it = st.sys.deviceIndex.find(changed.id);
    if (it == st.sys.deviceIndex.end()) throw CircuitError("There is no part named " + changed.id);
    sim::Device& d = st.sys.devices[static_cast<size_t>(it->second)];
    if (d.c.kind != changed.kind) throw CircuitError(changed.id + ": an update must keep the kind of the part");
    if (d.c.nodes != changed.nodes) throw CircuitError(changed.id + ": an update must keep the nodes of the part");
    sim::validateComponent(changed);
    d.c = changed;  // the state, the junction voltages and the indices carry on
    st.beNext = true;
}

}  // namespace ohm