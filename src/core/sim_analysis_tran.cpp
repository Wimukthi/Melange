// src/core/sim_analysis_tran.cpp - the transient of run(): from the operating point, or from the ic values with uic,
// to tstop with the devices and the integration of the Simulator (sim_stepper.h), the step chosen by the truncation
// error.  One output point per tstep; the internal steps land exactly on every output point, so nothing is
// interpolated.
// The step control is sim_control.h, shared with the live Simulator.
#include "sim_analysis.h"
#include "sim_control.h"
#include "sim_wave.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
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
    const long long steps = std::llround(a.tstop / a.tstep);  // run() has checked tstep, tstop and tmax
    const double hmax = a.tmax > 0 ? std::min(a.tmax, a.tstep) : a.tstep;
    sim::Stepper st(c);
    if (!a.uic) st.startFromOperatingPoint();
    st.gear = a.gear;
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
    const auto record = [&](size_t k, double h) {
        const sim::Pass p = currentPass(d.x[k], h);
        for (size_t j = 0; j < signals.size(); ++j) d.signals[j].re[k] = signalValue(sys, signals[j], st.x, p);
    };

    st.beNext = true;
    sim::StepControl ctl(st, hmax);
    record(0, ctl.lastStep());
    for (long long k = 1; k <= steps; ++k) {
        if (control.cancel && control.cancel->load()) throw Cancelled();
        if (control.progress && (k & 15) == 0)
            control.progress->store(static_cast<double>(k) / static_cast<double>(steps));

        const double target = static_cast<double>(k) * a.tstep;
        ctl.advance(st, target);
        record(static_cast<size_t>(k), ctl.lastStep());
    }
    return d;
}

}  // namespace ohm
