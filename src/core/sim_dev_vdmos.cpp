// src/core/sim_dev_vdmos.cpp - the vertical power MOSFET, SPICE's VDMOS (the equations of ngspice's vdmosload.c):
// a level-1 channel with a smooth subthreshold turn-on (KSUBTHRES), field-dependent mobility (THETA) and a linear
// region of its own (MTRIODE); a constant gate-source capacitance and a gate-drain one that falls from CGDMAX to CGDMIN
// as the drain rises, which makes the Miller plateau; the body diode from the source to the drain outside RD and
// RS, with RB, its depletion and recovery charge and the breakdown at BV; quasi-saturation (RQ, VQ).
// The gate-drain charge is the exact integral of its capacitance, so no charge is lost from step to step.
#include "sim_dev_vdmos.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ohm::sim {

using namespace detail;

namespace {

/// exp(x), continued as a straight line above x = 300: the models of wide body diodes have an IS of 1e-60.
double bigExp(double x, double& slope) {
    constexpr double kCap = 300.0;
    slope = std::exp(std::min(x, kCap));
    return x < kCap ? slope : slope * (1.0 + x - kCap);
}

}  // namespace

int VdmosDevice::internalNodeCount() const {
    int n = drainNode() ? 1 : 0;
    for (const char* r : { "rg", "rs", "rb" }) n += comp.get(r) > 0 ? 1 : 0;
    return n;
}

void VdmosDevice::read() {
    const auto p = [this](const char* name) { return comp.get(name); };
    s_ = comp.type == "PVDMOS" ? -1.0 : 1.0;
    const double tnom = p("tnom") + kCtoK, ratio = temp / tnom, dt = temp - tnom, par = p("parallel");
    const auto poly = [&](const char* one, const char* two) { return std::max(1.0 + p(one) * dt + p(two) * dt * dt, 1e-3); };
    const auto conductance = [par](double r) { return r > 0 ? par / r : 0.0; };
    beta_ = p("kp") * par * std::pow(ratio, p("mu"));
    vth_ = s_ * (p("vth") + p("tcvth") * dt);
    lambda_ = p("lambda");
    theta_ = p("theta");
    mtr_ = p("mtriode");
    slope_ = p("ksubthres") * poly("tksubthres1", "tksubthres2");
    shift_ = p("subshift");
    rd_ = p("rd") / par * (p("texp0") != 0 ? std::pow(ratio, p("texp0")) : poly("trd1", "trd2"));
    rq_ = quasi() ? p("rq") / par * std::pow(ratio, p("texp1")) : 0.0;
    vq_ = p("vq");
    grg_ = conductance(p("rg") * poly("trg1", "trg2"));
    grs_ = conductance(p("rs") * poly("trs1", "trs2"));
    grb_ = conductance(p("rb") * poly("trb1", "trb2"));
    grds_ = conductance(p("rds"));
    cgs_ = p("cgs") * par;
    cgdmin_ = p("cgdmin") * par;
    cgdmax_ = p("cgdmax") * par;
    a_ = p("a");
    nVt_ = p("n") * vt();
    nbVt_ = p("nbv") * vt();
    is_ = p("is") * par * std::exp((ratio - 1.0) * p("eg") / nVt_ + p("xti") / p("n") * std::log(ratio));
    vcrit_ = criticalVoltage(is_, nVt_);
    m_ = p("m");
    fc_ = p("fc");
    const JunctionAtT j = junctionAt(p("vj"), p("cjo") * par, m_, tnom, temp);
    vj_ = j.pot;
    cjo_ = j.cap;
    tt_ = p("tt") * poly("ttt1", "ttt2");
    // The voltage at which the reverse exponential carries IBV, as the diode's.
    const double bv = p("bv"), ibv = p("ibv") * par;
    bv_ = bv;
    if (bv > 0 && ibv >= is_ * bv / vt()) {
        bv_ = bv - nbVt_ * std::log(1.0 + ibv / is_);
        for (int it = 0; it < 50; ++it) bv_ = bv - nbVt_ * std::log(std::max(ibv / is_ + 1.0 - bv_ / vt(), 1.0));
    }
}

