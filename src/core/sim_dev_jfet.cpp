// src/core/sim_dev_jfet.cpp - the JFETs: SPICE's (ngspice jfetload.c), Shichman-Hodges with LAMBDA and the doping
// tail B, the two gate junctions (IS, N) with their depletion charge (CGS, CGD, PB, FC), RD and RS.  Pins drain,
// gate, source.  The controlling voltages are vgs and vgd (vds = vgs - vgd); a negative vds swaps drain and source.
#include "sim_devices.h"

#include <algorithm>
#include <cmath>

namespace ohm::sim {

using namespace detail;

int JfetDevice::internalNodeCount() const { return (comp.get("rd") > 0 ? 1 : 0) + (comp.get("rs") > 0 ? 1 : 0); }

void JfetDevice::read() {
    s_ = comp.type == "PJFET" ? -1.0 : 1.0;
    // At the circuit's temperature (ngspice jfettemp.c): VTO by VTOTC, BETA by BETATCE, IS by the band gap, PB and the
    // gate capacitances by SPICE's junction rule (grading 0.5).  B's factor stays at TNOM, as in ngspice.
    const double tnom = comp.get("tnom") + kCtoK, vt = this->vt(), dt = temp - tnom;
    vto_ = comp.get("vto") - comp.get("vtotc") * dt;
    beta_ = comp.get("beta") * std::pow(1.01, comp.get("betatce") * dt);
    lambda_ = comp.get("lambda");
    b_ = comp.get("b");
    bfac_ = (1.0 - b_) / (comp.get("pb") - comp.get("vto"));
    is_ = comp.get("is") * std::exp((temp / tnom - 1.0) * 1.11 / vt);
    nVt_ = comp.get("n") * vt;
    fc_ = comp.get("fc");
    const JunctionAtT jgs = junctionAt(comp.get("pb"), comp.get("cgs"), 0.5, tnom, temp);
    pb_ = jgs.pot;
    cgs_ = jgs.cap;
    cgd_ = junctionAt(comp.get("pb"), comp.get("cgd"), 0.5, tnom, temp).cap;
    grd_ = comp.get("rd") > 0 ? 1.0 / comp.get("rd") : 0.0;
    grs_ = comp.get("rs") > 0 ? 1.0 / comp.get("rs") : 0.0;
    charged_ = cgs_ > 0 || cgd_ > 0;
    vcrit_ = criticalVoltage(is_, vt);   // ngspice limits with the plain thermal voltage
}

void JfetDevice::setup(Setup& s) {
    size_t next = 0;
    ip_[0] = comp.get("rd") > 0 ? inner[next++] : pins[0];
    ip_[1] = pins[1];
    ip_[2] = comp.get("rs") > 0 ? inner[next++] : pins[2];
    for (int k = 0; k < 3; ++k)
        for (int q = 0; q < 3; ++q) slots_[k][q] = s.slot(ip_[k], ip_[q]);
    if (ip_[0] != pins[0]) rd_ = twoTermSlots(s, pins[0], ip_[0]);
    if (ip_[2] != pins[2]) rs_ = twoTermSlots(s, pins[2], ip_[2]);
    q_ = s.states(6);   // vgs vgd of the last iteration; the G-S charge and its derivative; the G-D charge and its derivative
}

void JfetDevice::voltages(const double* x, double j[2]) const {
    auto v = [x](int u) { return u < 0 ? 0.0 : x[u]; };
    j[0] = s_ * (v(ip_[1]) - v(ip_[2]));   // vgs
    j[1] = s_ * (v(ip_[1]) - v(ip_[0]));   // vgd
}

void JfetDevice::drain(double vgs, double vgd, double& id, double& dVgs, double& dVgd) const {
    const double vds = vgs - vgd;
    const bool normal = vds >= 0;
    const double vg = normal ? vgs : vgd, vd = normal ? vds : -vds;   // the gate-to-source and drain-to-source of the conducting direction
    const double vgst = vg - vto_;
    double i = 0, gm = 0, gds = 0;
    if (vgst > 0) {
        const double betap = beta_ * (1.0 + lambda_ * vd);
        if (vgst >= vd) {   // linear
            const double apart = 2.0 * b_ + 3.0 * bfac_ * (vgst - vd), cpart = vd * (vd * (bfac_ * vd - b_) + vgst * apart);
            i = betap * cpart;
            gm = betap * vd * (apart + 3.0 * bfac_ * vgst);
            gds = betap * (vgst - vd) * apart + beta_ * lambda_ * cpart;
        } else {   // saturation
            const double bf = vgst * bfac_;
            i = betap * vgst * vgst * (b_ + bf);
            gm = betap * vgst * (2.0 * b_ + 3.0 * bf);
            gds = lambda_ * beta_ * vgst * vgst * (b_ + bf);
        }
    }
    if (normal) {   // i(vgs, vds = vgs - vgd)
        id = i;
        dVgs = gm + gds;
        dVgd = -gds;
    } else {        // -i(vgd, vsd = vgd - vgs)
        id = -i;
        dVgs = gds;
        dVgd = -(gm + gds);
    }
}

void JfetDevice::evaluate(const double j[2], bool withCharge, const Load* l, double i[3], double g[3][2]) const {
    double cgs, ggs, cgd, ggd, id, dVgs, dVgd;
    spiceJunction(j[0], is_, nVt_, cgs, ggs);
    spiceJunction(j[1], is_, nVt_, cgd, ggd);
    cgs += kGmin * j[0]; ggs += kGmin;   // as ngspice: gmin across each gate junction
    cgd += kGmin * j[1]; ggd += kGmin;
    drain(j[0], j[1], id, dVgs, dVgd);
    // into drain, gate, source; slopes by vgs, vgd
    i[0] = id - cgd;               g[0][0] = dVgs;        g[0][1] = dVgd - ggd;
    i[1] = cgs + cgd;              g[1][0] = ggs;         g[1][1] = ggd;
    i[2] = -id - cgs;              g[2][0] = -dVgs - ggs; g[2][1] = -dVgd;
    if (!withCharge || !charged_ || l == nullptr) return;
    double q = 0, c = 0;
    depletion(j[0], cgs_, pb_, 0.5, fc_, q, c);
    l->now[q_ + 2] = q;
    const double iqgs = l->integrate(q_ + 2), ags = l->ag() * c;
    q = 0; c = 0;
    depletion(j[1], cgd_, pb_, 0.5, fc_, q, c);
    l->now[q_ + 4] = q;
    const double iqgd = l->integrate(q_ + 4), agd = l->ag() * c;
    i[1] += iqgs + iqgd; g[1][0] += ags; g[1][1] += agd;
    i[2] -= iqgs;        g[2][0] -= ags;
    i[0] -= iqgd;        g[0][1] -= agd;
}

void JfetDevice::load(Load& l) {
    double j[2];
    voltages(l.x, j);
    for (int m = 0; m < 2; ++m) {
        j[m] = limitJunction(j[m], l.now[q_ + m], vt(), vcrit_, l.limited);
        l.now[q_ + m] = j[m];
    }
    double i[3], g[3][2];
    evaluate(j, l.pass->mode == Pass::Mode::Transient, &l, i, g);
    for (int k = 0; k < 3; ++k) {
        i[k] *= s_;
        g[k][0] *= s_;
        g[k][1] *= s_;
    }
    const double coef[2][3] = { { 0, s_, -s_ }, { -s_, s_, 0 } };   // vgs = vg - vs, vgd = vg - vd
    stampJunctions(l, ip_, slots_, j, i, g, coef);
    if (ip_[0] != pins[0]) addTwoTerm(l, rd_, grd_);
    if (ip_[2] != pins[2]) addTwoTerm(l, rs_, grs_);
}

double JfetDevice::current(const Load& l) const {
    if (ip_[0] != pins[0]) return grd_ * (l.v(pins[0]) - l.v(ip_[0]));
    double j[2], i[3], g[3][2];
    voltages(l.x, j);
    evaluate(j, false, nullptr, i, g);
    double id = i[0];
    if (charged_ && l.pass->mode == Pass::Mode::Transient) id -= l.now[q_ + 5];
    return s_ * id;
}

void JfetDevice::startTransient(double* prev, double* x, bool fromOperatingPoint) {
    (void) fromOperatingPoint;
    double j[2];
    voltages(x, j);
    prev[q_] = j[0];
    prev[q_ + 1] = j[1];
    double q = 0, c = 0;
    depletion(j[0], cgs_, pb_, 0.5, fc_, q, c);
    prev[q_ + 2] = q; prev[q_ + 3] = 0;
    q = 0;
    depletion(j[1], cgd_, pb_, 0.5, fc_, q, c);
    prev[q_ + 4] = q; prev[q_ + 5] = 0;
}

void JfetDevice::resetGuess(double* state) const {
    state[q_] = 0;   // a JFET conducts at vgs = 0: start there, not at the junction's critical voltage
    state[q_ + 1] = 0;
}

void JfetDevice::caps(const double* x, double& cgs, double& cgd) const {
    double j[2], q = 0;
    voltages(x, j);
    cgs = 0; cgd = 0;
    depletion(j[0], cgs_, pb_, 0.5, fc_, q, cgs);
    depletion(j[1], cgd_, pb_, 0.5, fc_, q, cgd);
}

void JfetDevice::loadAC(AcLoad& l) const {
    if (!charged_) return;
    double cgs, cgd;
    caps(l.x, cgs, cgd);
    const std::pair<int, int> ends[2] = { { 1, 2 }, { 1, 0 } };
    const double c[2] = { cgs, cgd };
    for (int k = 0; k < 2; ++k) {
        const std::complex<double> y(0.0, l.omega * c[k]);
        const int a = ends[k].first, b = ends[k].second;
        l.add(slots_[a][a], y); l.add(slots_[b][b], y); l.add(slots_[a][b], -y); l.add(slots_[b][a], -y);
    }
}

std::complex<double> JfetDevice::currentAC(const AcLoad& l, const std::complex<double>* xac) const {
    if (ip_[0] != pins[0]) return grd_ * (acV(xac, pins[0]) - acV(xac, ip_[0]));
    double j[2], i[3], g[3][2], cgs = 0, cgd = 0;
    voltages(l.x, j);
    evaluate(j, false, nullptr, i, g);
    if (charged_) caps(l.x, cgs, cgd);
    const std::complex<double> vd = acV(xac, ip_[0]), vg = acV(xac, ip_[1]), vs = acV(xac, ip_[2]);
    // device-polarity slopes times device-polarity small signals: the two signs cancel
    return g[0][0] * (vg - vs) + g[0][1] * (vg - vd) + std::complex<double>(0.0, l.omega * cgd) * (vd - vg);
}

}  // namespace ohm::sim
