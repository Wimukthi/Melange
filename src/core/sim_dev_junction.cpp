// src/core/sim_dev_junction.cpp - the junction devices: the SPICE diode and the NPN and PNP transistors.
// Both follow ngspice (dioload.c, bjtload.c): the transistor is Gummel-Poon without substrate, excess phase or
// quasi-saturation.  pnjlim keeps a junction voltage from jumping too far in one Newton step and the exponentials
// are capped so nothing overflows.
#include "sim_devices.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ohm::sim {
namespace {

/// exp(x) for x < 80, continued as a straight line above that, so no exponential overflows.
double safeExp(double x) {
    constexpr double kCap = 80.0;
    if (x < kCap) return std::exp(x);
    const double e = std::exp(kCap);
    return e * (1.0 + (x - kCap));
}

/// The slope of safeExp at x.
double safeExpSlope(double x) {
    constexpr double kCap = 80.0;
    return x < kCap ? std::exp(x) : std::exp(kCap);
}

/// SPICE pnjlim: limits a new junction voltage so that the exponential cannot jump too far in one
/// Newton step.  `vold` is the junction voltage of the previous iteration; `limited` reports that a
/// limit kicked in.
double limitJunction(double vnew, double vold, double nVt, double vcrit, bool& limited) {
    if (vnew > vcrit && std::fabs(vnew - vold) > 2.0 * nVt) {
        if (vold > 0.0) {
            const double arg = 1.0 + (vnew - vold) / nVt;
            vnew = arg > 0.0 ? vold + nVt * std::log(arg) : vcrit;
        } else {
            vnew = nVt * std::log(vnew / nVt);
        }
        limited = true;
    }
    return vnew;
}

/// The critical voltage of a junction: nVt*ln(nVt/(sqrt(2)*Is)).
double criticalVoltage(double is, double nVt) { return nVt * std::log(nVt / (std::sqrt(2.0) * is)); }

/// A SPICE junction's current and slope at v: is*(exp(v/nVt) - 1) above -3 nVt, below it the smooth approach to -is
/// that SPICE uses (-is * (1 + (3 nVt / (v e))^3)).
void spiceJunction(double v, double is, double nVt, double& i, double& g) {
    if (v >= -3.0 * nVt) {
        i = is * (safeExp(v / nVt) - 1.0);
        g = is / nVt * safeExpSlope(v / nVt);
    } else {
        const double a = 3.0 * nVt / (v * std::numbers::e), a3 = a * a * a;
        i = -is * (1.0 + a3);
        g = is * 3.0 * a3 / v;
    }
}

/// The depletion charge and capacitance of a junction at v: cj0, potential vj, grading m, and above fc*vj the
/// straight-line continuation of the capacitance that SPICE uses.  Adds to q and c; nothing when cj0 is 0.
void depletion(double v, double cj0, double vj, double m, double fc, double& q, double& c) {
    if (cj0 <= 0) return;
    const double fv = fc * vj;
    if (v < fv) {
        const double arg = 1.0 - v / vj, sarg = std::pow(arg, -m);
        q += vj * cj0 * (1.0 - arg * sarg) / (1.0 - m);
        c += cj0 * sarg;
    } else {
        const double f1 = vj * (1.0 - std::pow(1.0 - fc, 1.0 - m)) / (1.0 - m), f2 = std::pow(1.0 - fc, 1.0 + m);
        const double f3 = 1.0 - fc * (1.0 + m), czf2 = cj0 / f2;
        q += cj0 * f1 + czf2 * (f3 * (v - fv) + m / (2.0 * vj) * (v * v - fv * fv));
        c += czf2 * (f3 + m * v / vj);
    }
}

}  // namespace

// -------------------------------------------------------------------------------- diode

