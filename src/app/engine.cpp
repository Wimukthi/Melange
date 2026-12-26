// src/app/engine.cpp - the live simulation: one ring buffer of min/max slices per probe, errors as text.
#include "engine_internal.h"

#include <cmath>
#include <memory>
#include <utility>

namespace ohm {

Engine::Engine() : p(std::make_unique<Impl>()) {}
Engine::~Engine() { setThreaded(false); }

Engine::Hold::Hold(const Engine& e) : e_(&e) {
    e.p->want.fetch_add(1);
    e.p->mtx.lock();
    e.p->want.fetch_sub(1);
}

void Engine::Hold::release() {
    if (e_ == nullptr) return;
    e_->p->mtx.unlock();
    e_ = nullptr;
}

void Engine::setThreaded(bool on) {
    Impl& I = *p;
    if (on == I.threaded) return;
    if (on) {
        I.quit = false;
        I.stopping = false;
        I.threaded = true;
        I.worker = std::thread([&I] { I.workLoop(); });
        return;
    }
    I.stopping = true;
    {
        std::lock_guard lock(I.wakeM);
        I.quit = true;
    }
    I.wake.notify_all();
    I.worker.join();
    I.threaded = false;
}

void Engine::Impl::workLoop() {
    for (;;) {
        {
            std::unique_lock lock(wakeM);
            wake.wait(lock, [this] { return quit || pending; });
            if (quit) return;
            pending = false;
        }
        // Steps while there is time owed, a few milliseconds at a time; between them, and within 16 steps when the
        // window asks, the engine is free.
        while (!stopping.load()) {
            while (want.load() > 0) std::this_thread::yield();
            std::lock_guard lock(mtx);
            if (!running || !sim || !err.empty() || !(dt > 0)) break;
            const long long n = static_cast<long long>(owed / dt);
            if (n <= 0) break;
            const int ran = runSteps(n, 0.004);
            owed = std::max(0.0, owed - ran * dt);
        }
    }
}

void Engine::restart(const Schematic& s) {
    const Hold hold(*this);
    Impl& I = *p;
    I.err.clear();
    I.warns.clear();
    I.sim.reset();
    I.net = {};
    I.view = {};
    I.probes.clear();
    I.ghosts.clear();
    I.lights.clear();
    I.lightSteps = 0;
    I.realKinds.clear();
    I.components.clear();
    I.compIndex.clear();
    I.owed = 0;
    I.forgetRate();
    I.curSliceT = 0;
    try {
        I.net = buildNetlist(s);
        I.warns = I.net.warnings;
        I.view = sheetView(I.net, I.prefix);
        I.sim = std::make_unique<Simulator>(I.net.circuit, s.dt);
        I.realKinds = s.real ? s.realKinds : std::vector<RealKind>{};
        if (s.real) I.sim->setNoise(true, 1);   // real parts are noisy: thermal and shot noise at their true levels
        I.dt = s.dt;
        I.spDiv = s.secondsPerDiv > 0 ? s.secondsPerDiv : 1e-3;
        I.setSliceWidth();
        I.components = I.net.circuit.components;
        for (size_t i = 0; i < I.components.size(); ++i) I.compIndex[I.components[i].id] = static_cast<int>(i);
        // The probes in document order; their node strings live in I.net.probes and stay put.
        for (const std::string& id : I.net.probeIds) {
            Impl::Probe pr;
            pr.id = id;
            if (auto it = I.net.probes.find(pr.id); it != I.net.probes.end()) {
                pr.node = &it->second;
                pr.ground = it->second == "0";
            }
            if (auto it = I.net.probeParts.find(pr.id); it != I.net.probeParts.end()) pr.part = it->second;
            pr.ring.resize(kRingSize);
            I.probes.push_back(std::move(pr));
        }
        I.rateParts();
        I.findLights();
        I.makeGhosts(s);
        I.sample();  // the initial state belongs to the first slice too
    } catch (const CircuitError& e) {
        I.err = e.what();
        I.sim.reset();
    }
}

void Engine::update(const Component& whole) {
    const Hold hold(*this);
    Impl& I = *p;
    if (!I.sim) return;
    // A real part's own parts follow its value (an electrolytic's ESR its capacitance): each is updated alike.
    Component two = whole;
    if (two.nodes.size() != 2) two.nodes = { "a", "b" };
    std::vector<Component> list;
    try {
        list = I.realKinds.empty() ? std::vector<Component>{ whole } : realParts(two, I.realKinds);
    } catch (const CircuitError& e) {
        I.err = e.what();
        I.running = false;
        return;
    }
    for (const Component& changed : list) {
        bool burnt = false;   // a burnt part keeps its new values for replace() and stays open
        for (Impl::Rated& r : I.rated)
            if (r.s.id == changed.id && r.s.burnt) {
                const std::vector<std::string> nodes = r.original.nodes;
                r.original = changed;
                r.original.nodes = nodes;
                burnt = true;
            }
        if (!burnt) Impl::updateOne(I, changed);
        I.updateGhosts(changed);
    }
}

void Engine::Impl::updateOne(Impl& I, const Component& changed) {
    const auto it = I.compIndex.find(changed.id);
    if (it == I.compIndex.end()) return;
    Component updated = changed;
    const Component& old = I.components[static_cast<size_t>(it->second)];
    updated.nodes = old.nodes;  // the nodes never change here
    updated.refs = old.refs;    // nor the parts it names, which a sheet's parts call otherwise
    if (updated.type == "B") updated.expr = old.expr;
    try {
        I.sim->update(updated);
        I.components[static_cast<size_t>(it->second)] = updated;
    } catch (const CircuitError& e) {
        I.err = e.what();
        I.running = false;
    }
}

void Engine::setSecondsPerDiv(double s) {
    const Hold hold(*this);
    Impl& I = *p;
    if (!(s > 0) || !std::isfinite(s)) return;
    if (I.spDiv != s) I.forgetRate();
    I.spDiv = s;  // keeps running; the history stays as far as it fits
    I.setSliceWidth();
}

double Engine::secondsPerDiv() const { return p->spDiv; }

void Engine::setRunning(bool on) {
    const Hold hold(*this);
    if (p->running != on) p->forgetRate();
    p->running = on;
}
bool Engine::running() const {
    const Hold hold(*this);
    return p->running;
}

void Engine::advance(double wall, double budget) {
    const Hold hold(*this);
    Impl& I = *p;
    if (!I.running || !I.sim || !I.err.empty() || !(I.dt > 0)) return;
    I.measureRate(wall);
    if (I.threaded) {
        // The thread has the time; what it could not do by the next frame is not owed for long, or a circuit too slow
        // for this PC would collect a debt that keeps it at full load later.
        const double add = I.owedFor(wall);
        I.owed = std::min(I.owed + add, 2.0 * add + I.dt);
        {
            std::lock_guard lock(I.wakeM);
            I.pending = true;
        }
        I.wake.notify_one();
        return;
    }
    I.owed += I.owedFor(wall);
    const long long want = static_cast<long long>(I.owed / I.dt);
    if (want <= 0) return;
    const int ran = I.runSteps(want, budget > 0 ? budget : 0.008);
    I.owed -= ran * I.dt;
    // A circuit that is too slow for this PC runs slower; it must not collect a debt that keeps it at full load later.
    if (I.owed < 0 || ran < want) I.owed = 0;
}

void Engine::simulate(double seconds) {
    const Hold hold(*this);
    Impl& I = *p;
    if (!I.sim || !I.err.empty() || !(I.dt > 0)) return;
    const long long n = std::llround(seconds / I.dt);  // exactly this much circuit time
    if (n > 0) I.runSteps(n, 0);
}

double Engine::time() const {
    const Hold hold(*this);
    return p->sim ? p->sim->time() : 0.0;
}

std::string Engine::error() const {
    const Hold hold(*this);
    return p->err;
}
const std::vector<std::string>& Engine::warnings() const { return p->warns; }
const Netlist& Engine::netlist() const { return p->view; }

void Engine::showSheet(const std::string& prefix) {
    const Hold hold(*this);
    p->prefix = prefix;
    p->view = sheetView(p->net, prefix);
}

double Engine::nodeVoltage(const std::string& node) const {
    const Hold hold(*this);
    const Impl& I = *p;
    if (!I.sim) return 0;
    try {
        return I.sim->voltage(node);
    } catch (const CircuitError&) {
        return 0;
    }
}

double Engine::pinVoltage(const std::string& part, int pin) const {
    const Impl& I = *p;
    if (!I.sim) return 0;
    const auto it = I.view.pinNodes.find(part);
    if (it == I.view.pinNodes.end() || pin < 0 || pin >= static_cast<int>(it->second.size())) return 0;
    return nodeVoltage(it->second[static_cast<size_t>(pin)]);
}

double Engine::current(const std::string& part) const {
    const Hold hold(*this);
    const Impl& I = *p;
    if (!I.sim) return 0;
    try {
        return I.sim->current(I.prefix + part);
    } catch (const CircuitError&) {
        return 0;
    }
}

}  // namespace ohm