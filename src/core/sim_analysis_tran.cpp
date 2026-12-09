// src/core/sim_analysis_tran.cpp - the transient of run(): from the operating point, or from the
// ic values with uic, to tstop with the method of the Simulator (sim_stepper.h); one point per step.
#include "sim_analysis.h"
#include "sim_stepper.h"

#include <cstddef>
#include <vector>

namespace ohm {

namespace {

/// The pass of the present time point for System::current: as Simulator::current builds it.
sim::Pass currentPass(double time, double h) {
    sim::Pass p;
    p.mode = sim::Pass::Mode::Transient;
    p.t = time;
    p.h = h;
    p.trapezoidal = true;
    p.gmin = sim::kGmin;
    p.sourceScale = 1;
    return p;
}

}  // namespace

Dataset sim::runTran(const Circuit& c, const Analysis& a, const std::vector<SavedSignal>& signals,
                     const RunControl& control) {
    const long long steps = std::llround(a.tstop / a.tstep);  // run() has checked tstep and tstop
    sim::Stepper st(c);
    if (!a.uic) st.startFromOperatingPoint();
    const sim::System& sys = st.sys;

    Dataset d;
    d.type = Analysis::Type::Tran;
    d.xName = "time";
    d.xUnit = "s";
    d.x.resize(static_cast<size_t>(steps) + 1);
    d.x[0] = 0;
    for (long long k = 1; k <= steps; ++k)
        d.x[static_cast<size_t>(k)] = static_cast<double>(k) * a.tstep;
    d.signals.resize(signals.size());
    for (size_t k = 0; k < signals.size(); ++k) {
        d.signals[k].name = signals[k].name;
        d.signals[k].unit = signals[k].current ? "A" : "V";
        d.signals[k].re.resize(static_cast<size_t>(steps) + 1);
    }

    // One point of every signal at the present time.
    const auto record = [&](size_t k) {
        const sim::Pass p = currentPass(d.x[k], a.tstep);
        for (size_t j = 0; j < signals.size(); ++j) d.signals[j].re[k] = signalValue(sys, signals[j], st.x, p);
    };

    record(0);
    for (long long k = 1; k <= steps; ++k) {
        if (control.cancel && control.cancel->load()) throw Cancelled();
        if (control.progress && (k & 15) == 0)
            control.progress->store(static_cast<double>(k) / static_cast<double>(steps));

        st.save();
        const bool be = st.beNext;
        st.beNext = false;
        bool ok = st.runStep(a.tstep, be);
        if (!ok) {
            st.restore();
            ok = st.runSubsteps(a.tstep, 8, true);
        }
        if (!ok) {
            st.restore();
            ok = st.runSubsteps(a.tstep, 64, true);
        }
        if (!ok) {
            st.restore();  // a step that fails for good leaves no half-finished state behind
            throw CircuitError("The simulation step did not converge; try a smaller time step");
        }
        st.time = static_cast<double>(k) * a.tstep;  // no sum of small numbers
        record(static_cast<size_t>(k));
    }
    return d;
}

}  // namespace ohm