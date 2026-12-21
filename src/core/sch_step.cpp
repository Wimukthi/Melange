// src/core/sch_step.cpp - running an analysis of a schematic (sch_analysis.h runSchematic), once or over the values of a
// part or of the temperature: which values, the runs on threads of their own, and what they give together.
#include "sch_spread.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <thread>
#include "step.h"

namespace ohm {

namespace {

constexpr size_t kMostRuns = 200;

std::string low(std::string t) {
    for (char& c : t) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return t;
}

bool number(const ParamDef& p) { return p.rule != ParamDef::Rule::Choice && p.rule != ParamDef::Rule::Flag; }
bool isTemp(const std::string& part) { return low(part) == "temp"; }

const Component* findPart(const Circuit& c, const std::string& id) {
    for (const Component& p : c.components)
        if (low(p.id) == low(id)) return &p;
    return nullptr;
}

const Component& partOf(const Circuit& c, const std::string& id) {
    const Component* p = findPart(c, id);
    if (p == nullptr) throw CircuitError("There is no part named " + id + " to step");
    return *p;
}

/// The parameter a text names: "" the main one, else its name or its label.
const ParamDef& paramOf(const Component& c, const std::string& text) {
    const std::vector<const ParamDef*> all = stepParams(c);
    if (all.empty()) throw CircuitError(c.id + " has no value that can be stepped");
    if (text.empty()) return *all.front();
    for (const ParamDef* p : all)
        if (low(p->name) == low(text) || low(p->label) == low(text)) return *p;
    if (const TypeInfo* t = findType(c.type))   // one the panel does not show (a model parameter)
        for (const ParamDef& p : t->params)
            if (low(p.name) == low(text) && number(p)) return p;
    std::string names;
    for (const ParamDef* p : all) names += (names.empty() ? "" : ", ") + p->label;
    throw CircuitError(c.id + " has no value named " + text + ". It has: " + names);
}

/// An analysis of one point for each value, as one dataset over the values.
Dataset together(std::vector<Dataset> runs, const StepPlan& plan, const Analysis& a) {
    std::stable_sort(runs.begin(), runs.end(), [](const Dataset& x, const Dataset& y) { return x.stepValue < y.stepValue; });
    Dataset d;
    d.type = a.type;
    d.xName = plan.name;
    d.xUnit = plan.unit;
    for (Dataset& r : runs) {
        if (!r.stepError.empty()) continue;
        if (a.type != Analysis::Type::OP)
            for (const auto& [name, v] : r.totals) {   // figures without a curve: each becomes one
                const bool ohms = name.find("impedance") != std::string::npos;
                r.signals.push_back({ name, ohms ? "Ohm" : "", { v }, {} });
            }
        const size_t at = d.x.size();
        d.x.push_back(r.stepValue);
        for (const Signal& s : r.signals) {
            if (s.re.empty()) continue;
            auto it = std::find_if(d.signals.begin(), d.signals.end(), [&](const Signal& o) { return o.name == s.name; });
            if (it == d.signals.end()) it = d.signals.insert(d.signals.end(), Signal{ s.name, s.unit, {}, {} });
            it->re.resize(at, std::numeric_limits<double>::quiet_NaN());   // a figure that was not there for a smaller value
            it->re.push_back(s.re[0]);
        }
    }
    for (Signal& s : d.signals) s.re.resize(d.x.size(), std::numeric_limits<double>::quiet_NaN());
    if (d.x.size() == 1)   // one value: a table as ever
        for (const Dataset& r : runs)
            if (r.stepError.empty()) d.totals = r.totals;
    return d;
}

}  // namespace

std::vector<const ParamDef*> stepParams(const Component& c) {
    std::vector<const ParamDef*> out;
    const TypeInfo* t = findType(c.type);
    if (t == nullptr) return out;
    std::string first = t->mainParam;
    if (c.type == "V" || c.type == "I") {
        const Wave::Type w = static_cast<Wave::Type>(static_cast<int>(c.get("wave")));
        first = w == Wave::Type::Sine || w == Wave::Type::Square || w == Wave::Type::Triangle ? "amplitude" : w == Wave::Type::Pulse ? "v2" : "offset";
    } else if (first.empty()) {   // a transistor: its gain or threshold rather than its saturation current
        for (const ParamDef& p : t->params)
            if (p.name == "beta" || p.name == "vth") first = p.name;
    }
    for (const ParamDef& p : t->params) {
        if (!number(p) || p.advanced) continue;
        if (!p.onlyIf.empty() && std::find(p.onlyValues.begin(), p.onlyValues.end(), static_cast<int>(c.get(p.onlyIf))) == p.onlyValues.end()) continue;
        if (p.name == first) out.insert(out.begin(), &p);
        else out.push_back(&p);
    }
    return out;
}

std::vector<double> stepOverValues(const StepOver& s) {
    std::vector<double> out;
    if (s.values == StepOver::Values::List) {
        std::string word;
        for (const char c : s.list + " ") {
            if (c != ' ' && c != ',' && c != ';' && c != '\t') {
                word += c;
                continue;
            }
            if (word.empty()) continue;
            double v = 0;
            if (!parseValue(word, v) || !std::isfinite(v)) throw CircuitError("Not a value: " + word + ". Write the values with spaces between them, such as 1k 2.2k 4.7k");
            if (std::find(out.begin(), out.end(), v) == out.end()) out.push_back(v);
            word.clear();
        }
        if (out.empty()) throw CircuitError("Write the values to step through, such as 1k 2.2k 4.7k");
    } else {
        if (s.runs < 2) throw CircuitError("A range needs at least two runs");
        if (static_cast<size_t>(s.runs) > kMostRuns) throw CircuitError("At most 200 values can be stepped");
        if (!(s.from != s.to)) throw CircuitError("The range needs two different ends");
        const bool ratio = s.values == StepOver::Values::Ratio;
        if (ratio && !(s.from > 0 && s.to > 0)) throw CircuitError("Even ratios need both ends above 0");
        for (int k = 0; k < s.runs; ++k) {
            const double t = static_cast<double>(k) / (s.runs - 1);
            out.push_back(k == 0 ? s.from : k == s.runs - 1 ? s.to : ratio ? s.from * std::pow(s.to / s.from, t) : s.from + (s.to - s.from) * t);
        }
    }
    if (out.size() > kMostRuns) throw CircuitError("At most 200 values can be stepped");
    return out;
}

StepPlan stepPlan(const Circuit& c, const Analysis& a) {
    StepPlan p;
    if (isTemp(a.step.part)) {
        p.name = "Temperature";
        p.unit = "\xC2\xB0" "C";
        p.now = c.temp;
    } else {
        const Component& part = partOf(c, a.step.part);
        const ParamDef& d = paramOf(part, a.step.param);
        p.param = d.name;
        p.display = d.display;
        p.name = part.id + (&d == stepParams(part).front() ? "" : " " + d.label);
        p.unit = d.unit;
        p.now = part.get(d.name) * d.display;
    }
    p.values = stepOverValues(a.step);
    return p;
}

void setStepPart(Analysis& a, const Circuit& c, const std::string& part, const std::string& param) {
    StepOver s;
    a.step.part = part;
    if (spreads(a)) {
        s.part = "tolerance";
    } else if (isTemp(part)) {
        s.part = "temp";
        s.list = "0 25 50 75 100";
        s.from = 0, s.to = 100;
    } else if (!part.empty()) {
        const Component& p = partOf(c, part);
        const ParamDef& d = paramOf(p, param);
        s.part = p.id;
        if (&d != stepParams(p).front()) s.param = d.label;
        const double v = p.get(d.name) * d.display;
        const bool source = p.type == "V" || p.type == "I";
        if (v == 0) s.list = "1 2 3 4 5";
        for (const double f : v == 0 ? std::vector<double>{} : source ? std::vector<double>{ 0.5, 0.75, 1, 1.25, 1.5 } : std::vector<double>{ 0.25, 0.5, 1, 2, 4 })
            s.list += (s.list.empty() ? "" : " ") + formatValue(v * f, "");
        s.from = v == 0 ? 0 : v * (source ? 0.5 : 0.25);
        s.to = v == 0 ? 5 : v * (source ? 1.5 : 4);
    }
    a.step = s;
}

Dataset runSchematic(const Schematic& s, const Analysis& a, const RunControl& control) {
    const Netlist n = buildNetlist(s);
    Analysis b = a;
    b.step = {};
    auto node = [&](std::string& name) {
        const auto it = n.probes.find(name);
        if (it != n.probes.end()) name = it->second;
    };
    if (!b.outputCurrent) node(b.output);
    node(b.outputRef);
    if (b.type == Analysis::Type::DC && b.param.empty())
        if (const Component* p = findPart(n.circuit, b.part))   // the swept part's main value
            if (const std::vector<const ParamDef*> all = stepParams(*p); !all.empty()) b.param = all.front()->name;
    const auto named = [&](Dataset& d) {   // in part order: the first probe of a node names it
        bool renamed = false;
        for (const std::string& id : n.probeIds) {
            const auto it = n.probes.find(id);
            if (it == n.probes.end()) continue;
            for (Signal& sg : d.signals)
                if (sg.name == "V(" + it->second + ")") {
                    sg.name = "V(" + id + ")";
                    renamed = true;
                }
        }
        if (renamed) std::sort(d.signals.begin(), d.signals.end(), [](const Signal& x, const Signal& y) { return x.name < y.name; });
    };
    if (spreads(a)) return runSpread(s, n.circuit, a, b, named, control);
    if (a.step.part.empty()) {
        Dataset d = run(n.circuit, b, control);
        named(d);
        return d;
    }

    checkAnalysis(a);
    const StepPlan plan = stepPlan(n.circuit, a);
    std::vector<std::vector<double>> points;
    for (const double v : plan.values) points.push_back({ v });
    const auto at = [&](const std::vector<double>& v) {
        Circuit c = n.circuit;
        if (plan.param.empty()) {
            c.temp = v[0];
            return c;
        }
        for (Component& p : c.components)
            if (low(p.id) == low(a.step.part)) {
                p.set(plan.param, v[0] / plan.display);
                if (const std::string error = checkComponent(p); !error.empty()) throw CircuitError(error);
            }
        return c;
    };
    // Its own threads: this may itself be a job of the program's pool, which must not wait for itself.
    const int most = std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 1);
    JobPool pool(std::min(most, static_cast<int>(points.size())));
    std::vector<StepResult> results = runPoints(at, points, b, {}, &pool, control);
    std::vector<Dataset> runs;
    size_t main = results.size();
    double nearest = std::numeric_limits<double>::infinity();
    for (size_t k = 0; k < results.size(); ++k) {
        Dataset d = std::move(results[k].data);
        named(d);
        d.stepValue = plan.values[k];
        d.stepError = results[k].error;
        if (d.stepError.empty() && std::abs(d.stepValue - plan.now) < nearest) nearest = std::abs(d.stepValue - plan.now), main = k;
        runs.push_back(std::move(d));
    }
    if (main == results.size()) throw CircuitError("No value works. The first: " + runs.front().stepError);
    if (runs[main].x.size() == 1 && a.type != Analysis::Type::Tran && a.type != Analysis::Type::AC && a.type != Analysis::Type::Noise && a.type != Analysis::Type::DC)
        return together(std::move(runs), plan, b);
    Dataset d = runs[main];
    d.steps = std::move(runs);
    d.stepName = plan.name;
    d.stepUnit = plan.unit;
    return d;
}

}  // namespace ohm
