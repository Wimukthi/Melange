// src/core/sim_dev.h - helpers shared by the device implementations.  Internal to the simulator core.
#pragma once
#include "sim_system.h"

#include <cmath>
#include <complex>
#include <numbers>

namespace ohm::sim::detail {

/// The four matrix slots of a conductance between two pins: (a,a) (b,b) (a,b) (b,a).
/// A pin at ground collapses its slots to the trash slot, so stamping never needs a ground check.
struct TwoTerm {
    int aa = 0, bb = 0, ab = 0, ba = 0;
};

/// Asks for the slots of a two-terminal conductance.
inline TwoTerm twoTermSlots(Setup& s, int a, int b) {
    return TwoTerm{ s.slot(a, a), s.slot(b, b), s.slot(a, b), s.slot(b, a) };
}

/// Adds a conductance g between pins a and b: a current of g * (va - vb) then flows from a to b.
inline void addTwoTerm(Load& l, const TwoTerm& t, double g) {
    l.add(t.aa, g);
    l.add(t.bb, g);
    l.add(t.ab, -g);
    l.add(t.ba, -g);
}

/// Stamps a three-pin device whose junction voltages j[0] and j[1] are node differences with the
/// coefficients coef[m][q] of pin q in junction m: the companion conductances sum_m g[k][m] * coef[m][q]
/// go into A[pins[k]][pins[q]] and the remaining currents into rhs[pins[k]].
/// Used by the transistors and the MOSFET.
inline void stampJunctions(Load& l, const int pins[3], const int slots[3][3], const double j[2],
                           const double i[3], const double g[3][2], const double coef[2][3]) {
    for (int k = 0; k < 3; ++k) {
        double ieq = i[k] - (g[k][0] * j[0] + g[k][1] * j[1]);
        for (int q = 0; q < 3; ++q) {
            double gkq = 0.0;
            for (int m = 0; m < 2; ++m) gkq += g[k][m] * coef[m][q];
            l.add(slots[k][q], gkq);
        }
        l.rhsAdd(pins[k], -ieq);
    }
}

/// The small-signal voltage of one unknown, 0 for ground.
inline std::complex<double> acV(const std::complex<double>* xac, int unknown) {
    return unknown >= 0 ? xac[unknown] : std::complex<double>(0.0, 0.0);
}

// ---- junctions, shared by the diode, the transistors, the MOSFETs and the JFETs

/// SPICE's silicon band gap at t kelvin, in eV.
inline double bandGap(double t) { return 1.16 - 7.02e-4 * t * t / (t + 1108.0); }

/// SPICE's shift of a junction potential with temperature (pbfact of ngspice's *temp.c), at t kelvin.
inline double potentialShift(double t) {
    const double arg = -bandGap(t) / (2.0 * kBoltz * t) + 1.1150877 / (kBoltz * 2.0 * kRefTemp);
    return -2.0 * kKoverQ * t * (1.5 * std::log(t / kRefTemp) + kCharge * arg);
}

/// A junction potential and zero-bias capacitance (grading m) given at tnom, moved to t (both kelvin), as SPICE does.
struct JunctionAtT {
    double pot, cap;
};
inline JunctionAtT junctionAt(double pot, double cap, double m, double tnom, double t) {
    const double pbo = (pot - potentialShift(tnom)) / (tnom / kRefTemp);
    const double gmaold = (pot - pbo) / pbo;
    const double tpot = t / kRefTemp * pbo + potentialShift(t);
    const double gmanew = (tpot - pbo) / pbo;
    return { tpot, cap / (1.0 + m * (4e-4 * (tnom - kRefTemp) - gmaold)) * (1.0 + m * (4e-4 * (t - kRefTemp) - gmanew)) };
}

/// R C L: SPICE's TC1 TC2 from the nominal 27 C to t kelvin.
inline double tcFactor(double tc1, double tc2, double t) {
    const double dt = t - kRefTemp;
    return 1.0 + tc1 * dt + tc2 * dt * dt;
}

/// exp(x) for x < 80, continued as a straight line above that, so no exponential overflows.
inline double safeExp(double x) {
    constexpr double kCap = 80.0;
    if (x < kCap) return std::exp(x);
    const double e = std::exp(kCap);
    return e * (1.0 + (x - kCap));
}

/// The slope of safeExp at x.
inline double safeExpSlope(double x) {
    constexpr double kCap = 80.0;
    return x < kCap ? std::exp(x) : std::exp(kCap);
}

/// SPICE pnjlim: limits a new junction voltage so that the exponential cannot jump too far in one
/// Newton step.  `vold` is the junction voltage of the previous iteration; `limited` reports that a
/// limit kicked in.
inline double limitJunction(double vnew, double vold, double nVt, double vcrit, bool& limited) {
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
inline double criticalVoltage(double is, double nVt) { return nVt * std::log(nVt / (std::sqrt(2.0) * is)); }

/// A SPICE junction's current and slope at v: is*(exp(v/nVt) - 1) above -3 nVt, below it the smooth approach to -is
/// that SPICE uses (-is * (1 + (3 nVt / (v e))^3)).
inline void spiceJunction(double v, double is, double nVt, double& i, double& g) {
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
inline void depletion(double v, double cj0, double vj, double m, double fc, double& q, double& c) {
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

}  // namespace ohm::sim::detail