void DiodeDevice::read() {
    is_ = comp.get("is");
    nVt_ = comp.get("n") * kVt;
    vcrit_ = criticalVoltage(is_, nVt_);
    const double rs = comp.get("rs");
    grs_ = rs > 0 ? 1.0 / rs : 0.0;
    cjo_ = comp.get("cjo");
    vj_ = comp.get("vj");
    m_ = comp.get("m");
    fc_ = comp.get("fc");
    tt_ = comp.get("tt");
    charged_ = cjo_ > 0 || tt_ > 0;
    // Breakdown: the voltage bvEff at which the reverse exponential carries IBV (ngspice diotemp.c): solve
    // is * (exp((bv - x) / nVt) - 1 + x / nVt) = ibv for x by the same fixed point, to convergence.
    const double bv = comp.get("bv"), ibv = comp.get("ibv");
    bvEff_ = 0;
    if (bv > 0) {
        if (ibv < is_ * bv / nVt_) {
            bvEff_ = bv;
        } else {
            double x = bv - nVt_ * std::log(1.0 + ibv / is_);
            for (int it = 0; it < 50; ++it) {
                const double next = bv - nVt_ * std::log(ibv / is_ + 1.0 - x / nVt_);
                const bool done = std::fabs(next - x) < 1e-12 * (1.0 + std::fabs(x));
                x = next;
                if (done) break;
            }
            bvEff_ = x;
        }
    }
}

void DiodeDevice::junction(double v, double& i, double& g) const {
    if (bvEff_ == 0 || v >= -bvEff_) {
        spiceJunction(v, is_, nVt_, i, g);
    } else {   // breakdown
        const double e = safeExp(-(bvEff_ + v) / nVt_);
        i = -is_ * e;
        g = is_ / nVt_ * safeExpSlope(-(bvEff_ + v) / nVt_);
    }
}

void DiodeDevice::charge(double v, double i, double g, double& q, double& c) const {
    q = tt_ * i;
    c = tt_ * g;
    depletion(v, cjo_, vj_, m_, fc_, q, c);
}

void DiodeDevice::setup(Setup& s) {
    slots_ = detail::twoTermSlots(s, junctionNode(), pins[1]);
    if (!inner.empty()) rs_ = detail::twoTermSlots(s, pins[0], inner[0]);
    q_ = s.states(3);  // the junction voltage of the last iteration, the charge and its derivative
}

void DiodeDevice::load(Load& l) {
    const int a = junctionNode();
    if (!inner.empty()) detail::addTwoTerm(l, rs_, grs_);
    double j = l.v(a) - l.v(pins[1]);
    if (bvEff_ > 0 && j < std::min(0.0, -bvEff_ + 10.0 * nVt_)) {   // limit in breakdown, mirrored about -bv
        const double mirrored = limitJunction(-(j + bvEff_), -(l.now[q_] + bvEff_), nVt_, vcrit_, l.limited);
        j = -(mirrored + bvEff_);
    } else {
        j = limitJunction(j, l.now[q_], nVt_, vcrit_, l.limited);
    }
    l.now[q_] = j;
    double i = 0, g = 0;
    junction(j, i, g);
    if (charged_ && l.pass->mode == Pass::Mode::Transient) {
        double q = 0, c = 0;
        charge(j, i, g, q, c);
        l.now[q_ + 1] = q;
        i += l.integrate(q_ + 1);
        g += c * l.ag();
    }
    const double fixed = i - g * j;  // the constant part of the companion current
    detail::addTwoTerm(l, slots_, g);
    l.rhsAdd(a, -fixed);
    l.rhsAdd(pins[1], fixed);
}

double DiodeDevice::current(const Load& l) const {
    if (!inner.empty()) return grs_ * (l.v(pins[0]) - l.v(inner[0]));
    double i = 0, g = 0;
    junction(l.v(pins[0]) - l.v(pins[1]), i, g);
    if (charged_ && l.pass->mode == Pass::Mode::Transient) i += l.now[q_ + 2];
    return i;
}

