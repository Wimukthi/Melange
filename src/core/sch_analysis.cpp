// src/core/sch_analysis.cpp - the analyses a schematic keeps: settings by name, file lines, defaults, running one.
#include "sch_analysis.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cctype>

namespace ohm {

namespace {

using Kind = AnalysisParam::Kind;

const std::vector<std::string> kScales = { "Linear", "Decade", "Octave" };
const std::vector<std::string> kPicks = { "Random", "Bell curve", "Worst case" };
const std::vector<std::string> kStepValues = { "A list", "Even steps", "Even ratios" };

std::vector<AnalysisParam> sweepParams(const char* unit, const char* pointsLabel) {
    return { { "scale", "Sweep", "", Kind::Choice, kScales },
             { "start", "Start", unit, Kind::Number, {} },
             { "stop", "Stop", unit, Kind::Number, {} },
             { "points", pointsLabel, "", Kind::Count, {} } };
}

std::vector<AnalysisParam> outputParams(bool current) {
    std::vector<AnalysisParam> v = { { "output", current ? "Output source" : "Output", "", Kind::Text, {} } };
    if (!current) v.push_back({ "outputRef", "Output reference", "", Kind::Text, {} });
    return v;
}

std::string shortest(double v) {
    char buf[64];
    const auto r = std::to_chars(buf, buf + sizeof(buf), v);
    return std::string(buf, r.ptr);
}

std::string escapeName(const std::string& t) {
    std::string o;
    for (char c : t) {
        switch (c) {
            case '\\': o += "\\\\"; break;
            case ' ': o += "\\s"; break;
            case '\n': o += "\\n"; break;
            case '\r': o += "\\r"; break;
            case '\t': o += "\\t"; break;
            default: o += c;
        }
    }
    return o;
}

std::string unescapeName(const std::string& t) {
    std::string o;
    for (size_t i = 0; i < t.size(); ++i) {
        if (t[i] != '\\') {
            o += t[i];
            continue;
        }
        if (++i >= t.size()) throw CircuitError("a backslash at the end of a name");
        switch (t[i]) {
            case '\\': o += '\\'; break;
            case 's': o += ' '; break;
            case 'n': o += '\n'; break;
            case 'r': o += '\r'; break;
            case 't': o += '\t'; break;
            default: throw CircuitError(std::string("an unknown escape \\") + t[i]);
        }
    }
    return o;
}

bool sameText(const std::string& a, const std::string& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y)); });
}

/// The member a key names: a double, an int, a string or a bool (a choice of two); one of them is set.
struct Slot {
    double* d = nullptr;
    int* i = nullptr;
    std::string* s = nullptr;
    bool* b = nullptr;
    Sweep::Scale* scale = nullptr;
    StepOver::Values* values = nullptr;
    StepOver::Pick* pick = nullptr;
};

Slot slot(Analysis& a, const std::string& key) {
    Slot s;
    if (key == "tstop") s.d = &a.tstop;
    else if (key == "tstep") s.d = &a.tstep;
    else if (key == "tmax") s.d = &a.tmax;
    else if (key == "start") s.d = &a.sweep.start;
    else if (key == "stop") s.d = &a.sweep.stop;
    else if (key == "points") s.i = &a.sweep.points;
    else if (key == "scale") s.scale = &a.sweep.scale;
    else if (key == "source") s.s = &a.source;
    else if (key == "part") s.s = &a.part;
    else if (key == "param") s.s = &a.param;
    else if (key == "output") s.s = &a.output;
    else if (key == "outputRef") s.s = &a.outputRef;
    else if (key == "uic") s.b = &a.uic;
    else if (key == "gear") s.b = &a.gear;
    else if (key == "outputCurrent") s.b = &a.outputCurrent;
    else if (key == "sensAc") s.b = &a.sensAc;
    else if (key == "step") s.s = &a.step.part;
    else if (key == "stepParam") s.s = &a.step.param;
    else if (key == "stepValues") s.values = &a.step.values;
    else if (key == "stepList") s.s = &a.step.list;
    else if (key == "stepFrom") s.d = &a.step.from;
    else if (key == "stepTo") s.d = &a.step.to;
    else if (key == "stepRuns") s.i = &a.step.runs;
    else if (key == "tolPick") s.pick = &a.step.pick;
    else if (key == "tolBuilds") s.i = &a.step.builds;
    else if (key == "tolSeed") s.i = &a.step.seed;
    else if (key == "tolR") s.d = &a.step.tolR;
    else if (key == "tolC") s.d = &a.step.tolC;
    else if (key == "tolL") s.d = &a.step.tolL;
    else if (key == "tolOwn") s.s = &a.step.own;
    else throw CircuitError("an analysis has no setting named " + key);
    return s;
}

