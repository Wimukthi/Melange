// src/core/sim_analysis.cpp - the analyses of analysis.h: the sweep values, the result lookups,
// and run(), which checks the request against the circuit and dispatches to the files
// sim_analysis_dc.cpp, sim_analysis_ac.cpp and sim_analysis_tran.cpp.
#include "analysis.h"
#include "sim_analysis.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

namespace ohm {

std::vector<double> sweepValues(const Sweep& s) {
    if (s.points > 1000000) throw CircuitError("The sweep has more than 1,000,000 points");
    if (s.scale == Sweep::Scale::Linear) {
        if (!std::isfinite(s.start) || !std::isfinite(s.stop))
            throw CircuitError("A linear sweep must start and stop at finite numbers");
        if (s.start == s.stop) {
            if (s.points < 1) throw CircuitError("A sweep needs at least one point");
            return { s.start };
        }
        if (s.points < 2) throw CircuitError("A linear sweep between two values needs at least two points");
        std::vector<double> v(static_cast<size_t>(s.points));
        for (int k = 0; k < s.points; ++k)
            v[static_cast<size_t>(k)] = s.start + (s.stop - s.start) * (static_cast<double>(k) / (s.points - 1));
        for (const double x : v)
            if (!std::isfinite(x)) throw CircuitError("The sweep has a value that is not a finite number");
        return v;
    }
    // Decade or octave: `points` values per decade or octave, from start upwards, while the value
    // is at most stop * (1 + 1e-9).  Every value is computed from its index with pow.
    if (!(s.start > 0) || !std::isfinite(s.start) || !(s.stop > 0) || !std::isfinite(s.stop) || s.stop < s.start)
        throw CircuitError("A decade or octave sweep must start above 0 and stop at or above its start");
    if (s.points < 1) throw CircuitError("A sweep needs at least one point");
    const double ratio = s.scale == Sweep::Scale::Decade ? 10.0 : 2.0;
    const double limit = s.stop * (1.0 + 1e-9);
    std::vector<double> v;
    for (int k = 0;; ++k) {
        const double x = s.start * std::pow(ratio, static_cast<double>(k) / s.points);
        if (x > limit) break;
        v.push_back(x);
        if (v.size() > 1000000) throw CircuitError("The sweep has more than 1,000,000 points");
    }
    return v;
}

const Signal* Dataset::find(const std::string& name) const {
    for (const Signal& s : signals)
        if (s.name == name) return &s;
    return nullptr;
}

double magnitudeDb(const Signal& s, size_t k) {
    const double m = std::hypot(s.re[k], s.im.empty() ? 0.0 : s.im[k]);
    return m > 0 ? 20.0 * std::log10(m) : -std::numeric_limits<double>::infinity();
}

double phaseDeg(const Signal& s, size_t k) {
    double p = std::atan2(s.im.empty() ? 0.0 : s.im[k], s.re[k]) * 180.0 / std::numbers::pi;
    if (p <= -180.0) p = 180.0;  // the phase is in (-180, 180]
    return p;
}

namespace sim {

std::vector<std::string> nodeNames(const System& s) {
    std::vector<std::string> out(static_cast<size_t>(s.outerNodeCount()));
    for (const auto& [name, idx] : s.nodeIndex)
        if (idx >= 0) out[static_cast<size_t>(idx)] = name;
    return out;
}

std::vector<SavedSignal> resolveSignals(const System& s, const std::vector<std::string>& save) {
    const auto byName = [](const SavedSignal& a, const SavedSignal& b) { return a.name < b.name; };
    std::vector<SavedSignal> out;
    if (save.empty()) {
        const std::vector<std::string> names = nodeNames(s);
        for (size_t k = 0; k < names.size(); ++k)
            out.push_back({ false, static_cast<int>(k), "V(" + names[k] + ")" });
        for (const auto& [id, idx] : s.deviceIndex) out.push_back({ true, idx, "I(" + id + ")" });
        std::sort(out.begin(), out.end(), byName);
        return out;
    }
    for (const std::string& name : save) {
        SavedSignal sig;
        sig.name = name;
        if (name.size() < 4 || name[1] != '(' || name.back() != ')')
            throw CircuitError("A saved name is V(node) or I(part); " + name + " is neither");
        const std::string inner = name.substr(2, name.size() - 3);
        if (name[0] == 'V') {
            const auto it = s.nodeIndex.find(inner);
            if (it == s.nodeIndex.end()) throw CircuitError("There is no node named " + inner);
            sig.index = it->second;
        } else if (name[0] == 'I') {
            const auto it = s.deviceIndex.find(inner);
            if (it == s.deviceIndex.end()) throw CircuitError("There is no part named " + inner);
            sig.current = true;
            sig.index = it->second;
        } else {
            throw CircuitError("A saved name is V(node) or I(part); " + name + " is neither");
        }
        out.push_back(sig);
    }
    std::sort(out.begin(), out.end(), byName);
    return out;
}

}  // namespace sim

Dataset run(const Circuit& c, const Analysis& a, const RunControl& control) {
    sim::System s(c);  // checks every component; nothing is solved yet

    // The request is checked against the circuit before anything is solved.
    switch (a.type) {
        case Analysis::Type::OP:
            break;
        case Analysis::Type::DC: {
            const auto it = s.deviceIndex.find(a.part);
            if (it == s.deviceIndex.end()) throw CircuitError("There is no part named " + a.part);
            const Component& pc = s.devices[static_cast<size_t>(it->second)]->comp;
            (void) pc.get(a.param);  // throws when the type does not have the parameter
            const std::vector<double> values = sweepValues(a.sweep);
            Component trial = pc;
            trial.set(a.param, values.front());
            const std::string error = checkComponent(trial);
            if (!error.empty()) throw CircuitError(error);
            break;
        }
        case Analysis::Type::Noise:
        case Analysis::Type::TF:
        case Analysis::Type::Sens:
            if (a.outputCurrent && a.type != Analysis::Type::Noise) {
                const auto oc = s.deviceIndex.find(a.output);
                if (oc == s.deviceIndex.end()) throw CircuitError("There is no part named " + a.output + " for the output current");
                if (a.type == Analysis::Type::Sens && s.devices[static_cast<size_t>(oc->second)]->comp.type != "V")
                    throw CircuitError(".sens: the output current must be a voltage source's, not " + a.output + "'s");
            } else if (s.nodeIndex.count(a.output) == 0 || (!a.outputRef.empty() && s.nodeIndex.count(a.outputRef) == 0)) {
                throw CircuitError("There is no node named " + (s.nodeIndex.count(a.output) == 0 ? a.output : a.outputRef) + " for the output");
            }
            if (a.type == Analysis::Type::Sens && !a.sensAc) break;
            if (a.type == Analysis::Type::TF) {
                const auto it = s.deviceIndex.find(a.source);
                if (it == s.deviceIndex.end()) throw CircuitError("There is no part named " + a.source);
                const std::string& t = s.devices[static_cast<size_t>(it->second)]->comp.type;
                if (t != "V" && t != "I") throw CircuitError(a.source + " is not a voltage or current source");
                break;
            }
            [[fallthrough]];
        case Analysis::Type::AC: {
            const auto it = s.deviceIndex.find(a.source);
            if (it == s.deviceIndex.end()) throw CircuitError("There is no part named " + a.source);
            const Component& sc = s.devices[static_cast<size_t>(it->second)]->comp;
            if (sc.type != "V" && sc.type != "I") throw CircuitError(a.source + " is not a voltage or current source");
            if (a.type == Analysis::Type::AC && !a.output.empty() &&
                (s.nodeIndex.count(a.output) == 0 || (!a.outputRef.empty() && s.nodeIndex.count(a.outputRef) == 0)))
                throw CircuitError("There is no node named " + (s.nodeIndex.count(a.output) == 0 ? a.output : a.outputRef) + " for the impedance port");
            (void) sweepValues(a.sweep);
            break;
        }
        case Analysis::Type::Tran: {
            if (!(a.tstep > 0) || !std::isfinite(a.tstep))
                throw CircuitError("The time step must be a positive number");
            if (!std::isfinite(a.tstop) || a.tstop < a.tstep)
                throw CircuitError("The end time must be at least the time step");
            if (std::llround(a.tstop / a.tstep) > 10000000)
                throw CircuitError("The transient has more than 10,000,000 steps");
            if (!(a.tmax >= 0) || !std::isfinite(a.tmax))
                throw CircuitError("The largest time step must be 0 or a positive number");
            break;
        }
    }

    const std::vector<sim::SavedSignal> signals = a.type == Analysis::Type::Noise || a.type == Analysis::Type::TF || a.type == Analysis::Type::Sens ? std::vector<sim::SavedSignal>{} : sim::resolveSignals(s, a.save);
    if (control.cancel && control.cancel->load()) throw Cancelled();

    Dataset d;
    switch (a.type) {
        case Analysis::Type::OP: d = sim::runOP(s, signals); break;
        case Analysis::Type::DC: d = sim::runDC(c, a, signals, control); break;
        case Analysis::Type::AC: d = sim::runAC(s, a, signals, control); break;
        case Analysis::Type::Tran: d = sim::runTran(c, a, signals, control); break;
        case Analysis::Type::Noise: d = sim::runNoise(s, a, control); break;
        case Analysis::Type::TF: d = sim::runTF(s, a); break;
        case Analysis::Type::Sens: d = sim::runSens(c, s, a, control); break;
    }
    if (control.progress) control.progress->store(1.0);
    return d;
}

}  // namespace ohm