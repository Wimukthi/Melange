// src/core/sim_system.cpp - the modified nodal analysis system: validation, stamping, Newton.
#include "sim_system.h"

#include "sim_devices.h"
#include "sim_wave.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace ohm::sim {

using detail::DeviceResult;
using detail::bjt;
using detail::criticalVoltage;
using detail::diode;
using detail::limitJunction;
using detail::nmos;

namespace {

constexpr double kNodeTol = 1e-6, kBranchTol = 1e-9;

/// Stamps g into A[row][col]; an index of -1 (ground) means no row, no column.
void add(std::vector<double>& A, int dim, int row, int col, double g) {
    if (row >= 0 && col >= 0) A[static_cast<size_t>(row) * dim + col] += g;
}

/// Adds v to b[row]; -1 means no row.
void addB(std::vector<double>& b, int row, double v) {
    if (row >= 0) b[row] += v;
}

const char* kindName(Kind k) {
    switch (k) {
        case Kind::R: return "resistor";
        case Kind::C: return "capacitor";
        case Kind::L: return "inductor";
        case Kind::V: return "voltage source";
        case Kind::I: return "current source";
        case Kind::D: return "diode";
        case Kind::NPN: return "NPN transistor";
        case Kind::PNP: return "PNP transistor";
        case Kind::NMOS: return "NMOS";
        case Kind::OpAmp: return "op-amp";
        case Kind::Switch: return "switch";
    }
    return "part";
}

int pinCount(Kind k) {
    switch (k) {
        case Kind::NPN:
        case Kind::PNP:
        case Kind::NMOS:
        case Kind::OpAmp:
            return 3;
        default:
            return 2;
    }
}

/// The effective resistance of a resistor or a switch.
double resistanceOf(const Component& c) {
    return c.kind == Kind::Switch ? (c.closed ? kClosed : kOpen) : c.value;
}

/// Junction voltages of a device from node voltages, with the polarity of the device.
/// Diode: [vAnode - vCathode].  NPN: [vbe, vbc].  PNP: [-(vbe), -(vbc)].  NMOS: [vgs, vds].
/// Returns the number of junctions.
int junctionVoltages(const Device& d, const std::vector<double>& x, double j[2]) {
    const auto vPin = [&d, &x](int k) { return d.p[k] >= 0 ? x[d.p[k]] : 0.0; };
    switch (d.c.kind) {
        case Kind::D:
            j[0] = vPin(0) - vPin(1);
            return 1;
        case Kind::NPN:
            j[0] = vPin(1) - vPin(2);  // vbe
            j[1] = vPin(1) - vPin(0);  // vbc
            return 2;
        case Kind::PNP:
            j[0] = vPin(2) - vPin(1);  // -(vbe)
            j[1] = vPin(0) - vPin(1);  // -(vbc)
            return 2;
        case Kind::NMOS:
            j[0] = vPin(1) - vPin(2);  // vgs
            j[1] = vPin(0) - vPin(2);  // vds
            return 2;
        default:
            return 0;
    }
}

/// Stamps a nonlinear device: the currents into the pins become a companion conductance between the
/// junction voltage endpoints plus a fixed current source, and the remainder moves to the right side.
/// coef[m][q] is the coefficient of pin q in junction voltage m.
void stampDevice(const Device& d, const DeviceResult& r, int npins, int njunctions, const double coef[3][3],
                 const double jv[2], int dim, std::vector<double>& A, std::vector<double>& b) {
    for (int k = 0; k < npins; ++k) {
        double ieq = r.i[k];
        for (int m = 0; m < njunctions; ++m) ieq -= r.g[k][m] * jv[m];
        for (int m = 0; m < njunctions; ++m)
            for (int q = 0; q < npins; ++q)
                if (coef[m][q] != 0.0) add(A, dim, d.p[k], d.p[q], r.g[k][m] * coef[m][q]);
        addB(b, d.p[k], -ieq);
    }
}

}  // namespace

