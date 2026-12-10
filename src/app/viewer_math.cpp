// src/app/viewer_math.cpp - the waveform viewer's computed traces and probes (viewer.h): differences of two signals,
// expressions of signals, and which signal of a run belongs to a node or a part of the schematic.
#include "viewer.h"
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
        const sim::Expression e(m.expr);   // throws a sentence with the place of the mistake
        std::vector<const Signal*> vars;
        for (const sim::Expression::Var& v : e.vars()) {
            const std::string want = (v.current ? "I(" : "V(") + v.name + ")";
            const Signal* s = findAnyCase(d, want);
            if (s == nullptr) throw CircuitError(want + " is not a signal of this run");
            vars.push_back(s);
        }
        std::vector<double> values(vars.size()), grad(vars.size());
        out.re.resize(n);
        for (size_t k = 0; k < n; ++k) {
            for (size_t i = 0; i < vars.size(); ++i) values[i] = traceValue(*vars[i], k, m.part);
            out.re[k] = e.eval(values.data(), d.x[k], grad.data());
        }
    }
    d.signals.push_back(std::move(out));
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