const Part* firstSource(const Schematic& s, bool notDc) {
    for (const Part& p : s.parts)
        if (p.type == Part::Type::Component && (p.comp.type == "V" || p.comp.type == "I") && (!notDc || p.comp.get("wave") != 0)) return &p;
    return nullptr;
}

}  // namespace

bool spreads(const Analysis& a) { return sameText(a.step.part, "tolerance") || sameText(a.step.part, "tolerances"); }

const char* analysisKeyword(Analysis::Type t) {
    switch (t) {
        case Analysis::Type::OP: return "op";
        case Analysis::Type::DC: return "dc";
        case Analysis::Type::AC: return "ac";
        case Analysis::Type::Tran: return "tran";
        case Analysis::Type::Noise: return "noise";
        case Analysis::Type::TF: return "tf";
        case Analysis::Type::Sens: return "sens";
    }
    return "op";
}

const char* analysisName(Analysis::Type t) {
    switch (t) {
        case Analysis::Type::OP: return "Operating point";
        case Analysis::Type::DC: return "DC sweep";
        case Analysis::Type::AC: return "AC sweep";
        case Analysis::Type::Tran: return "Transient";
        case Analysis::Type::Noise: return "Noise";
        case Analysis::Type::TF: return "Transfer function";
        case Analysis::Type::Sens: return "Sensitivity";
    }
    return "Analysis";
}

namespace {

std::string summaryOnce(const Analysis& a) {
    const std::string range = formatValue(a.sweep.start, "") + " to " + formatValue(a.sweep.stop, "");
    const std::string hz = spaced(formatValue(a.sweep.start, "Hz")) + " to " + spaced(formatValue(a.sweep.stop, "Hz"));
    const std::string out = a.output.empty() ? std::string() : " at " + a.output + (a.outputRef.empty() ? "" : ", " + a.outputRef);
    switch (a.type) {
        case Analysis::Type::OP: return "Operating point";
        case Analysis::Type::Tran: return "Transient to " + spaced(formatValue(a.tstop, "s"));
        case Analysis::Type::AC: return "AC sweep " + hz + (a.source.empty() ? "" : " from " + a.source);
        case Analysis::Type::DC: return "DC sweep of " + a.part + "." + a.param + " " + range;
        case Analysis::Type::Noise: return "Noise " + hz + out;
        case Analysis::Type::TF: return "Transfer function " + a.source + " to " + (a.outputCurrent ? "I(" + a.output + ")" : a.output);
        case Analysis::Type::Sens: return std::string("Sensitivity") + (a.sensAc ? " (AC)" : "") + " of " + (a.outputCurrent ? "I(" + a.output + ")" : a.output);
    }
    return analysisName(a.type);
}

}  // namespace

std::string analysisSummary(const Analysis& a) {
    if (a.step.part.empty()) return summaryOnce(a);
    if (spreads(a)) return summaryOnce(a) + (a.step.pick == StepOver::Pick::Worst ? ", worst case" : ", " + std::to_string(a.step.builds) + " builds");
    return summaryOnce(a) + ", stepping " + (sameText(a.step.part, "temp") ? std::string("the temperature") : a.step.part + (a.step.param.empty() ? "" : " " + a.step.param));
}