void DiodeDevice::startTransient(double* prev, double* x, bool fromOperatingPoint) {
    (void) fromOperatingPoint;   // either way the charge follows the junction voltage in x (0 V unless a capacitor's ic says otherwise)
    const int a = junctionNode();
    const double v = (a >= 0 ? x[a] : 0.0) - (pins[1] >= 0 ? x[pins[1]] : 0.0);
    double i = 0, g = 0, q = 0, c = 0;
    junction(v, i, g);
    charge(v, i, g, q, c);
    prev[q_] = v;
    prev[q_ + 1] = charged_ ? q : 0.0;
    prev[q_ + 2] = 0.0;
}

void DiodeDevice::resetGuess(double* state) const { state[q_] = vcrit_; }

void DiodeDevice::loadAC(AcLoad& l) const {
    if (!charged_) return;
    const double v = l.v(junctionNode()) - l.v(pins[1]);
    double i = 0, g = 0, q = 0, c = 0;
    junction(v, i, g);
    charge(v, i, g, q, c);
    const std::complex<double> y(0.0, l.omega * c);
    l.add(slots_.aa, y);
    l.add(slots_.bb, y);
    l.add(slots_.ab, -y);
    l.add(slots_.ba, -y);
}

std::complex<double> DiodeDevice::currentAC(const AcLoad& l, const std::complex<double>* xac) const {
    if (!inner.empty()) return grs_ * (detail::acV(xac, pins[0]) - detail::acV(xac, inner[0]));
    const double v = l.v(pins[0]) - l.v(pins[1]);
    double i = 0, g = 0, q = 0, c = 0;
    junction(v, i, g);
    if (charged_) charge(v, i, g, q, c);
    return std::complex<double>(g, l.omega * c) * (detail::acV(xac, pins[0]) - detail::acV(xac, pins[1]));
}

// -------------------------------------------------------------------------------- NPN and PNP

namespace {

/// 1/v for a voltage or current parameter where 0 means infinite.
double inverse(double v) { return v > 0 ? 1.0 / v : 0.0; }

/// The coefficient of pin q (collector, base, emitter) in junction voltage m (vbe, vbc), with the polarity of the device.
void bjtCoef(bool pnp, double coef[2][3]) {
    const double s = pnp ? -1.0 : 1.0;
    coef[0][0] = 0;       coef[0][1] = s;   coef[0][2] = -s;   // vbe = vb - ve
    coef[1][0] = -s;      coef[1][1] = s;   coef[1][2] = 0;    // vbc = vb - vc
}

}  // namespace

void BjtDevice::read() {
    pnp_ = comp.type == "PNP";
    is_ = comp.get("is");
    bf_ = comp.get("beta");
    br_ = comp.get("betaR");
    nfVt_ = comp.get("nf") * kVt;
    nrVt_ = comp.get("nr") * kVt;
    ivaf_ = inverse(comp.get("vaf"));
    ivar_ = inverse(comp.get("var"));
    iikf_ = inverse(comp.get("ikf"));
    iikr_ = inverse(comp.get("ikr"));
    ise_ = comp.get("ise");
    neVt_ = comp.get("ne") * kVt;
    isc_ = comp.get("isc");
    ncVt_ = comp.get("nc") * kVt;
    rb_ = comp.get("rb");
    rbm_ = comp.get("rbm") > 0 ? std::min(comp.get("rbm"), rb_) : rb_;   // 0: the same as rb
    irb_ = comp.get("irb");
    gre_ = inverse(comp.get("re"));
    grc_ = inverse(comp.get("rc"));
    cje_ = comp.get("cje");
    vje_ = comp.get("vje");
    mje_ = comp.get("mje");
    cjc_ = comp.get("cjc");
    vjc_ = comp.get("vjc");
    mjc_ = comp.get("mjc");
    fc_ = comp.get("fc");
    tf_ = comp.get("tf");
    xtf_ = comp.get("xtf");
    ovtf_ = comp.get("vtf") > 0 ? 1.0 / (1.44 * comp.get("vtf")) : 0.0;
    itf_ = comp.get("itf");
    tr_ = comp.get("tr");
    charged_ = cje_ > 0 || cjc_ > 0 || tf_ > 0 || tr_ > 0;
    vcrit_ = criticalVoltage(is_, kVt);   // SPICE limits both junctions with the plain thermal voltage
}

