// src/core/sim_snap.cpp - the op-amp snap retry, declared in sim_snap.h.
#include "sim_snap.h"

#include <cmath>

namespace ohm::sim {

bool hasOpAmps(const System& s) {
    for (const Device& d : s.devices)
        if (d.c.kind == Kind::OpAmp) return true;
    return false;
}

namespace {

/// True when every op-amp sits at the rail its inputs demand.  The snap pass leaves every output
/// exactly at a rail; the rail is a true solution only when the unlimited output would sit beyond it.
bool snappedSolution(const System& s, const std::vector<double>& x) {
    for (const Device& d : s.devices) {
        if (d.c.kind != Kind::OpAmp) continue;
        const int o = d.p[0], ip = d.p[1], im = d.p[2];
        const double vout = o >= 0 ? x[static_cast<size_t>(o)] : 0.0;
        const double diff =
            (ip >= 0 ? x[static_cast<size_t>(ip)] : 0.0) - (im >= 0 ? x[static_cast<size_t>(im)] : 0.0);
        const double want = d.c.gain * diff;
        if (std::fabs(vout - d.c.vmax) <= 1e-9 * (1.0 + std::fabs(vout))) {
            if (!(want >= d.c.vmax)) return false;
        } else if (!(want <= d.c.vmin)) {
            return false;
        }
    }
    return true;
}

}  // namespace

bool snapRetry(System& s, const Pass& p, std::vector<double>& x, const std::vector<double>& x0,
               const std::vector<double>& j0, int maxIterations, bool throwSingular) {
    const auto restore = [&] {
        x = x0;
        for (size_t i = 0; i < s.devices.size(); ++i) {
            s.devices[i].j[0] = j0[2 * i];
            s.devices[i].j[1] = j0[2 * i + 1];
        }
    };
    Pass q = p;
    q.snapOpAmps = true;
    for (int pass = 0; pass < 2; ++pass) {
        restore();
        if (pass == 1)
            // Reflect the differential input: the first stamp then picks the other rail.  Near a
            // switching point the iteration can settle in the basin of the rail the inputs no
            // longer demand, and that result is not a true solution.
            for (const Device& d : s.devices) {
                if (d.c.kind != Kind::OpAmp) continue;
                const int ip = d.p[1], im = d.p[2];
                if (ip >= 0 && im >= 0)
                    x[static_cast<size_t>(im)] = 2.0 * x[static_cast<size_t>(ip)] - x[static_cast<size_t>(im)];
                else if (ip >= 0)
                    x[static_cast<size_t>(ip)] = -x[static_cast<size_t>(ip)];
                else if (im >= 0)
                    x[static_cast<size_t>(im)] = -x[static_cast<size_t>(im)];
            }
        if (s.newton(q, x, maxIterations, throwSingular) && snappedSolution(s, x)) return true;
    }
    restore();
    return false;
}

}  // namespace ohm::sim