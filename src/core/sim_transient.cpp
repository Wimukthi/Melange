// src/core/sim_transient.cpp - the live transient simulation: a fixed output step dt, reached by the internal steps of
// the transient analysis (sim_control.h: truncation-error control, breakpoints on source corners, backward Euler after
// the start and after a change).  The stepping itself is shared with run() in analysis.h.
#include "circuit.h"
#include "sim_control.h"

#include <cmath>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace ohm {

struct Simulator::Impl {
    Impl(const Circuit& c, double step) : st(c), dt(checked(step)), ctl(st, dt) { ctl.setStepCap(64); }
    static double checked(double step) {
        if (!(step > 0) || !std::isfinite(step)) throw CircuitError("The time step must be a positive number");
        return step;
    }
    sim::Stepper st;
    double dt;
    sim::StepControl ctl;
    std::vector<double> keepX, keepNow, keepPrev;
    sim::LogicState keepLogic;   ///< the point step() started from, for a step that fails for good
    bool noise = false;
    std::mt19937 rng;
    std::normal_distribution<double> gauss{0.0, 1.0};
    std::vector<sim::NoiseSource> sources;   ///< reused: no allocation per step once it has grown

    /// This step's noise currents: each source's power spectral density over the band 0 .. 1/(2 dt).
    void drawNoise() {
        std::vector<double>& rhs = st.sys.noiseRhs;
        std::fill(rhs.begin(), rhs.end(), 0.0);
        sources.clear();
        const double nyquist = 0.5 / dt;
        for (const std::unique_ptr<sim::Device>& d : st.sys.devices) d->noise(st.x.data(), nyquist, sources);
        for (const sim::NoiseSource& s : sources) {
            if (!(s.psd > 0) || !std::isfinite(s.psd)) continue;
            const double i = std::sqrt(s.psd * nyquist) * gauss(rng);
            if (s.a >= 0) rhs[static_cast<size_t>(s.a)] -= i;
            if (s.b >= 0) rhs[static_cast<size_t>(s.b)] += i;
        }
    }
};

Simulator::Simulator(const Circuit& c, double dt) : p(std::make_unique<Impl>(c, dt)) {}

Simulator::~Simulator() = default;
Simulator::Simulator(Simulator&&) noexcept = default;
Simulator& Simulator::operator=(Simulator&&) noexcept = default;

void Simulator::step() {
    sim::Stepper& st = p->st;
    p->keepX = st.x;
    p->keepNow = st.sys.now;
    p->keepPrev = st.sys.prev;
    if (st.sys.digital) p->keepLogic = st.sys.digital->state;
    const double t0 = st.time;
    if (p->noise) p->drawNoise();
    try {
        p->ctl.advance(st, static_cast<double>(st.stepCount + 1) * p->dt);   // no sum of small numbers
    } catch (const CircuitError&) {
        st.x = p->keepX;   // a step that fails for good leaves no half-finished state behind
        st.sys.now = p->keepNow;
        st.sys.prev = p->keepPrev;
        if (st.sys.digital) st.sys.digital->state = p->keepLogic;
        st.time = t0;
        for (sim::Device* d : st.delays) d->rewind(t0);
        p->ctl.restart(st);
        throw;
    }
    ++st.stepCount;
}

double Simulator::time() const { return static_cast<double>(p->st.stepCount) * p->dt; }

double Simulator::voltage(const std::string& node) const {
    const auto& sys = p->st.sys;
    const auto it = sys.nodeIndex.find(node);
    if (it == sys.nodeIndex.end()) throw CircuitError("There is no node named " + node);
    return it->second >= 0 ? p->st.x[static_cast<size_t>(it->second)] : 0.0;
}

int Simulator::nodeHandle(const std::string& node) const {
    const auto& sys = p->st.sys;
    const auto it = sys.nodeIndex.find(node);
    if (it == sys.nodeIndex.end()) throw CircuitError("There is no node named " + node);
    return it->second;
}

double Simulator::voltageAt(int handle) const { return handle >= 0 ? p->st.x[static_cast<size_t>(handle)] : 0.0; }

int Simulator::partHandle(const std::string& id) const {
    const auto& sys = p->st.sys;
    const auto it = sys.deviceIndex.find(id);
    if (it == sys.deviceIndex.end()) throw CircuitError("There is no part named " + id);
    return it->second;
}

std::vector<MicroStatus> Simulator::micros() const {
    std::vector<MicroStatus> out;
    if (!p->st.sys.digital) return out;
    const sim::Digital& d = *p->st.sys.digital;
    for (const sim::MicroDevice* m : d.micros()) {
        const sim::MicroState& s = d.state.micros[static_cast<size_t>(m->index)];
        MicroStatus k;
        k.id = m->comp.id.substr(0, m->comp.id.rfind('.'));
        k.chip = m->chip().name;
        k.log = m->log();
        k.error = s.c.error;
        k.errorLine = s.c.errorLine;
        k.held = s.held;
        k.program = m->machine().code() != nullptr;
        out.push_back(std::move(k));
    }
    return out;
}

double Simulator::current(const std::string& id) const { return currentAt(partHandle(id)); }

double Simulator::currentAt(int handle) const {
    const auto& sys = p->st.sys;
    sim::Pass pass;
    pass.mode = sim::Pass::Mode::Transient;
    pass.t = p->st.time;
    pass.h = p->ctl.lastStep();   // as the transient analysis records it
    pass.trapezoidal = true;
    pass.gmin = sim::kGmin;
    pass.sourceScale = 1;
    return sys.current(*sys.devices[static_cast<size_t>(handle)], p->st.x, pass);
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
    if ((d.comp.type == "B" || d.comp.type == "Laplace") && d.comp.get("output") != changed.get("output"))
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
    if (st.sys.digital) st.sys.digital->reread(st.time);
    p->ctl.restart(st);   // the history starts again with a short backward Euler step
}

void Simulator::setNoise(bool on, unsigned seed) {
    p->noise = on;
    p->rng.seed(seed);
    p->gauss.reset();
    p->st.sys.noiseRhs.assign(on ? static_cast<size_t>(p->st.sys.dim()) : 0, 0.0);
}

void Simulator::setTemperature(const std::string& id, double celsius) {
    sim::Stepper& st = p->st;
    const auto it = st.sys.deviceIndex.find(id);
    if (it == st.sys.deviceIndex.end()) throw CircuitError("There is no part named " + id);
    sim::Device& d = *st.sys.devices[static_cast<size_t>(it->second)];
    d.temp = celsius + sim::kCtoK;   // the models scale their saturation currents, thresholds, mobility and tc1/tc2 from it
    d.read();
    p->ctl.restart(st);
}

}  // namespace ohm