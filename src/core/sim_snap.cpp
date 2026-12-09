// src/core/sim_snap.cpp - the op-amp snap retry, declared in sim_snap.h.
#include "sim_snap.h"

#include <cstddef>

namespace ohm::sim {

bool hasOpAmps(const System& s) {
    for (const std::unique_ptr<Device>& d : s.devices)
        if (d->snaps()) return true;
    return false;
}

namespace {

/// True when every op-amp sits at the rail its inputs demand, see Device::snapHolds.
bool snappedSolution(const System& s, const std::vector<double>& x) {
    for (const std::unique_ptr<Device>& d : s.devices)
        if (d->snaps() && !d->snapHolds(x.data())) return false;
    return true;
}

}  // namespace

bool snapRetry(System& s, const Pass& p, std::vector<double>& x, const std::vector<double>& x0,
               const std::vector<double>& now0, int maxIterations, bool throwSingular) {
    const auto restore = [&] {
        x = x0;
        s.now = now0;
    };
    Pass q = p;
    q.snapOpAmps = true;
    for (int pass = 0; pass < 2; ++pass) {
        restore();
        if (pass == 1)
            // Reflect the differential input: the first snap pass then picks the other rail.  Near a
            // switching point the iteration can settle in the basin of the rail the inputs no longer
            // demand, and that result is not a true solution.
            for (const std::unique_ptr<Device>& d : s.devices) {
                if (!d->snaps()) continue;
                const int ip = d->pins[1], im = d->pins[2];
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