void validateComponent(const Component& comp) {
    const std::string id = comp.id;
    if (comp.nodes.size() != static_cast<size_t>(pinCount(comp.kind)))
        throw CircuitError(id + ": a " + kindName(comp.kind) + " needs " + std::to_string(pinCount(comp.kind)) +
                           " pins, got " + std::to_string(comp.nodes.size()));
    const double v = comp.value;
    if (!std::isfinite(v)) throw CircuitError(id + ": value must be a finite number");
    if (!std::isfinite(comp.ic)) throw CircuitError(id + ": the initial condition must be a finite number");
    if ((comp.kind == Kind::R || comp.kind == Kind::C || comp.kind == Kind::L) && !(v > 0))
        throw CircuitError(id + ": the " + kindName(comp.kind) + " value must be positive");
    const Wave& w = comp.wave;
    if (!std::isfinite(w.offset) || !std::isfinite(w.amplitude) || !std::isfinite(w.freq) ||
        !std::isfinite(w.phaseDeg) || !std::isfinite(w.duty))
        throw CircuitError(id + ": waveform values must be finite");
    // Every remaining number a part uses must be finite; the comparisons below also reject NaN,
    // because every comparison with NaN is false.
    switch (comp.kind) {
        case Kind::D:
            if (!std::isfinite(comp.is) || !std::isfinite(comp.n) || !(comp.is > 0) || !(comp.n > 0))
                throw CircuitError(id + ": the diode saturation current and emission coefficient must be positive");
            break;
        case Kind::NPN:
        case Kind::PNP:
            if (!std::isfinite(comp.is) || !std::isfinite(comp.beta) || !std::isfinite(comp.betaR) ||
                !(comp.is > 0) || !(comp.beta > 0) || !(comp.betaR > 0))
                throw CircuitError(id + ": the saturation current, beta and betaR must be positive");
            break;
        case Kind::NMOS:
            if (!std::isfinite(comp.vth) || !std::isfinite(comp.kp) || !(comp.kp > 0))
                throw CircuitError(id + ": vth must be finite and kp positive");
            break;
        case Kind::OpAmp:
            if (!std::isfinite(comp.gain) || !std::isfinite(comp.vmax) || !std::isfinite(comp.vmin) ||
                !(comp.gain > 0) || !(comp.vmin < comp.vmax))
                throw CircuitError(id + ": the op-amp gain must be positive and vmin below vmax");
            break;
        default:
            break;
    }
}

System::System(const Circuit& c) {
    for (const Component& comp : c.components) validateComponent(comp);
    for (size_t i = 0; i < c.components.size(); ++i)
        for (size_t j = i + 1; j < c.components.size(); ++j)
            if (c.components[i].id == c.components[j].id)
                throw CircuitError("Two parts named " + c.components[i].id);

    nodeIndex["0"] = -1;
    bool groundUsed = false;
    devices.reserve(c.components.size());
    for (const Component& comp : c.components) {
        Device d;
        d.c = comp;
        for (int k = 0; k < pinCount(comp.kind); ++k) {
            if (comp.nodes[k] == "0") {
                d.p[k] = -1;
                groundUsed = true;
            } else {
                auto it = nodeIndex.find(comp.nodes[k]);
                if (it == nodeIndex.end()) {
                    it = nodeIndex.emplace(comp.nodes[k], nodes_).first;
                    ++nodes_;
                }
                d.p[k] = it->second;
            }
        }
        deviceIndex[comp.id] = static_cast<int>(devices.size());
        devices.push_back(std::move(d));
    }
    if (!groundUsed) throw CircuitError("The circuit does not use the ground node \"0\"");

    int brCount = 0;
    for (Device& d : devices)
        if (d.c.kind == Kind::V || d.c.kind == Kind::L || d.c.kind == Kind::OpAmp) {
            d.br = nodes_ + brCount;
            ++brCount;
        }
    dim_ = nodes_ + brCount;
    A_.assign(static_cast<size_t>(dim_) * dim_, 0.0);
    b_.assign(dim_, 0.0);
}