std::vector<AnalysisParam> analysisParams(const Analysis& a) {
    std::vector<AnalysisParam> v;
    auto add = [&](std::vector<AnalysisParam> more) { v.insert(v.end(), more.begin(), more.end()); };
    const char* perScale = a.sweep.scale == Sweep::Scale::Linear ? "Points" : a.sweep.scale == Sweep::Scale::Decade ? "Points a decade" : "Points an octave";
    const AnalysisParam source = { "source", "Source", "", Kind::Text, {} };
    switch (a.type) {
        case Analysis::Type::OP: break;
        case Analysis::Type::Tran:
            v = { { "tstop", "Stop time", "s", Kind::Number, {} },
                  { "tstep", "Output step", "s", Kind::Number, {} },
                  { "tmax", "Largest step", "s", Kind::Number, {} },
                  { "uic", "Start from", "", Kind::Choice, { "Operating point", "Initial values" } },
                  { "gear", "Method", "", Kind::Choice, { "Trapezoidal", "Gear" } } };
            break;
        case Analysis::Type::AC:
            v = { source };
            add(sweepParams("Hz", perScale));
            add(outputParams(false));
            v.back().label = "Impedance reference";
            v[v.size() - 2].label = "Impedance port";
            break;
        case Analysis::Type::DC:
            v = { { "part", "Part", "", Kind::Text, {} }, { "param", "Parameter", "", Kind::Text, {} } };
            add(sweepParams("", perScale));
            break;
        case Analysis::Type::Noise:
            v = { source };
            add(outputParams(false));
            add(sweepParams("Hz", perScale));
            break;
        case Analysis::Type::TF:
            v = { source, { "outputCurrent", "Output is", "", Kind::Choice, { "Voltage", "Current" } } };
            add(outputParams(a.outputCurrent));
            break;
        case Analysis::Type::Sens:
            v = { { "outputCurrent", "Output is", "", Kind::Choice, { "Voltage", "Current" } } };
            add(outputParams(a.outputCurrent));
            v.push_back({ "sensAc", "At", "", Kind::Choice, { "DC", "AC sweep" } });
            if (a.sensAc) {
                v.push_back(source);
                add(sweepParams("Hz", perScale));
            }
            break;
    }
    v.push_back({ "step", spreads(a) ? "Vary" : "Which part", "", Kind::Text, {} });
    if (a.step.part.empty()) return v;
    if (spreads(a)) {
        v.push_back({ "tolPick", "Builds", "", Kind::Choice, kPicks });
        if (a.step.pick != StepOver::Pick::Worst) v.push_back({ "tolBuilds", "How many", "", Kind::Count, {} });
        v.push_back({ "tolR", "Resistors", "%", Kind::Number, {} });
        v.push_back({ "tolC", "Capacitors", "%", Kind::Number, {} });
        v.push_back({ "tolL", "Inductors", "%", Kind::Number, {} });
        v.push_back({ "tolOwn", "Other parts", "", Kind::Text, {} });
        return v;
    }
    if (!sameText(a.step.part, "temp")) v.push_back({ "stepParam", "Its value", "", Kind::Text, {} });
    v.push_back({ "stepValues", "Step through", "", Kind::Choice, kStepValues });
    if (a.step.values == StepOver::Values::List) {
        v.push_back({ "stepList", "Values", "", Kind::Text, {} });
    } else {
        v.push_back({ "stepFrom", "From", "", Kind::Number, {} });
        v.push_back({ "stepTo", "To", "", Kind::Number, {} });
        v.push_back({ "stepRuns", "Runs", "", Kind::Count, {} });
    }
    return v;
}

std::string analysisText(const Analysis& a, const std::string& key) {
    const Slot s = slot(const_cast<Analysis&>(a), key);
    if (s.d) return shortest(*s.d);
    if (s.i) return std::to_string(*s.i);
    if (s.s) return *s.s;
    if (s.b) return *s.b ? "1" : "0";
    if (s.values) return std::to_string(static_cast<int>(*s.values));
    if (s.pick) return std::to_string(static_cast<int>(*s.pick));
    return std::to_string(static_cast<int>(*s.scale));
}

void setAnalysisText(Analysis& a, const std::string& key, const std::string& text) {
    const Slot s = slot(a, key);
    if (s.s) {
        *s.s = text;
        return;
    }
    // a choice by name
    std::vector<std::string> names;
    for (const AnalysisParam& p : analysisParams(a))
        if (p.key == key) names = p.choices;
    if (s.scale) names = kScales;
    if (s.values) names = kStepValues;
    if (s.pick) names = kPicks;
    for (size_t k = 0; k < names.size(); ++k)
        if (sameText(text, names[k])) {
            if (s.b) *s.b = k != 0;
            else if (s.values) *s.values = static_cast<StepOver::Values>(k);
            else if (s.pick) *s.pick = static_cast<StepOver::Pick>(k);
            else *s.scale = static_cast<Sweep::Scale>(k);
            return;
        }
    double v = 0;
    std::string figure = text;
    if (key.rfind("tol", 0) == 0) figure = figure.substr(0, figure.find_last_not_of(" %") + 1);   // "5 %" is 5
    if (!parseValue(figure, v) || !std::isfinite(v)) throw CircuitError("Not a value: " + text);
    if (s.d) {
        *s.d = v;
    } else if (s.i) {
        if (v != std::floor(v) || v < 1 || v > 1e6) throw CircuitError(std::string(key == "points" ? "The points" : "This") + " must be a whole number from 1 to 1,000,000");
        *s.i = static_cast<int>(v);
    } else if (s.b) {
        if (v != 0 && v != 1) throw CircuitError("Not one of the choices: " + text);
        *s.b = v != 0;
    } else {
        if (v != 0 && v != 1 && v != 2) throw CircuitError("Not one of the choices: " + text);
        if (s.values) *s.values = static_cast<StepOver::Values>(static_cast<int>(v));
        else if (s.pick) *s.pick = static_cast<StepOver::Pick>(static_cast<int>(v));
        else *s.scale = static_cast<Sweep::Scale>(static_cast<int>(v));
    }
}