int BjtDevice::internalNodeCount() const {
    return (comp.get("rc") > 0 ? 1 : 0) + (comp.get("rb") > 0 ? 1 : 0) + (comp.get("re") > 0 ? 1 : 0);
}

void BjtDevice::evaluate(double vbe, double vbc, bool withCharge, Eval& e) const {
    double cbe = 0, gbe = 0, cbc = 0, gbc = 0, cben = 0, gben = 0, cbcn = 0, gbcn = 0;
    spiceJunction(vbe, is_, nfVt_, cbe, gbe);
    spiceJunction(vbc, is_, nrVt_, cbc, gbc);
    if (ise_ > 0) spiceJunction(vbe, ise_, neVt_, cben, gben);
    if (isc_ > 0) spiceJunction(vbc, isc_, ncVt_, cbcn, gbcn);
    // The base charge qb: Early (q1) and high injection (q2).
    const double q1 = 1.0 / std::max(1e-3, 1.0 - vbc * ivaf_ - vbe * ivar_);
    double qb = q1, dqbdve = q1 * qb * ivar_, dqbdvc = q1 * qb * ivaf_;
    if (iikf_ > 0 || iikr_ > 0) {
        const double q2 = iikf_ * cbe + iikr_ * cbc, arg = std::max(0.0, 1.0 + 4.0 * q2);
        const double sq = arg != 0 ? std::sqrt(arg) : 1.0;
        qb = q1 * (1.0 + sq) / 2.0;
        dqbdve = q1 * (qb * ivar_ + iikf_ * gbe / sq);
        dqbdvc = q1 * (qb * ivaf_ + iikr_ * gbc / sq);
    }
    const double cc = (cbe - cbc) / qb - cbc / br_ - cbcn, cb = cbe / bf_ + cben + cbc / br_ + cbcn;
    e.i[0] = cc;
    e.i[1] = cb;
    e.g[0][0] = gbe / qb - (cbe - cbc) * dqbdve / (qb * qb);
    e.g[0][1] = -gbc / qb - (cbe - cbc) * dqbdvc / (qb * qb) - gbc / br_ - gbcn;
    e.g[1][0] = gbe / bf_ + gben;
    e.g[1][1] = gbc / br_ + gbcn;
    // The base resistance falls with qb (and with the base current when irb is given), as in SPICE.
    double rbb = rbm_ + (rb_ - rbm_) / qb;
    if (irb_ > 0 && rb_ > rbm_) {
        const double a1 = std::max(cb / irb_, 1e-9), z = (-1.0 + std::sqrt(1.0 + 14.59025 * a1)) / 2.4317 / std::sqrt(a1);
        const double tz = std::tan(z);
        rbb = rbm_ + 3.0 * (rb_ - rbm_) * (tz - z) / z / tz / tz;
    }
    e.gx = rbb > 0 ? 1.0 / rbb : 0.0;
    e.qbe = e.qbc = e.cbe = e.cbeVbc = e.cbc = 0;
    if (!withCharge || !charged_) return;
    // The charges: transit time (TF with its bias dependence XTF VTF ITF; TR) and depletion.
    double cbeT = cbe, gbeT = gbe, cross = 0;   // cross: d(TF charge)/d vbc, over tf
    if (tf_ > 0 && vbe > 0) {
        double argtf = 0, arg2 = 0, arg3 = 0;
        if (xtf_ > 0) {
            argtf = xtf_;
            if (ovtf_ > 0) argtf *= std::exp(std::min(vbc * ovtf_, 80.0));
            arg2 = argtf;
            if (itf_ > 0) {
                const double t = cbe / (cbe + itf_);
                argtf *= t * t;
                arg2 = argtf * (3.0 - t - t);
            }
            arg3 = cbe * argtf * ovtf_;
        }
        cbeT = cbe * (1.0 + argtf) / qb;
        gbeT = (gbe * (1.0 + arg2) - cbeT * dqbdve) / qb;
        cross = (arg3 - cbeT * dqbdvc) / qb;
    }
    e.qbe = tf_ * cbeT;
    e.cbe = tf_ * gbeT;
    e.cbeVbc = tf_ * cross;
    depletion(vbe, cje_, vje_, mje_, fc_, e.qbe, e.cbe);
    e.qbc = tr_ * cbc;
    e.cbc = tr_ * gbc;
    depletion(vbc, cjc_, vjc_, mjc_, fc_, e.qbc, e.cbc);
}

