// src/core/sim_transient.cpp - the live transient simulation: fixed step, trapezoidal with backward
// Euler for the first step and for the step after a change; failed steps are retried as backward
// Euler substeps before an error is thrown.  The stepping itself lives in sim_stepper.h and is
// shared with the transient analysis of analysis.h.
#include "circuit.h"
#include "sim_stepper.h"

#include <cmath>
#include <memory>
#include <string>
#include <utility>

namespace ohm {

struct Simulator::Impl {
    Impl(const Circuit& c, double step) : st(c), dt(step) {
        if (!(dt > 0) || !std::isfinite(dt)) throw CircuitError("The time step must be a positive number");
    }
    sim::Stepper st;
    double dt;
};

Simulator::Simulator(const Circuit& c, double dt) : p(std::make_unique<Impl>(c, dt)) {}

Simulator::~Simulator() = default;
Simulator::Simulator(Simulator&&) noexcept = default;
Simulator& Simulator::operator=(Simulator&&) noexcept = default;

void Simulator::step() {
    sim::Stepper& st = p->st;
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
    sim::Stepper& st = p->st;
    const auto it = st.sys.deviceIndex.find(changed.id);
    if (it == st.sys.deviceIndex.end()) throw CircuitError("There is no part named " + changed.id);
    sim::Device& d = *st.sys.devices[static_cast<size_t>(it->second)];
    if (d.comp.type != changed.type) throw CircuitError(changed.id + ": an update must keep the type of the part");
    if (d.comp.nodes != changed.nodes) throw CircuitError(changed.id + ": an update must keep the nodes of the part");
    if (d.comp.refs != changed.refs) throw CircuitError(changed.id + ": an update must keep the parts it names");
    if (d.comp.expr != changed.expr) throw CircuitError(changed.id + ": an update must keep the expression");
    if (d.comp.type == "B" && d.comp.get("output") != changed.get("output"))
        throw CircuitError(changed.id + ": an update cannot turn a voltage source into a current source");
    const std::string error = checkComponent(changed);
    if (!error.empty()) throw CircuitError(error);
    const Component before = d.comp;
    d.comp = changed;  // the state, the junction voltages and the indices carry on
    if (d.internalNodeCount() != static_cast<int>(d.inner.size())) {
        d.comp = before;
        throw CircuitError(changed.id + ": an update cannot add or remove the series resistance (0 to more or back)");
    }
    d.read();
    st.beNext = true;
}

}  // namespace ohm