// src/core/sim_dev_mos.cpp - the NMOS, level 1: Id = kp/2 * (Vgs - Vth)^2 in saturation.
// A negative vds means drain and source are swapped and the currents come out negated accordingly.
#include "sim_devices.h"

namespace ohm::sim {
namespace {

/// The current into the pins and the derivatives with respect to vgs and vds.
struct MosResult {
    double i[3] = { 0, 0, 0 };
    double g[3][2] = { { 0, 0 }, { 0, 0 }, { 0, 0 } };
};

MosResult nmosEquation(double vgs, double vds, double vth, double kp) {
    MosResult r;
    if (vds < 0.0) {
        // Drain and source are swapped: evaluate as if the pins were {s, g, d} and negate.
        const MosResult s = nmosEquation(vgs - vds, -vds, vth, kp);
        r.i[0] = -s.i[0];  // into the real drain
        r.i[2] = s.i[0];  // into the real source
        // vgs' = vgs - vds and vds' = -vds, so the chain rule gives:
        r.g[0][0] = -s.g[0][0];
        r.g[0][1] = s.g[0][0] + s.g[0][1];
        r.g[2][0] = s.g[0][0];
        r.g[2][1] = -(s.g[0][0] + s.g[0][1]);
        return r;
    }
    const double vov = vgs - vth;
    if (vov <= 0.0) return r;  // cutoff: no current, no conductance
    double id = 0, didvgs = 0, didvds = 0;
    if (vds < vov) {  // triode
        id = kp * (vov - vds * 0.5) * vds;
        didvgs = kp * vds;
        didvds = kp * (vov - vds);
    } else {  // saturation
        id = kp * 0.5 * vov * vov;
        didvgs = kp * vov;
        didvds = 0.0;
    }
    r.i[0] = id;  // into the drain
    r.i[2] = -id;  // into the source
    r.g[0][0] = didvgs;
    r.g[0][1] = didvds;
    r.g[2][0] = -didvgs;
    r.g[2][1] = -didvds;
    return r;
}

}  // namespace

void MosDevice::read() {
    vth_ = comp.get("vth");
    kp_ = comp.get("kp");
}

void MosDevice::setup(Setup& s) {
    for (int k = 0; k < 3; ++k)
        for (int q = 0; q < 3; ++q) slots_[k][q] = s.slot(pins[k], pins[q]);
}

void MosDevice::load(Load& l) {
    const double j[2] = { l.v(pins[1]) - l.v(pins[2]), l.v(pins[0]) - l.v(pins[2]) };  // vgs, vds
    const MosResult r = nmosEquation(j[0], j[1], vth_, kp_);
    const double coef[2][3] = { { 0, 1, -1 }, { 1, 0, -1 } };  // vgs = vg - vs, vds = vd - vs
    detail::stampJunctions(l, pins.data(), slots_, j, r.i, r.g, coef);
}

double MosDevice::current(const Load& l) const {
    const double j[2] = { l.v(pins[1]) - l.v(pins[2]), l.v(pins[0]) - l.v(pins[2]) };
    return nmosEquation(j[0], j[1], vth_, kp_).i[0];
}

std::complex<double> MosDevice::currentAC(const AcLoad& l, const std::complex<double>* xac) const {
    const double j[2] = { l.v(pins[1]) - l.v(pins[2]), l.v(pins[0]) - l.v(pins[2]) };
    const MosResult r = nmosEquation(j[0], j[1], vth_, kp_);
    const std::complex<double> dj[2] = { detail::acV(xac, pins[1]) - detail::acV(xac, pins[2]),  // vgs
                                         detail::acV(xac, pins[0]) - detail::acV(xac, pins[2]) };  // vds
    return r.g[0][0] * dj[0] + r.g[0][1] * dj[1];
}

}  // namespace ohm::sim