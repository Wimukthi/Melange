// src/core/sim_dev.h - helpers shared by the device implementations.  Internal to the simulator core.
#pragma once
#include "sim_system.h"

#include <complex>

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

}  // namespace ohm::sim::detail