void BjtDevice::setup(Setup& s) {
    size_t next = 0;
    const double rc = comp.get("rc"), rb = comp.get("rb"), re = comp.get("re");
    ip_[0] = rc > 0 ? inner[next++] : pins[0];
    ip_[1] = rb > 0 ? inner[next++] : pins[1];
    ip_[2] = re > 0 ? inner[next++] : pins[2];
    for (int k = 0; k < 3; ++k)
        for (int q = 0; q < 3; ++q) slots_[k][q] = s.slot(ip_[k], ip_[q]);
    for (int k = 0; k < 3; ++k)
        if (ip_[k] != pins[k]) rslots_[k] = detail::twoTermSlots(s, pins[k], ip_[k]);
    q_ = s.states(6);  // vbe and vbc of the last iteration; the B-E charge and its derivative; the B-C charge and its derivative
}

void BjtDevice::junctions(const double* x, double j[2]) const {
    auto v = [x](int u) { return u < 0 ? 0.0 : x[u]; };
    const double s = pnp_ ? -1.0 : 1.0;
    j[0] = s * (v(ip_[1]) - v(ip_[2]));
    j[1] = s * (v(ip_[1]) - v(ip_[0]));
}

void BjtDevice::load(Load& l) {
    double j[2];
    junctions(l.x, j);
    for (int m = 0; m < 2; ++m) {
        j[m] = limitJunction(j[m], l.now[q_ + m], kVt, vcrit_, l.limited);
        l.now[q_ + m] = j[m];
    }
    const bool tran = l.pass->mode == Pass::Mode::Transient;
    Eval e;
    evaluate(j[0], j[1], tran, e);
    // Into collector, base, emitter (device polarity), and their slopes by vbe and vbc.
    double i[3] = { e.i[0], e.i[1], 0 }, g[3][2] = { { e.g[0][0], e.g[0][1] }, { e.g[1][0], e.g[1][1] }, { 0, 0 } };
    if (tran && charged_) {
        l.now[q_ + 2] = e.qbe;
        l.now[q_ + 4] = e.qbc;
        const double iqbe = l.integrate(q_ + 2), iqbc = l.integrate(q_ + 4), ag = l.ag();
        i[0] -= iqbc;
        i[1] += iqbe + iqbc;
        g[0][1] -= ag * e.cbc;
        g[1][0] += ag * e.cbe;
        g[1][1] += ag * (e.cbeVbc + e.cbc);
        // the emitter row below takes -iqbe, which depends on vbe and vbc
    }
    const double s = pnp_ ? -1.0 : 1.0;
    i[2] = -(i[0] + i[1]);
    g[2][0] = -(g[0][0] + g[1][0]);
    g[2][1] = -(g[0][1] + g[1][1]);
    for (int k = 0; k < 3; ++k) {
        i[k] *= s;
        g[k][0] *= s;
        g[k][1] *= s;
    }
    double coef[2][3];
    bjtCoef(pnp_, coef);
    detail::stampJunctions(l, ip_, slots_, j, i, g, coef);
    const double gr[3] = { grc_, e.gx, gre_ };
    for (int k = 0; k < 3; ++k)
        if (ip_[k] != pins[k]) detail::addTwoTerm(l, rslots_[k], gr[k]);
}