void System::stamp(const Pass& p, const std::vector<double>& x, std::vector<double>& A, std::vector<double>& b,
                   bool& limited) {
    const int n = dim_;
    std::fill(A.begin(), A.end(), 0.0);
    std::fill(b.begin(), b.end(), 0.0);
    for (int k = 0; k < nodes_; ++k) add(A, n, k, k, p.gmin);  // every node leaks to ground
    if (p.anchorX)
        for (int k = 0; k < nodes_; ++k) { add(A, n, k, k, p.anchorG); addB(b, k, p.anchorG * (*p.anchorX)[k]); }
    for (Device& d : devices) {
        const int a = d.p[0], c = d.p[1];
        switch (d.c.kind) {
            case Kind::R:
            case Kind::Switch: {
                const double g = 1.0 / resistanceOf(d.c);
                add(A, n, a, a, g);
                add(A, n, c, c, g);
                add(A, n, a, c, -g);
                add(A, n, c, a, -g);
                break;
            }
            case Kind::C: {
                if (p.mode == Pass::Mode::DC) break;  // open in DC
                const double g = p.trapezoidal ? 2.0 * d.c.value / p.h : d.c.value / p.h;
                const double ieq = p.trapezoidal ? -g * d.v0 - d.i0 : -g * d.v0;
                add(A, n, a, a, g);
                add(A, n, c, c, g);
                add(A, n, a, c, -g);
                add(A, n, c, a, -g);
                addB(b, a, -ieq);  // the current g*v + ieq flows from a to b
                addB(b, c, ieq);
                break;
            }
            case Kind::V: {
                const double v = p.sourceScale * waveAt(d.c.wave, p.t);
                add(A, n, a, d.br, 1.0);
                add(A, n, c, d.br, -1.0);
                add(A, n, d.br, a, 1.0);
                add(A, n, d.br, c, -1.0);
                addB(b, d.br, v);
                break;
            }
            case Kind::I: {
                const double i = p.sourceScale * waveAt(d.c.wave, p.t);
                addB(b, a, -i);
                addB(b, c, i);
                break;
            }
            case Kind::L: {
                add(A, n, a, d.br, 1.0);
                add(A, n, c, d.br, -1.0);
                add(A, n, d.br, a, 1.0);
                add(A, n, d.br, c, -1.0);
                if (p.mode == Pass::Mode::DC) {
                    // va - vb = 0; the right side is already zero
                } else if (p.trapezoidal) {
                    const double k = 2.0 * d.c.value / p.h;
                    add(A, n, d.br, d.br, -k);
                    addB(b, d.br, -k * d.i0 - d.v0);
                } else {
                    const double k = d.c.value / p.h;
                    add(A, n, d.br, d.br, -k);
                    addB(b, d.br, -k * d.i0);
                }
                break;
            }
            case Kind::OpAmp: {
                const int o = d.p[0], ip = d.p[1], im = d.p[2];
                add(A, n, o, d.br, 1.0);  // the branch current leaves the output node inside the op-amp
                add(A, n, d.br, o, 1.0);
                const double diff = (ip >= 0 ? x[ip] : 0.0) - (im >= 0 ? x[im] : 0.0);
                if (p.snapOpAmps) {
                    // Positive feedback (comparators, relaxation oscillators) makes Newton jump for ever
                    // between the linear region and a limit; with snapOpAmps the output sits at the rail
                    // its inputs demand in every iteration, never in the linear region.
                    addB(b, d.br, diff > 0 ? d.c.vmax : d.c.vmin);
                } else {
                    const double want = d.c.gain * diff;
                    if (want >= d.c.vmin && want <= d.c.vmax) {
                        add(A, n, d.br, ip, -d.c.gain);
                        add(A, n, d.br, im, d.c.gain);
                    } else {
                        addB(b, d.br, want < d.c.vmin ? d.c.vmin : d.c.vmax);
                    }
                }
                break;
            }
            case Kind::D:
            case Kind::NPN:
            case Kind::PNP:
            case Kind::NMOS: {
                double j[2] = {0, 0};
                const int nj = junctionVoltages(d, x, j);
                const double nVt = d.c.kind == Kind::D ? d.c.n * kVt : kVt;
                if (d.c.kind != Kind::NMOS) {
                    const double vcrit = criticalVoltage(d.c.is, nVt);
                    for (int m = 0; m < nj; ++m) {
                        j[m] = limitJunction(j[m], d.j[m], nVt, vcrit, limited);
                        d.j[m] = j[m];
                    }
                }
                DeviceResult r;
                double coef[3][3] = {};
                int npins = 2;
                if (d.c.kind == Kind::D) {
                    r = diode(j[0], d.c.is, nVt);
                    coef[0][0] = 1;
                    coef[0][1] = -1;
                } else if (d.c.kind == Kind::NPN || d.c.kind == Kind::PNP) {
                    r = bjt(j[0], j[1], d.c.is, d.c.beta, d.c.betaR, d.c.kind == Kind::PNP);
                    npins = 3;
                    if (d.c.kind == Kind::NPN) {
                        coef[0][1] = 1;  coef[0][2] = -1;  // vbe = vb - ve
                        coef[1][0] = -1; coef[1][1] = 1;   // vbc = vb - vc
                    } else {
                        coef[0][1] = -1; coef[0][2] = 1;   // vbe = ve - vb
                        coef[1][0] = 1;  coef[1][1] = -1;  // vbc = vc - vb
                    }
                } else {
                    r = nmos(j[0], j[1], d.c.vth, d.c.kp);
                    npins = 3;
                    coef[0][1] = 1;  coef[0][2] = -1;  // vgs = vg - vs
                    coef[1][0] = 1;  coef[1][2] = -1;  // vds = vd - vs
                }
                stampDevice(d, r, npins, nj, coef, j, n, A, b);
                break;
            }
        }
    }
}