void VdmosDevice::setup(Setup& s) {
    size_t next = 0;
    ip_[0] = drainNode() ? inner[next++] : pins[0];
    ip_[1] = comp.get("rg") > 0 ? inner[next++] : pins[1];
    ip_[2] = comp.get("rs") > 0 ? inner[next++] : pins[2];
    anode_ = comp.get("rb") > 0 ? inner[next++] : pins[2];
    for (int k = 0; k < 3; ++k)
        for (int q = 0; q < 3; ++q) slots_[k][q] = s.slot(ip_[k], ip_[q]);
    if (ip_[0] != pins[0]) tRd_ = twoTermSlots(s, pins[0], ip_[0]);
    if (ip_[1] != pins[1]) tRg_ = twoTermSlots(s, pins[1], ip_[1]);
    if (ip_[2] != pins[2]) tRs_ = twoTermSlots(s, pins[2], ip_[2]);
    if (anode_ != pins[2]) tRb_ = twoTermSlots(s, pins[2], anode_);
    if (comp.get("rds") > 0) tRds_ = twoTermSlots(s, pins[0], pins[2]);
    if (quasi()) {   // the current from d to d' also follows the voltage between the drain and source pins
        sdx_[0] = s.slot(pins[0], pins[0]);
        sdx_[1] = s.slot(pins[0], pins[2]);
        sdx_[2] = s.slot(ip_[0], pins[0]);
        sdx_[3] = s.slot(ip_[0], pins[2]);
    }
    tBody_ = twoTermSlots(s, anode_, pins[0]);
    q_ = s.states(7);
}

VdmosDevice::Channel VdmosDevice::channel(double vgs, double vds) const {
    const bool normal = vds >= 0;
    const double vd = std::fabs(vds), over = (normal ? vgs : vgs - vds) - vth_;
    // The overdrive, made smooth: slope ln(1 + exp(over / slope)).
    const double arg = (over - shift_) / slope_;
    double vgst, dvgst;
    if (arg > 40) {
        vgst = over - shift_;
        dvgst = 1;
    } else {
        const double e = std::exp(arg);
        vgst = slope_ * std::log1p(e);
        dvgst = e / (1.0 + e);
    }
    // lambda takes vds with its sign, as ngspice has it; in reverse not below half the transconductance
    const double sg = normal ? 1.0 : -1.0, wanted = 1.0 + lambda_ * vds, t0 = std::max(wanted, 0.5);
    const double t1 = 1.0 + theta_ * std::max(over, 0.0);
    const double b = beta_ * t0 / t1, bg = over > 0 ? -b * theta_ / t1 : 0.0, bd = wanted > 0.5 ? beta_ * lambda_ / t1 * sg : 0.0;
    const double vdss = vd * mtr_;
    double i, gm, gds;
    if (vgst <= vdss) {   // saturation
        i = 0.5 * b * vgst * vgst;
        gm = b * vgst * dvgst + 0.5 * bg * vgst * vgst;
        gds = 0.5 * bd * vgst * vgst;
    } else {              // linear
        const double h = vgst - 0.5 * vdss;
        i = b * vdss * h;
        gm = b * vdss * dvgst + bg * vdss * h;
        gds = bd * vdss * h + b * mtr_ * (vgst - vdss);
    }
    if (normal) return { i, gm, gds };
    return { -i, -gm, gm + gds };   // i of vgs - vds and -vds
}

void VdmosDevice::drainResistance(double v, double vdsPins, double& i, double& g, double& gx) const {
    const double u = std::max(vdsPins, 0.0);
    const double r = std::max(rd_ + (rq_ > 0 ? rq_ * u / (u + vq_) : 0.0), 1e-9);
    g = 1.0 / r;
    i = g * v;
    gx = rq_ > 0 && u > 0 ? -i * g * rq_ * vq_ / ((u + vq_) * (u + vq_)) : 0.0;
}

void VdmosDevice::gateDrain(double vgd, double& q, double& c) const {
    const double s = (cgdmax_ - cgdmin_) / (1.0 + std::numbers::pi / 2), y = cgdmax_ - s, z = a_ * vgd;
    if (vgd > 0) {
        c = s * std::tanh(z) + y;
        q = s / a_ * (z + std::log1p(std::exp(-2.0 * z)) - std::numbers::ln2) + y * vgd;   // ln cosh z
    } else {
        c = s * std::atan(z) + y;
        q = s / a_ * (z * std::atan(z) - 0.5 * std::log1p(z * z)) + y * vgd;
    }
}

void VdmosDevice::body(double v, double& i, double& g) const {
    double slope = 0;
    if (bv_ > 0 && v < -bv_) {
        i = -is_ * bigExp(-(bv_ + v) / nbVt_, slope);
        g = is_ / nbVt_ * slope;
    } else if (v >= -3.0 * nVt_) {
        i = is_ * (bigExp(v / nVt_, slope) - 1.0);
        g = is_ / nVt_ * slope;
    } else {
        spiceJunction(v, is_, nVt_, i, g);
    }
    i += kGmin * v;
    g += kGmin;
}

