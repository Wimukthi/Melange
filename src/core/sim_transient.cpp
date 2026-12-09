// src/core/sim_transient.cpp - the live transient simulation: fixed step, trapezoidal with backward
// Euler for the first step and for the step after a change; failed steps are retried as backward
// Euler substeps before an error is thrown.
#include "circuit.h"
#include "sim_settle.h"
#include "sim_snap.h"
#include "sim_system.h"

#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>

namespace ohm {

namespace {

struct State {
    explicit State(const Circuit& c)
        : sys(c), x(static_cast<size_t>(sys.dim()), 0.0), saveX(x), stepX(x),
          saveNow(sys.now), savePrev(sys.prev), stepNow(sys.now), stepPrev(sys.prev) {
        sys.startTransient(x, false);  // the simulation starts from the ic values, no operating point
        for (const std::unique_ptr<sim::Device>& d : sys.devices)
            if (d->snaps()) opAmps = true;
        settleBuffers.anchor.resize(x.size());
        settleBuffers.anchorNow.resize(sys.now.size());
    }

    void save() {
        saveX = x;
        saveNow = sys.now;
        savePrev = sys.prev;
        savedTime = time;
    }

    void restore() {
        x = saveX;
        sys.now = saveNow;
        sys.prev = savePrev;
        time = savedTime;
    }

    /// One step of size h; backwardEuler picks the stiff integration.  True when it converged.
    /// `mayFlip` also looks for a state far from the present one, see sim_settle.h.
    bool runStep(double h, bool backwardEuler, bool mayFlip = false) {
        sim::Pass p;
        p.mode = sim::Pass::Mode::Transient;
        p.t = time + h;  // sources are evaluated at the end of the step
        p.h = h;
        p.trapezoidal = !backwardEuler;
        p.gmin = sim::kGmin;
        p.sourceScale = 1;
        stepX = x;
        stepNow = sys.now;
        stepPrev = sys.prev;  // the starting state, for the retries below
        bool ok = sys.newton(p, x, 50, false);
        // Positive feedback can make Newton jump for ever between the linear region and a limit:
        // try again from the starting state with every op-amp at a rail, and accept the result
        // only when it is a true solution.
        if (!ok && opAmps) ok = sim::snapRetry(sys, p, x, stepX, stepNow, 50, false);
        if (!ok && mayFlip) {
            x = stepX;
            sys.now = stepNow;
            ok = sim::settle(sys, p, x, settleBuffers);
        }
        if (!ok) return false;
        sys.accept();  // the state of every C and L moves to the end of the step
        time += h;
        return true;
    }

    /// The same span of time as `count` backward Euler substeps.
    bool runSubsteps(double h, int count, bool mayFlip) {
        for (int k = 0; k < count; ++k)
            if (!runStep(h / static_cast<double>(count), true, mayFlip)) return false;
        return true;
    }

    sim::System sys;
    std::vector<double> x, saveX, stepX, saveNow, savePrev, stepNow, stepPrev;
    double time = 0, savedTime = 0;
    long long stepCount = 0;
    sim::SettleBuffers settleBuffers;
    bool opAmps = false;
    bool beNext = true;  // the first step, and the step after update(), is backward Euler
};

}  // namespace

struct Simulator::Impl {
    Impl(const Circuit& c, double step) : st(c), dt(step) {
        if (!(dt > 0) || !std::isfinite(dt)) throw CircuitError("The time step must be a positive number");
    }
    State st;
    double dt;
};

Simulator::Simulator(const Circuit& c, double dt) : p(std::make_unique<Impl>(c, dt)) {}

Simulator::~Simulator() = default;
Simulator::Simulator(Simulator&&) noexcept = default;
Simulator& Simulator::operator=(Simulator&&) noexcept = default;

void Simulator::step() {
    State& st = p->st;
    st.save();
    const bool be = st.beNext;
    st.beNext = false;
    if (st.runStep(p->dt, be)) {
        ++st.stepCount;
        st.time = static_cast<double>(st.stepCount) * p->dt;  // no sum of small numbers
        return;
    }
    st.restore();
    if (st.runSubsteps(p->dt, 8, true)) {
        ++st.stepCount;
        st.time = static_cast<double>(st.stepCount) * p->dt;
        return;
    }
    st.restore();
    if (st.runSubsteps(p->dt, 64, true)) {
        ++st.stepCount;
        st.time = static_cast<double>(st.stepCount) * p->dt;
        return;
    }
    st.restore();  // a step that fails for good leaves no half-finished state behind
    throw CircuitError("The simulation step did not converge; try a smaller time step");
}

double Simulator::time() const { return static_cast<double>(p->st.stepCount) * p->dt; }

double Simulator::voltage(const std::string& node) const {
    const auto& sys = p->st.sys;
    const auto it = sys.nodeIndex.find(node);
    if (it == sys.nodeIndex.end()) throw CircuitError("There is no node named " + node);
    return it->second >= 0 ? p->st.x[static_cast<size_t>(it->second)] : 0.0;
}

double Simulator::current(const std::string& id) const {
    const auto& sys = p->st.sys;
    const auto it = sys.deviceIndex.find(id);
    if (it == sys.deviceIndex.end()) throw CircuitError("There is no part named " + id);
    sim::Pass pass;
    pass.mode = sim::Pass::Mode::Transient;
    pass.t = p->st.time;
    pass.h = p->dt;
    pass.trapezoidal = true;
    pass.gmin = sim::kGmin;
    pass.sourceScale = 1;
    return sys.current(*sys.devices[static_cast<size_t>(it->second)], p->st.x, pass);
}

void Simulator::update(const Component& changed) {
    State& st = p->st;
    const auto it = st.sys.deviceIndex.find(changed.id);
    if (it == st.sys.deviceIndex.end()) throw CircuitError("There is no part named " + changed.id);
    sim::Device& d = *st.sys.devices[static_cast<size_t>(it->second)];
    if (d.comp.type != changed.type) throw CircuitError(changed.id + ": an update must keep the type of the part");
    if (d.comp.nodes != changed.nodes) throw CircuitError(changed.id + ": an update must keep the nodes of the part");
    const std::string error = checkComponent(changed);
    if (!error.empty()) throw CircuitError(error);
    d.comp = changed;  // the state, the junction voltages and the indices carry on
    d.read();
    st.beNext = true;
}

}  // namespace ohm