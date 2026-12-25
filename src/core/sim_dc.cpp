// src/core/sim_dc.cpp - the operating point: plain Newton, then gmin stepping, then source stepping.
#include "sim_digital.h"
#include "sim_snap.h"
#include "sim_system.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>

namespace ohm::sim {

namespace {

void analogPoint(System& s, std::vector<double>& x) {
    Pass p;
    p.mode = Pass::Mode::DC;
    p.t = 0;
    p.gmin = kGmin;
    p.sourceScale = 1;

    // One Newton attempt.  A singular matrix while iterating is not yet proof that the circuit has no
    // solution - a diverged guess can make the matrix collapse - so it only ends this attempt; the
    // callers below retry with stronger helpers and the error is thrown once every strategy has failed.
    // A failed attempt puts x and the state back, so the next attempt starts from a clean state
    // instead of inheriting the iterate that failed.
    bool sawSingular = false;
    const bool opAmps = hasOpAmps(s);
    auto attempt = [&](double gmin, double scale) {
        p.gmin = gmin;
        p.sourceScale = scale;
        const std::vector<double> backupX = x;
        const std::vector<double> backupNow = s.now;
        auto restore = [&] {
            x = backupX;
            s.now = backupNow;
        };
        bool ok = false;
        try {
            ok = s.newton(p, x, 100, true);
            // Positive feedback can make Newton jump for ever between the linear region and a
            // limit: try again from the starting state with every op-amp at a rail, and accept the
            // result only when it is a true solution.
            if (!ok && opAmps) ok = snapRetry(s, p, x, backupX, backupNow, 100, true);
        } catch (const CircuitError&) {
            if (!p.search) sawSingular = true;   // the search tries solutions far off
        }
        if (!ok) restore();
        return ok;
    };

    // Plain Newton first, from a flat guess.
    std::fill(x.begin(), x.end(), 0.0);
    s.resetGuess();
    if (attempt(kGmin, 1)) return;

    // gmin stepping: start with a strong conductance from every node to ground and lower it by
    // decades, each time continuing from the last solution instead of a flat guess.
    // Only a solution at kGmin itself is the circuit's own; anything before that belongs to a different circuit.
    std::fill(x.begin(), x.end(), 0.0);
    s.resetGuess();
    bool stepped = true;
    for (double gmin = 1e-2; stepped && gmin > kGmin * 5; gmin *= 0.1) stepped = attempt(gmin, 1);
    if (stepped && attempt(kGmin, 1)) return;

    // Source stepping: walk the scale from 0 to 1, halving the step on failure.
    const auto sourceStepping = [&] {
        double scale = 0, step = 0.5;
        std::fill(x.begin(), x.end(), 0.0);
        s.resetGuess();
        const bool zero = attempt(kGmin, 0.0);
        for (int tries = 0; zero && scale < 1.0 && tries < 200; ++tries) {
            const double target = std::min(1.0, scale + step);
            if (attempt(kGmin, target)) {
                scale = target;
                step = std::min(step * 2, 0.5);
            } else {
                step *= 0.5;
                if (step < 1e-9) break;
            }
        }
        return scale >= 1.0;
    };
    if (sourceStepping()) return;

    // With the search of Newton (Pass::search), which sources with sharp corners need: plain, then gmin stepping, then source stepping.
    p.search = true;
    std::fill(x.begin(), x.end(), 0.0);
    s.resetGuess();
    if (attempt(kGmin, 1)) return;
    stepped = true;
    for (double gmin = 1e-2; stepped && gmin > kGmin * 5; gmin *= 0.1) stepped = attempt(gmin, 1);
    if (stepped && attempt(kGmin, 1)) return;
    if (sourceStepping()) return;

    // Inductors in a loop: their currents are unknown unless each has a little resistance.
    p.search = false;
    p.coil = 1e-3;
    std::fill(x.begin(), x.end(), 0.0);
    s.resetGuess();
    if (sawSingular && attempt(kGmin, 1)) {
        bool sane = true;   // not a voltage source across one
        for (size_t k = static_cast<size_t>(s.nodeCount()); k < x.size(); ++k) sane = sane && std::fabs(x[k]) < 500;
        if (sane) return;
    }
    throw CircuitError(sawSingular
                           ? "The circuit cannot be solved: voltage sources, inductors or op-amp outputs "
                             "may form a loop without resistance"
                           : "The operating point could not be found");
}

}  // namespace

void operatingPoint(System& s, std::vector<double>& x) {
    if (!s.digital) return analogPoint(s, x);
    s.digital->reset();
    // Solve, read the levels, solve again until they agree.  A circuit that cannot rest (an oscillator around a gate)
    // is left at the last solution: its transient starts from there.
    for (int round = 0; round < 40; ++round) {
        analogPoint(s, x);
        if (!s.digital->settle(x)) return;
    }
    analogPoint(s, x);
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
    std::vector<std::string> names(static_cast<size_t>(s.outerNodeCount()));
    for (const auto& [name, idx] : s.nodeIndex)
        if (idx >= 0) names[static_cast<size_t>(idx)] = name;
    sol.voltages["0"] = 0;
    for (int k = 0; k < s.outerNodeCount(); ++k) sol.voltages[names[static_cast<size_t>(k)]] = x[static_cast<size_t>(k)];
    for (const std::unique_ptr<sim::Device>& d : s.devices) sol.currents[d->comp.id] = s.current(*d, x, p);
    return sol;
}

}  // namespace ohm