double BjtDevice::current(const Load& l) const {
    if (ip_[0] != pins[0]) return grc_ * (l.v(pins[0]) - l.v(ip_[0]));
    double j[2];
    junctions(l.x, j);
    Eval e;
    evaluate(j[0], j[1], false, e);
    double ic = e.i[0];
    if (charged_ && l.pass->mode == Pass::Mode::Transient) ic -= l.now[q_ + 5];
    return pnp_ ? -ic : ic;
}

void BjtDevice::startTransient(double* prev, double* x, bool fromOperatingPoint) {
    (void) fromOperatingPoint;   // either way the charges follow the junction voltages in x
    double j[2];
    junctions(x, j);
    Eval e;
    evaluate(j[0], j[1], true, e);
    prev[q_] = j[0];
    prev[q_ + 1] = j[1];
    prev[q_ + 2] = e.qbe;
    prev[q_ + 3] = 0.0;
    prev[q_ + 4] = e.qbc;
    prev[q_ + 5] = 0.0;
}

void BjtDevice::resetGuess(double* state) const {
    state[q_] = vcrit_;
    state[q_ + 1] = vcrit_;
}

void BjtDevice::acTerms(const AcLoad& l, double j[2], Eval& e, std::complex<double> y[3][2]) const {
    junctions(l.x, j);
    evaluate(j[0], j[1], true, e);
    const double s = pnp_ ? -1.0 : 1.0, w = l.omega;
    // The charge currents: +dqbe/dt + dqbc/dt into the base, -dqbc/dt into the collector, -dqbe/dt into the emitter.
    y[0][0] = 0;
    y[0][1] = std::complex<double>(0, -w * e.cbc * s);
    y[1][0] = std::complex<double>(0, w * e.cbe * s);
    y[1][1] = std::complex<double>(0, w * (e.cbeVbc + e.cbc) * s);
    y[2][0] = -(y[0][0] + y[1][0]);
    y[2][1] = -(y[0][1] + y[1][1]);
}

void BjtDevice::loadAC(AcLoad& l) const {
    if (!charged_) return;
    double j[2], coef[2][3];
    Eval e;
    std::complex<double> y[3][2];
    acTerms(l, j, e, y);
    bjtCoef(pnp_, coef);
    for (int k = 0; k < 3; ++k)
        for (int q = 0; q < 3; ++q) {
            const std::complex<double> v = y[k][0] * coef[0][q] + y[k][1] * coef[1][q];
            if (v != std::complex<double>(0, 0)) l.add(slots_[k][q], v);
        }
}

std::complex<double> BjtDevice::currentAC(const AcLoad& l, const std::complex<double>* xac) const {
    if (ip_[0] != pins[0]) return grc_ * (detail::acV(xac, pins[0]) - detail::acV(xac, ip_[0]));
    double j[2], coef[2][3];
    Eval e;
    std::complex<double> y[3][2];
    acTerms(l, j, e, y);
    bjtCoef(pnp_, coef);
    const double s = pnp_ ? -1.0 : 1.0;
    std::complex<double> dj[2] = { 0, 0 };
    for (int m = 0; m < 2; ++m)
        for (int q = 0; q < 3; ++q) dj[m] += coef[m][q] * detail::acV(xac, ip_[q]);
    std::complex<double> ic = 0;
    for (int m = 0; m < 2; ++m) ic += (s * e.g[0][m] + (charged_ ? y[0][m] : 0.0)) * dj[m];
    return ic;
}

}  // namespace ohm::sim