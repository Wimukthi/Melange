// src/core/sim_dev_junction.cpp - the junction devices: the diode and the NPN and PNP transistors.
// The equations are the Ebers-Moll ones of the old core; pnjlim keeps a junction voltage from
// jumping too far in one Newton step and the exponentials are capped so nothing overflows.
#include "sim_devices.h"

#include <cmath>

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

/// The currents into the pins and the derivatives of those currents with respect to the device's
/// own junction voltages.
struct JunctionResult {
    double i[3] = { 0, 0, 0 };
    double g[3][2] = { { 0, 0 }, { 0, 0 }, { 0, 0 } };
};

/// A diode between anode (pin 0) and cathode (pin 1), v = vAnode - vCathode.
JunctionResult diodeEquation(double v, double is, double nVt) {
    JunctionResult r;
    const double e = safeExp(v / nVt);
    const double g = is / nVt * safeExpSlope(v / nVt);
    r.i[0] = is * (e - 1.0);  // into the anode
    r.i[1] = -r.i[0];  // into the cathode
    r.g[0][0] = g;
    r.g[1][0] = -g;
    return r;
}

/// Ebers-Moll, transport form.  vbe and vbc already carry the polarity of the device (for a PNP they
/// are negated node differences) and the returned currents are the currents into collector, base and
/// emitter with the sign rules of ohm::Solution.  The conductances are negated for a PNP as well, so
/// that the base row of a conducting PNP stays positive; keeping the NPN conductances instead would
/// make it negative and drive Newton into oscillation between a limited and an unlimited state.
JunctionResult bjtEquation(double vbe, double vbc, double is, double beta, double betaR, bool pnp) {
    const double gif = is / kVt * safeExpSlope(vbe / kVt);
    const double gir = is / kVt * safeExpSlope(vbc / kVt);
    const double ifwd = is * (safeExp(vbe / kVt) - 1.0);
    const double irev = is * (safeExp(vbc / kVt) - 1.0);
    const double ic = ifwd - irev * (1.0 + 1.0 / betaR);
    const double ib = ifwd / beta + irev / betaR;
    const double ie = -(ic + ib);
    const double dicDb = gif, dicDc = -gir * (1.0 + 1.0 / betaR);
    const double dibDb = gif / beta, dibDc = gir / betaR;
    const double sign = pnp ? -1.0 : 1.0;
    JunctionResult r;
    r.i[0] = sign * ic;  // into the collector
    r.i[1] = sign * ib;  // into the base
    r.i[2] = sign * ie;  // into the emitter
    r.g[0][0] = sign * dicDb;
    r.g[0][1] = sign * dicDc;
    r.g[1][0] = sign * dibDb;
    r.g[1][1] = sign * dibDc;
    r.g[2][0] = -sign * (dicDb + dibDb);
    r.g[2][1] = -sign * (dicDc + dibDc);
    return r;
}

/// The junction voltages of a transistor from its pin voltages, with the polarity of the device.
void bjtJunctions(double vc, double vb, double ve, bool pnp, double j[2]) {
    if (pnp) {
        j[0] = ve - vb;  // -(vbe)
        j[1] = vc - vb;  // -(vbc)
    } else {
        j[0] = vb - ve;  // vbe
        j[1] = vb - vc;  // vbc
    }
}

/// coef[m][q]: the coefficient of pin q (collector, base, emitter) in junction voltage m.
void bjtCoef(bool pnp, double coef[2][3]) {
    coef[0][0] = 0;
    coef[1][2] = 0;
    if (pnp) {
        coef[0][1] = -1;  coef[0][2] = 1;   // vbe = ve - vb
        coef[1][0] = 1;   coef[1][1] = -1;  // vbc = vc - vb
    } else {
        coef[0][1] = 1;   coef[0][2] = -1;  // vbe = vb - ve
        coef[1][0] = -1;  coef[1][1] = 1;   // vbc = vb - vc
    }
}

/// The limited junction voltages of the device from the present guess, written back to the state.
void limitToState(Load& l, int q, double j[2], double nVt, double vcrit) {
    for (int m = 0; m < 2; ++m) {
        j[m] = limitJunction(j[m], l.now[q + m], nVt, vcrit, l.limited);
        l.now[q + m] = j[m];
    }
}

}  // namespace