void VdmosDevice::bodyCharge(double v, double i, double g, double& q, double& c) const {
    q = tt_ * i;
    c = tt_ * g;
    depletion(v, cjo_, vj_, m_, fc_, q, c);
}

void VdmosDevice::load(Load& l) {
    const bool tran = l.pass->mode == Pass::Mode::Transient;
    const double vg = at(l.x, ip_[1]), vs = at(l.x, ip_[2]), vgs = vg - vs, vgd = vg - at(l.x, ip_[0]);
    const Channel ch = channel(vgs, vgs - vgd);
    // Into d', g', s' (device polarity), the slopes by vgs and vgd (vds = vgs - vgd).
    double i[3] = { ch.id, 0, -ch.id };
    double g[3][2] = { { ch.dVgs + ch.dVds, -ch.dVds }, { 0, 0 }, { -ch.dVgs - ch.dVds, ch.dVds } };
    if (tran) {
        double q = 0, c = 0;
        l.now[q_ + 1] = cgs_ * vgs;
        const double igs = l.integrate(q_ + 1), ags = l.ag() * cgs_;
        gateDrain(vgd, q, c);
        l.now[q_ + 3] = q;
        const double igd = l.integrate(q_ + 3), agd = l.ag() * c;
        i[1] += igs + igd; g[1][0] += ags; g[1][1] += agd;
        i[2] -= igs;       g[2][0] -= ags;
        i[0] -= igd;       g[0][1] -= agd;
    }
    const double j[2] = { vgs, vgd }, coef[2][3] = { { 0, s_, -s_ }, { -s_, s_, 0 } };
    for (int k = 0; k < 3; ++k) {
        i[k] *= s_;
        g[k][0] *= s_;
        g[k][1] *= s_;
    }
    stampJunctions(l, ip_, slots_, j, i, g, coef);
    // The body diode, from its anode to the drain pin.
    double v = at(l.x, anode_) - at(l.x, pins[0]);
    if (bv_ > 0 && v < std::min(0.0, -bv_ + 10.0 * nbVt_)) {
        const double mirrored = limitJunction(-(v + bv_), -(l.now[q_] + bv_), nbVt_, vcrit_, l.limited);
        v = -(mirrored + bv_);
    } else {
        v = limitJunction(v, l.now[q_], nVt_, vcrit_, l.limited);
    }
    l.now[q_] = v;
    double id = 0, gd = 0;
    body(v, id, gd);
    if (tran) {
        double q = 0, c = 0;
        bodyCharge(v, id, gd, q, c);
        l.now[q_ + 5] = q;
        id += l.integrate(q_ + 5);
        gd += l.ag() * c;
    }
    const double fixed = s_ * (id - gd * v);
    addTwoTerm(l, tBody_, gd);
    l.rhsAdd(anode_, -fixed);
    l.rhsAdd(pins[0], fixed);
    // The resistances.
    if (ip_[0] != pins[0]) {
        const double vd = at(l.x, pins[0]), vp = vd - at(l.x, pins[2]);
        double ir = 0, gr = 0, gx = 0;
        drainResistance(vd - at(l.x, ip_[0]), vp, ir, gr, gx);
        addTwoTerm(l, tRd_, gr);
        if (gx != 0) {
            l.add(sdx_[0], gx);
            l.add(sdx_[1], -gx);
            l.add(sdx_[2], -gx);
            l.add(sdx_[3], gx);
            l.rhsAdd(pins[0], s_ * gx * vp);   // the fixed part: ir - gr (vd - vd') - gx vp, and ir is gr (vd - vd')
            l.rhsAdd(ip_[0], -s_ * gx * vp);
        }
    }
    if (ip_[1] != pins[1]) addTwoTerm(l, tRg_, grg_);
    if (ip_[2] != pins[2]) addTwoTerm(l, tRs_, grs_);
    if (anode_ != pins[2]) addTwoTerm(l, tRb_, grb_);
    if (grds_ > 0) addTwoTerm(l, tRds_, grds_);
}

double VdmosDevice::current(const Load& l) const {
    const bool tran = l.pass->mode == Pass::Mode::Transient;
    const double vd = at(l.x, pins[0]), vs = at(l.x, pins[2]);
    double id = 0;
    if (ip_[0] != pins[0]) {
        double g = 0, gx = 0;
        drainResistance(vd - at(l.x, ip_[0]), vd - vs, id, g, gx);
    } else {
        id = channel(at(l.x, ip_[1]) - at(l.x, ip_[2]), vd - at(l.x, ip_[2])).id;
        if (tran) id -= l.now[q_ + 4];
    }
    double ib = 0, gb = 0;
    body(at(l.x, anode_) - vd, ib, gb);
    if (tran) ib += l.now[q_ + 6];
    return s_ * (id - ib + grds_ * (vd - vs));
}

