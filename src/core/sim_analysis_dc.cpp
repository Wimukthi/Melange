// src/core/sim_analysis_dc.cpp - the operating point and the DC sweep of run().
#include "sim_analysis.h"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace ohm {

Dataset sim::runOP(System& s, const std::vector<SavedSignal>& signals) {
    std::vector<double> x(static_cast<size_t>(s.dim()), 0.0);
    sim::operatingPoint(s, x);
    sim::Pass p;
    p.mode = sim::Pass::Mode::DC;
    p.t = 0;
    p.gmin = sim::kGmin;
    p.sourceScale = 1;

    Dataset d;
    d.type = Analysis::Type::OP;
    d.x = { 0.0 };
    d.signals.resize(signals.size());
    for (size_t k = 0; k < signals.size(); ++k) {
        d.signals[k].name = signals[k].name;
        d.signals[k].unit = signals[k].current ? "A" : "V";
        d.signals[k].re.assign(1, signalValue(s, signals[k], x, p));
    }
    return d;
}

Dataset sim::runDC(const Circuit& c, const Analysis& a, const std::vector<SavedSignal>& signals,
                   const RunControl& control) {
    const std::vector<double> values = sweepValues(a.sweep);

    // The unit of the swept parameter, from the table of part types.  run() has checked that the
    // part exists and has the parameter.
    std::string unit;
    for (const Component& comp : c.components)
        if (comp.id == a.part && findType(comp.type) != nullptr)
            for (const ParamDef& pd : findType(comp.type)->params)
                if (pd.name == a.param) unit = pd.unit;

    Dataset d;
    d.type = Analysis::Type::DC;
    d.xName = a.part + "." + a.param;
    d.xUnit = unit;
    d.x = values;
    d.signals.resize(signals.size());
    for (size_t k = 0; k < signals.size(); ++k) {
        d.signals[k].name = signals[k].name;
        d.signals[k].unit = signals[k].current ? "A" : "V";
        d.signals[k].re.reserve(values.size());
    }

    sim::Pass p;
    p.mode = sim::Pass::Mode::DC;
    p.t = 0;
    p.gmin = sim::kGmin;
    p.sourceScale = 1;

    std::vector<double> previous;  // the solution of the point before, the start of the next one
    for (size_t k = 0; k < values.size(); ++k) {
        if (control.cancel && control.cancel->load()) throw Cancelled();
        if (control.progress)
            control.progress->store(static_cast<double>(k) / static_cast<double>(values.size()));

        Circuit cc = c;  // the circuit with the swept parameter at this value
        for (Component& comp : cc.components) {
            if (comp.id != a.part) continue;
            comp.set(a.param, values[k]);
            const std::string error = checkComponent(comp);
            if (!error.empty()) throw CircuitError(error);
        }
        sim::System sys(cc);
        std::vector<double> x(static_cast<size_t>(sys.dim()), 0.0);
        bool ok = false;
        if (previous.size() == static_cast<size_t>(sys.dim()) && !sys.digital) {  // the same unknowns: start from the last solution
            x = previous;
            ok = sys.newton(p, x, 100, false);
        }
        if (!ok) sim::operatingPoint(sys, x);
        previous = x;
        for (size_t j = 0; j < signals.size(); ++j) d.signals[j].re.push_back(signalValue(sys, signals[j], x, p));
    }
    return d;
}

}  // namespace ohm