void checkAnalysis(const Analysis& a) {
    if (a.type == Analysis::Type::Tran) {
        if (!(a.tstep > 0)) throw CircuitError("The output step must be a positive number");
        if (!(a.tstop >= a.tstep)) throw CircuitError("The stop time must be at least the output step");
        if (a.tstop / a.tstep > 1e7) throw CircuitError("The transient has more than 10,000,000 steps");
        if (!(a.tmax >= 0)) throw CircuitError("The largest step must be 0 or a positive number");
    }
    const bool swept = a.type == Analysis::Type::AC || a.type == Analysis::Type::DC || a.type == Analysis::Type::Noise ||
                       (a.type == Analysis::Type::Sens && a.sensAc);
    if (swept) (void) sweepValues(a.sweep);
    if (a.step.part.empty()) return;
    size_t runs = 1;   // the worst case's depends on the circuit
    if (spreads(a)) {
        for (const double t : { a.step.tolR, a.step.tolC, a.step.tolL })
            if (!(t >= 0 && t < 100)) throw CircuitError("A tolerance is at least 0 % and less than 100 %");
        (void) ownTolerances(a.step.own);
        if (a.step.pick != StepOver::Pick::Worst && (a.step.builds < 2 || a.step.builds > 1000)) throw CircuitError("Monte Carlo takes 2 to 1000 builds");
        if (a.step.pick != StepOver::Pick::Worst) runs = static_cast<size_t>(a.step.builds);
    } else {
        runs = stepOverValues(a.step).size();
    }
    if (a.type == Analysis::Type::Tran && a.tstop / a.tstep * static_cast<double>(runs) > 1e7)
        throw CircuitError("The runs together have more than 10,000,000 steps: use fewer values or a longer output step");
}

std::string formatAnalysis(const Analysis& a) {
    std::string line = analysisKeyword(a.type);
    for (const AnalysisParam& p : analysisParams(a))
        if (p.key != "step" || !a.step.part.empty()) line += " " + p.key + "=" + escapeName(analysisText(a, p.key));
    if (spreads(a) && a.step.pick != StepOver::Pick::Worst && a.step.seed != 1) line += " tolSeed=" + std::to_string(a.step.seed);
    return line;
}

Analysis parseAnalysis(const std::string& text) {
    std::vector<std::string> t;
    size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && text[i] == ' ') ++i;
        const size_t j = text.find(' ', i);
        if (i < text.size()) t.push_back(text.substr(i, j == std::string::npos ? std::string::npos : j - i));
        i = j == std::string::npos ? text.size() : j;
    }
    if (t.empty()) throw CircuitError("an analysis line needs its type");
    Analysis a;
    bool known = false;
    for (Analysis::Type ty : { Analysis::Type::OP, Analysis::Type::DC, Analysis::Type::AC, Analysis::Type::Tran, Analysis::Type::Noise,
                               Analysis::Type::TF, Analysis::Type::Sens })
        if (t[0] == analysisKeyword(ty)) {
            a.type = ty;
            known = true;
        }
    if (!known) throw CircuitError("an unknown analysis: " + t[0]);
    for (size_t k = 1; k < t.size(); ++k) {
        const size_t eq = t[k].find('=');
        if (eq == std::string::npos || eq == 0) throw CircuitError("an analysis setting is not name=value: " + t[k]);
        const std::string key = t[k].substr(0, eq), value = unescapeName(t[k].substr(eq + 1));
        const Slot s = slot(a, key);
        if (s.d) {   // exactly as written
            double v = 0;
            const auto r = std::from_chars(value.data(), value.data() + value.size(), v);
            if (value.empty() || r.ec != std::errc{} || r.ptr != value.data() + value.size() || !std::isfinite(v))
                throw CircuitError(key + " is not a number: " + value);
            *s.d = v;
        } else {
            setAnalysisText(a, key, value);
        }
    }
    checkAnalysis(a);
    return a;
}

Analysis defaultAnalysis(Analysis::Type t, const Schematic& s) {
    Analysis a;
    a.type = t;
    const Part* src = firstSource(s, true);
    if (src == nullptr) src = firstSource(s, false);
    if (src != nullptr) a.source = src->comp.id;
    for (const Part& p : s.parts)
        if (p.type == Part::Type::Probe) {
            a.output = p.comp.id;
            break;
        }
    a.tstop = 10 * s.secondsPerDiv;
    a.tstep = a.tstop / 1000;
    a.sweep = { Sweep::Scale::Decade, 10, 1e6, 20 };
    if (t == Analysis::Type::DC) {
        const Part* v = nullptr;
        for (const Part& p : s.parts)
            if (p.type == Part::Type::Component && p.comp.type == "V" && v == nullptr) v = &p;
        if (v == nullptr) v = firstSource(s, false);
        a.param = "offset";
        double top = 5;
        if (v != nullptr) {
            a.part = v->comp.id;
            if (v->comp.get("offset") != 0) top = 2 * std::abs(v->comp.get("offset"));
        }
        a.sweep = { Sweep::Scale::Linear, 0, top, 51 };
    }
    return a;
}

}  // namespace ohm