void VdmosDevice::startTransient(double* prev, double* x, bool fromOperatingPoint) {
    (void) fromOperatingPoint;
    const double vg = at(x, ip_[1]), v = at(x, anode_) - at(x, pins[0]);
    double q = 0, c = 0, i = 0, g = 0;
    prev[q_] = v;
    prev[q_ + 1] = cgs_ * (vg - at(x, ip_[2]));
    gateDrain(vg - at(x, ip_[0]), q, c);
    prev[q_ + 3] = q;
    body(v, i, g);
    bodyCharge(v, i, g, q, c);
    prev[q_ + 5] = q;
    prev[q_ + 2] = prev[q_ + 4] = prev[q_ + 6] = 0;
}

void VdmosDevice::loadAC(AcLoad& l) const {
    double q = 0, cgd = 0, i = 0, g = 0, cb = 0;
    gateDrain(at(l.x, ip_[1]) - at(l.x, ip_[0]), q, cgd);
    const double v = at(l.x, anode_) - at(l.x, pins[0]);
    body(v, i, g);
    bodyCharge(v, i, g, q, cb);
    const auto between = [&l](int aa, int bb, int ab, int ba, double c) {
        const std::complex<double> y(0.0, l.omega * c);
        l.add(aa, y);
        l.add(bb, y);
        l.add(ab, -y);
        l.add(ba, -y);
    };
    between(slots_[1][1], slots_[2][2], slots_[1][2], slots_[2][1], cgs_);
    between(slots_[1][1], slots_[0][0], slots_[1][0], slots_[0][1], cgd);
    between(tBody_.aa, tBody_.bb, tBody_.ab, tBody_.ba, cb);
}

std::complex<double> VdmosDevice::currentAC(const AcLoad& l, const std::complex<double>* xac) const {
    const auto v = [xac](int u) { return acV(xac, u); };
    const double vdx = at(l.x, pins[0]), vsx = at(l.x, pins[2]);
    std::complex<double> id;
    if (ip_[0] != pins[0]) {
        double i = 0, g = 0, gx = 0;
        drainResistance(vdx - at(l.x, ip_[0]), vdx - vsx, i, g, gx);
        id = g * (v(pins[0]) - v(ip_[0])) + gx * (v(pins[0]) - v(pins[2]));
    } else {
        const Channel ch = channel(at(l.x, ip_[1]) - at(l.x, ip_[2]), vdx - at(l.x, ip_[2]));
        double q = 0, c = 0;
        gateDrain(at(l.x, ip_[1]) - vdx, q, c);
        id = ch.dVgs * (v(ip_[1]) - v(ip_[2])) + ch.dVds * (v(ip_[0]) - v(ip_[2])) + std::complex<double>(0.0, l.omega * c) * (v(ip_[0]) - v(ip_[1]));
    }
    double ib = 0, gb = 0, q = 0, c = 0;
    const double vb = at(l.x, anode_) - vdx;
    body(vb, ib, gb);
    bodyCharge(vb, ib, gb, q, c);
    return id + std::complex<double>(gb, l.omega * c) * (v(pins[0]) - v(anode_)) + grds_ * (v(pins[0]) - v(pins[2]));
}

void VdmosDevice::noise(const double* x, double f, std::vector<NoiseSource>& out) const {
    const auto add = [&out](int a, int b, double psd) {
        if (psd > 0 && a != b) out.push_back({ a, b, psd });
    };
    const auto thermal = [this](double g) { return 4.0 * kBoltz * temp * std::fabs(g); };
    const double vs = at(x, ip_[2]), vdp = at(x, pins[0]);
    const Channel ch = channel(at(x, ip_[1]) - vs, at(x, ip_[0]) - vs);
    double i = 0, g = 0, gx = 0;
    drainResistance(vdp - at(x, ip_[0]), vdp - at(x, pins[2]), i, g, gx);
    add(pins[0], ip_[0], thermal(g));
    add(pins[1], ip_[1], thermal(grg_));
    add(pins[2], ip_[2], thermal(grs_));
    add(pins[2], anode_, thermal(grb_));
    add(ip_[0], ip_[2], thermal(2.0 / 3.0 * ch.dVgs));
    if (comp.get("kf") > 0) add(ip_[0], ip_[2], comp.get("kf") * std::pow(std::max(std::fabs(ch.id), 1e-38), comp.get("af")) / f);
    body(at(x, anode_) - vdp, i, g);
    add(anode_, pins[0], 2.0 * kCharge * std::fabs(i));
}

}  // namespace ohm::sim
