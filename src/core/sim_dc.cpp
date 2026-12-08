// src/core/sim_dc.cpp - the operating point: plain Newton, then gmin stepping, then source stepping.
#include "sim_snap.h"
#include "sim_system.h"

#include <algorithm>

namespace ohm::sim {

void operatingPoint(System& s, std::vector<double>& x) {
    Pass p;
    p.mode = Pass::Mode::DC;
    p.t = 0;
    p.gmin = kGmin;
    p.sourceScale = 1;

    // One Newton attempt.  A singular matrix while iterating is not yet proof that the circuit has no
    // solution - a diverged guess can make the matrix collapse - so it only ends this attempt; the
    // callers below retry with stronger helpers and the error is thrown once every strategy has failed.
    // A failed attempt puts x and the junction voltages back, so the next attempt starts from a clean
    // state instead of inheriting the iterate that failed.
    bool sawSingular = false;
    const bool opAmps = hasOpAmps(s);
    auto attempt = [&](double gmin, double scale) {
        p.gmin = gmin;
        p.sourceScale = scale;
        const std::vector<double> backupX = x;
        std::vector<double> backupJ;
        backupJ.reserve(2 * s.devices.size());
        for (const Device& d : s.devices) {
            backupJ.push_back(d.j[0]);
            backupJ.push_back(d.j[1]);
        }
        auto restore = [&] {
            x = backupX;
            for (size_t i = 0; i < s.devices.size(); ++i) {
                s.devices[i].j[0] = backupJ[2 * i];
                s.devices[i].j[1] = backupJ[2 * i + 1];
            }
        };
        bool ok = false;
        try {
            ok = s.newton(p, x, 100, true);
            // Positive feedback can make Newton jump for ever between the linear region and a
            // limit: try again from the starting state with every op-amp at a rail, and accept the
            // result only when it is a true solution.
            if (!ok && opAmps) ok = snapRetry(s, p, x, backupX, backupJ, 100, true);
        } catch (const CircuitError&) {
            sawSingular = true;
        }
        if (!ok) restore();
        return ok;
    };

    // Plain Newton first, from a flat guess.
    std::fill(x.begin(), x.end(), 0.0);
    s.resetJunctions();
    if (attempt(kGmin, 1)) return;

    // gmin stepping: start with a strong conductance from every node to ground and lower it by
    // decades, each time continuing from the last solution instead of a flat guess.
    // Only a solution at kGmin itself is the circuit's own; anything before that belongs to a different circuit.
    std::fill(x.begin(), x.end(), 0.0);
    s.resetJunctions();
    bool stepped = true;
    for (double gmin = 1e-2; stepped && gmin > kGmin * 5; gmin *= 0.1) stepped = attempt(gmin, 1);
    if (stepped && attempt(kGmin, 1)) return;

    // Source stepping: walk the scale from 0 to 1, halving the step on failure.
    double scale = 0, step = 0.5;
    std::fill(x.begin(), x.end(), 0.0);
    s.resetJunctions();
    if (!attempt(kGmin, 0.0)) throw CircuitError("The operating point could not be found");
    while (scale < 1.0) {
        const double target = std::min(1.0, scale + step);
        if (attempt(kGmin, target)) {
            scale = target;
            step = std::min(step * 2, 0.5);
        } else {
            step *= 0.5;
            if (step < 1e-9) break;
        }
    }
    if (scale >= 1.0) return;
    throw CircuitError(sawSingular
                           ? "The circuit cannot be solved: voltage sources, inductors or op-amp outputs "
                             "may form a loop without resistance"
                           : "The operating point could not be found");
}

}  // namespace ohm::sim

namespace ohm {

Solution solveDC(const Circuit& c) {
    sim::System s(c);
    std::vector<double> x(static_cast<size_t>(s.dim()), 0.0);
    sim::operatingPoint(s, x);

    sim::Pass p;
    p.mode = sim::Pass::Mode::DC;
    p.t = 0;
    p.gmin = sim::kGmin;
    p.sourceScale = 1;

    Solution sol;
    std::vector<std::string> names(static_cast<size_t>(s.nodeCount()));
    for (const auto& [name, idx] : s.nodeIndex)
        if (idx >= 0) names[static_cast<size_t>(idx)] = name;
    sol.voltages["0"] = 0;
    for (int k = 0; k < s.nodeCount(); ++k) sol.voltages[names[static_cast<size_t>(k)]] = x[static_cast<size_t>(k)];
    for (const auto& d : s.devices) sol.currents[d.c.id] = s.current(d, x, p);
    return sol;
}

}  // namespace ohm