bool System::newton(const Pass& p, std::vector<double>& x, int maxIterations, bool throwSingular) {
    for (int it = 0; it < maxIterations; ++it) {
        bool limited = false;
        stamp(p, x, A_, b_, limited);
        if (!solveDense(A_, b_, dim_)) {
            if (throwSingular)
                throw CircuitError("The circuit cannot be solved: voltage sources, inductors or op-amp "
                                   "outputs may form a loop without resistance");
            return false;
        }
        bool converged = !limited;
        for (int k = 0; k < dim_ && converged; ++k) {
            const double dx = std::fabs(b_[k] - x[k]);
            const double tol = (k < nodes_ ? kNodeTol : kBranchTol) + 1e-6 * std::fabs(x[k]);
            if (dx > tol) converged = false;
        }
        x = b_;
        if (converged) return true;
    }
    return false;
}

double System::current(const Device& d, const std::vector<double>& x, const Pass& p) const {
    const int a = d.p[0], b = d.p[1];
    const double va = a >= 0 ? x[a] : 0.0, vb = b >= 0 ? x[b] : 0.0;
    switch (d.c.kind) {
        case Kind::R:
        case Kind::Switch:
            return (va - vb) / resistanceOf(d.c);
        case Kind::C:
            return p.mode == Pass::Mode::DC ? 0.0 : d.i0;
        case Kind::L:
        case Kind::V:
            return x[d.br];
        case Kind::I:
            return p.sourceScale * waveAt(d.c.wave, p.t);
        case Kind::OpAmp:
            return -x[d.br];
        default: {
            double j[2] = {0, 0};
            junctionVoltages(d, x, j);
            if (d.c.kind == Kind::D) return diode(j[0], d.c.is, d.c.n * kVt).i[0];
            if (d.c.kind == Kind::NMOS) return nmos(j[0], j[1], d.c.vth, d.c.kp).i[0];
            return bjt(j[0], j[1], d.c.is, d.c.beta, d.c.betaR, d.c.kind == Kind::PNP).i[0];
        }
    }
}

void System::resetJunctions() {
    for (Device& d : devices) {
        if (d.c.kind == Kind::NMOS) continue;
        const double nVt = d.c.kind == Kind::D ? d.c.n * kVt : kVt;
        const double vcrit = criticalVoltage(d.c.is, nVt);
        for (int m = 0; m < 2; ++m) d.j[m] = vcrit;
    }
}

}  // namespace ohm::sim