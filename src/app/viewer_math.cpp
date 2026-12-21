// src/app/viewer_math.cpp - the waveform viewer's computed traces and probes (viewer.h): differences of two signals,
// expressions of signals, and which signal of a run belongs to a node or a part of the schematic.
#include "viewer.h"
#include "formula.h"
#include "../core/fourier.h"
#include "../core/sim_expr.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace ohm {

namespace {

bool sameText(const std::string& a, const std::string& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
           });
}

const Signal* findAnyCase(const Dataset& d, const std::string& name) {
    if (const Signal* s = d.find(name)) return s;
    for (const Signal& s : d.signals)
        if (sameText(s.name, name)) return &s;
    return nullptr;
}

}  // namespace

/// Each signal's spectrum over the whole run, Hann window, in dB of its unit, from the first bin above DC.
Dataset transientSpectrum(const Dataset& t) {
    Dataset d;
    d.type = Analysis::Type::AC;
    d.xName = "frequency";
    d.xUnit = "Hz";
    if (t.x.size() < 8) throw CircuitError("The transient run is too short for a spectrum");
    for (const Signal& s : t.signals) {
        const Spectrum sp = spectrum(t.x, s.re, t.x.front(), t.x.back());
        if (d.x.empty()) d.x.assign(sp.freq.begin() + 1, sp.freq.end());
        Signal o;
        o.name = s.name;
        o.unit = "dB" + s.unit;
        for (size_t k = 1; k < sp.mag.size(); ++k) o.re.push_back(20 * std::log10(std::max(sp.mag[k], 1e-15)));
        d.signals.push_back(std::move(o));
    }
    for (const Dataset& one : t.steps) {   // a stepped run: each one's
        Dataset s;
        if (one.stepError.empty()) s = transientSpectrum(one);
        s.stepValue = one.stepValue;
        s.stepError = one.stepError;
        d.steps.push_back(std::move(s));
    }
    d.stepName = t.stepName;
    d.spread = t.spread;
    d.stepUnit = t.stepUnit;
    double top = -1e300;   // 140 dB below the strongest line: the rounding noise under it says nothing
    for (const Signal& s : d.signals)
        for (const double v : s.re) top = std::max(top, v);
    for (Signal& s : d.signals)
        for (double& v : s.re) v = std::max(v, top - 140);
    return d;
}

void addMath(Dataset& d, const MathTrace& m) {
    if (m.name.empty()) throw CircuitError("A computed trace needs a name");
    if (d.find(m.name) != nullptr) return;   // there already
    Signal out;
    out.name = m.name;
    const size_t n = d.x.size();
    if (!m.a.empty()) {
        const Signal* a = d.find(m.a);
        const Signal* b = d.find(m.b);
        if (a == nullptr || b == nullptr) throw CircuitError("The run has no " + (a == nullptr ? m.a : m.b));
        out.unit = a->unit;
        out.re.resize(n);
        if (!a->im.empty() || !b->im.empty()) out.im.resize(n);
        for (size_t k = 0; k < n; ++k) {
            out.re[k] = (k < a->re.size() ? a->re[k] : 0) - (k < b->re.size() ? b->re[k] : 0);
            if (!out.im.empty()) out.im[k] = (k < a->im.size() ? a->im[k] : 0) - (k < b->im.size() ? b->im[k] : 0);
        }
    } else {
        std::vector<std::string> names;
        for (const Signal& s : d.signals) names.push_back(s.name);
        const sim::Expression e(formulaText(m.expr, plainNames(names)));   // throws a sentence with the place of the mistake
        std::vector<const Signal*> vars;
        for (const sim::Expression::Var& v : e.vars()) {
            const std::string want = (v.current ? "I(" : "V(") + v.name + ")";
            const Signal* s = findAnyCase(d, want);
            if (s == nullptr) throw CircuitError(want + " is not a signal of this run");
            vars.push_back(s);
        }
        std::vector<double> values(vars.size()), grad(vars.size());
        std::vector<std::vector<double>> samples;
        out.re.resize(n);
        for (size_t k = 0; k < n; ++k) {
            for (size_t i = 0; i < vars.size(); ++i) values[i] = traceValue(*vars[i], k, m.part);
            out.re[k] = e.eval(values.data(), d.x[k], grad.data());
            if (k % (n / 16 + 1) == 0) samples.push_back(values);
        }
        std::vector<std::string> units;
        for (const Signal* s : vars) units.push_back(s->unit);
        if (std::all_of(vars.begin(), vars.end(), [](const Signal* s) { return s->im.empty(); })) out.unit = formulaUnit(e, units, samples);
    }
    d.signals.push_back(std::move(out));
    for (Dataset& one : d.steps)
        if (one.stepError.empty()) addMath(one, m);
}

std::string voltageSignal(const Dataset& d, const Netlist& net, const std::string& node) {
    for (const auto& [id, at] : net.probes)
        if (at == node && d.find("V(" + id + ")") != nullptr) return "V(" + id + ")";
    if (const Signal* s = findAnyCase(d, "V(" + node + ")")) return s->name;
    return {};
}

std::string currentSignal(const Dataset& d, const std::string& part) {
    if (const Signal* s = findAnyCase(d, "I(" + part + ")")) return s->name;
    const std::string head = "I(" + part;
    for (const Signal& s : d.signals)   // a part with several currents: its first
        if (s.name.size() > head.size() && sameText(s.name.substr(0, head.size()), head) && (s.name[head.size()] == '.' || s.name[head.size()] == ','))
            return s.name;
    return {};
}

}  // namespace ohm