// -------------------------------------------------------------------------------- diode

void DiodeDevice::read() {
    is_ = comp.get("is");
    nVt_ = comp.get("n") * kVt;
    vcrit_ = criticalVoltage(is_, nVt_);
}

void DiodeDevice::setup(Setup& s) {
    slots_ = detail::twoTermSlots(s, pins[0], pins[1]);
    q_ = s.states(1);  // the junction voltage of the last iteration
}

void DiodeDevice::load(Load& l) {
    double j = l.v(pins[0]) - l.v(pins[1]);
    j = limitJunction(j, l.now[q_], nVt_, vcrit_, l.limited);
    l.now[q_] = j;
    const JunctionResult r = diodeEquation(j, is_, nVt_);
    const double fixed = r.i[0] - r.g[0][0] * j;  // the constant part of the companion current
    detail::addTwoTerm(l, slots_, r.g[0][0]);
    l.rhsAdd(pins[0], -fixed);
    l.rhsAdd(pins[1], fixed);
}

double DiodeDevice::current(const Load& l) const {
    return diodeEquation(l.v(pins[0]) - l.v(pins[1]), is_, nVt_).i[0];
}

void DiodeDevice::resetGuess(double* state) const { state[q_] = vcrit_; }

std::complex<double> DiodeDevice::currentAC(const AcLoad& l, const std::complex<double>* xac) const {
    const JunctionResult r = diodeEquation(l.v(pins[0]) - l.v(pins[1]), is_, nVt_);
    return r.g[0][0] * (detail::acV(xac, pins[0]) - detail::acV(xac, pins[1]));
}

// -------------------------------------------------------------------------------- NPN and PNP

void BjtDevice::read() {
    is_ = comp.get("is");
    beta_ = comp.get("beta");
    betaR_ = comp.get("betaR");
    pnp_ = comp.type == "PNP";
    vcrit_ = criticalVoltage(is_, kVt);
}

void BjtDevice::setup(Setup& s) {
    for (int k = 0; k < 3; ++k)
        for (int q = 0; q < 3; ++q) slots_[k][q] = s.slot(pins[k], pins[q]);
    q_ = s.states(2);  // the junction voltages of the last iteration
}

void BjtDevice::load(Load& l) {
    double j[2];
    bjtJunctions(l.v(pins[0]), l.v(pins[1]), l.v(pins[2]), pnp_, j);
    limitToState(l, q_, j, kVt, vcrit_);
    const JunctionResult r = bjtEquation(j[0], j[1], is_, beta_, betaR_, pnp_);
    double coef[2][3];
    bjtCoef(pnp_, coef);
    detail::stampJunctions(l, pins.data(), slots_, j, r.i, r.g, coef);
}

double BjtDevice::current(const Load& l) const {
    double j[2];
    bjtJunctions(l.v(pins[0]), l.v(pins[1]), l.v(pins[2]), pnp_, j);
    return bjtEquation(j[0], j[1], is_, beta_, betaR_, pnp_).i[0];
}

void BjtDevice::resetGuess(double* state) const {
    state[q_] = vcrit_;
    state[q_ + 1] = vcrit_;
}

std::complex<double> BjtDevice::currentAC(const AcLoad& l, const std::complex<double>* xac) const {
    double j[2];
    bjtJunctions(l.v(pins[0]), l.v(pins[1]), l.v(pins[2]), pnp_, j);
    const JunctionResult r = bjtEquation(j[0], j[1], is_, beta_, betaR_, pnp_);
    double coef[2][3];
    bjtCoef(pnp_, coef);
    // The small-signal junction voltages of the solved AC unknowns, then the small-signal collector current.
    std::complex<double> dj[2] = { 0, 0 };
    for (int m = 0; m < 2; ++m)
        for (int q = 0; q < 3; ++q) dj[m] += coef[m][q] * detail::acV(xac, pins[q]);
    return r.g[0][0] * dj[0] + r.g[0][1] * dj[1];
}

}  // namespace ohm::sim