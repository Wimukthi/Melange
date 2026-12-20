// src/app/engine_ghosts.cpp - Real mode's tolerance ghosts: the circuit built again with every resistor, capacitor and
// inductor somewhere within its kind's tolerance (`tol`), stepped beside the real run, so the scope can show the spread
// a batch of real builds would have.  The spreads are the same at every restart (fixed seeds), so a picture repeats.
#include "engine_internal.h"

#include <random>

namespace ohm {

namespace {
constexpr int kGhosts = 8;
}

void Engine::Impl::makeGhosts(const Schematic& s) {
    ghosts.clear();
    if (!s.real || !s.ghosts || realKinds.empty() || probes.empty()) return;
    for (int g = 0; g < kGhosts; ++g) {
        Ghost ghost;
        Circuit c = net.circuit;
        std::mt19937 rng(0x5EEDu + 7919u * static_cast<unsigned>(g));
        std::uniform_real_distribution<double> spread(-1.0, 1.0);   // anywhere within the tolerance, as a batch has
        bool any = false;
        for (Component& comp : c.components) {
            if (comp.id.find('#') != std::string::npos || (comp.type != "R" && comp.type != "C" && comp.type != "L")) continue;
            const RealKind* k = realKindOf(comp, realKinds);
            if (k == nullptr) continue;
            double tol = 0;
            try {
                tol = realValues(*k, comp).at("tol");
            } catch (const CircuitError&) {
                continue;
            }
            if (tol <= 0) continue;
            const double f = 1.0 + std::min(tol, 0.9) * spread(rng);
            comp.set("value", comp.get("value") * f);
            ghost.factor[comp.id] = f;
            any = true;
        }
        if (!any) return;   // nothing has a tolerance: every ghost would be the real run
        try {
            ghost.sim = std::make_unique<Simulator>(c, dt);
            ghost.sim->setNoise(true, 2u + static_cast<unsigned>(g));   // each build its own noise
        } catch (const CircuitError&) {
            continue;
        }
        for (const Probe& pr : probes) {
            Probe copy;
            copy.id = pr.id;
            copy.node = pr.node;
            copy.ground = pr.ground;
            copy.part = pr.part;
            copy.ring.resize(kRingSize);
            ghost.probes.push_back(std::move(copy));
        }
        ghosts.push_back(std::move(ghost));
    }
    if (!ghosts.empty() && !workers) workers = std::make_unique<Workers>();
}

void Engine::Impl::startGhosts(long long steps) {
    // Each ghost on its own: its steps, its samples and its slices, which end where the main run's do (the same dt,
    // the same step count).  Nothing here touches the main run or another ghost.
    ghostSteps = steps;
    for (Ghost& g : ghosts) g.sliceT = curSliceT;
    if (!ghostTask) {
        ghostTask = [this](int i) {
            Ghost& g = ghosts[static_cast<size_t>(i)];
            for (long long k = 0; k < ghostSteps && g.sim; ++k) {
                try {
                    g.sim->step();
                } catch (const CircuitError&) {
                    g.sim.reset();   // this spread does not run: the others carry on
                    break;
                }
                sampleInto(*g.sim, g.probes);
                while (sliceW > 0 && g.sim->time() >= g.sliceT + sliceW) {
                    pushInto(g.probes, g.sliceT);
                    g.sliceT += sliceW;
                }
            }
        };
    }
    workers->start(static_cast<int>(ghosts.size()), &ghostTask);
}

void Engine::Impl::finishGhosts() {
    workers->wait();
    for (const auto& [id, celsius] : ghostTemps)
        for (Ghost& g : ghosts)
            if (g.sim) {
                try {
                    g.sim->setTemperature(id, celsius);
                } catch (const CircuitError&) {
                }
            }
    ghostTemps.clear();
}

void Engine::Impl::updateGhosts(const Component& changed) {
    const auto at = compIndex.find(changed.id);
    if (at == compIndex.end()) return;
    const Component& now = components[static_cast<size_t>(at->second)];
    for (Ghost& g : ghosts) {
        if (!g.sim) continue;
        Component u = changed;
        u.nodes = now.nodes;
        u.refs = now.refs;
        u.expr = now.expr;
        if (const auto f = g.factor.find(changed.id); f != g.factor.end()) u.set("value", u.get("value") * f->second);
        try {
            g.sim->update(u);
        } catch (const CircuitError&) {
            g.sim.reset();
        }
    }
}

}  // namespace ohm
