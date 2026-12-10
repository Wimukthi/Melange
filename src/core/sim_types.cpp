// src/core/sim_types.cpp - the table of part types, the parameters of a part and its validation.
#include "circuit.h"

#include <cmath>
#include <string>
#include <vector>

namespace ohm {
namespace {

using Rule = ParamDef::Rule;
using Wheel = ParamDef::Wheel;

ParamDef pd(const char* name, const char* label, const char* unit, double def, Rule rule, Wheel wheel) {
    ParamDef p;
    p.name = name;
    p.label = label;
    p.unit = unit;
    p.def = def;
    p.rule = rule;
    p.wheel = wheel;
    return p;
}

ParamDef withChoices(ParamDef p, std::initializer_list<const char*> choices) {
    for (const char* c : choices) p.choices.push_back(c);
    return p;
}

/// The parameter is advanced: see ParamDef::advanced.
ParamDef adv(ParamDef p) {
    p.advanced = true;
    return p;
}

/// The parameter is shown only while the parameter named `other` has one of `values`.
ParamDef onlyWhen(ParamDef p, const char* other, std::initializer_list<int> values) {
    p.onlyIf = other;
    for (int v : values) p.onlyValues.push_back(v);
    return p;
}

TypeInfo type(const char* name, const char* title, const char* prefix,
              std::initializer_list<const char*> pins, const char* mainParam,
              std::vector<ParamDef> params) {
    TypeInfo t;
    t.name = name;
    t.title = title;
    t.idPrefix = prefix;
    for (const char* pin : pins) t.pins.push_back(pin);
    t.mainParam = mainParam;
    t.params = std::move(params);
    return t;
}

/// The six parameters of a V or an I: the same in both, with `unit` for the offset and the amplitude.
std::vector<ParamDef> sourceParams(const char* unit) {
    ParamDef duty = pd("duty", "Duty", "%", 0.5, Rule::Fraction, Wheel::Add);
    duty.display = 100;
    duty.wheelStep = 0.05;
    return {
        withChoices(pd("wave", "Waveform", "", 0, Rule::Choice, Wheel::Next), { "DC", "Sine", "Square", "Triangle" }),
        pd("offset", "Offset", unit, 0, Rule::Any, Wheel::Percent),
        onlyWhen(pd("amplitude", "Amplitude", unit, 0, Rule::Any, Wheel::Percent), "wave", { 1, 2, 3 }),
        onlyWhen(pd("freq", "Frequency", "Hz", 1000, Rule::Positive, Wheel::Percent), "wave", { 1, 2, 3 }),
        onlyWhen(pd("phase", "Phase", "deg", 0, Rule::Any, Wheel::Percent), "wave", { 1, 3 }),
        onlyWhen(duty, "wave", { 2 }),
    };
}

/// The three parameters of an NPN and of a PNP.
std::vector<ParamDef> bjtParams() {
    return {
        pd("is", "Saturation current", "A", 1e-14, Rule::Positive, Wheel::Percent),
        pd("beta", "Current gain", "", 100, Rule::Positive, Wheel::Percent),
        pd("betaR", "Reverse current gain", "", 1, Rule::Positive, Wheel::Percent),
        // Gummel-Poon model parameters, at SPICE's defaults (with which the model is Ebers-Moll)
        adv(pd("nf", "Forward emission coefficient", "", 1, Rule::Positive, Wheel::Percent)),
        adv(pd("vaf", "Forward Early voltage (0: none)", "V", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("ikf", "Forward knee current (0: none)", "A", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("ise", "B-E leakage saturation current", "A", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("ne", "B-E leakage emission coefficient", "", 1.5, Rule::Positive, Wheel::Percent)),
        adv(pd("nr", "Reverse emission coefficient", "", 1, Rule::Positive, Wheel::Percent)),
        adv(pd("var", "Reverse Early voltage (0: none)", "V", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("ikr", "Reverse knee current (0: none)", "A", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("isc", "B-C leakage saturation current", "A", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("nc", "B-C leakage emission coefficient", "", 2, Rule::Positive, Wheel::Percent)),
        adv(pd("rb", "Base resistance at zero bias", "Ohm", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("rbm", "Minimum base resistance (0: the same as RB)", "Ohm", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("irb", "Current where the base resistance is halfway to its minimum (0: none)", "A", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("re", "Emitter resistance", "Ohm", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("rc", "Collector resistance", "Ohm", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("cje", "B-E zero-bias junction capacitance", "F", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("vje", "B-E junction potential", "V", 0.75, Rule::Positive, Wheel::Percent)),
        adv(pd("mje", "B-E grading coefficient", "", 0.33, Rule::Fraction, Wheel::Percent)),
        adv(pd("cjc", "B-C zero-bias junction capacitance", "F", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("vjc", "B-C junction potential", "V", 0.75, Rule::Positive, Wheel::Percent)),
        adv(pd("mjc", "B-C grading coefficient", "", 0.33, Rule::Fraction, Wheel::Percent)),
        adv(pd("fc", "Forward-bias capacitance coefficient", "", 0.5, Rule::Fraction, Wheel::Percent)),
        adv(pd("tf", "Forward transit time", "s", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("xtf", "Transit time bias coefficient", "", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("vtf", "Transit time B-C voltage dependence (0: none)", "V", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("itf", "Transit time high-current parameter", "A", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("tr", "Reverse transit time", "s", 0, Rule::NonNegative, Wheel::Percent)),
    };
}

std::string lower(const std::string& s) {
    std::string r = s;
    for (char& c : r)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return r;
}

/// "a" or "an" before a part title: "a resistor", "an NPN transistor".
const char* article(const std::string& title) {
    static const std::string kAnFirst = "AEIOUaeiouFHLMNRSXfhlmnrsx";
    return !title.empty() && kAnFirst.find(title[0]) != std::string::npos ? "an" : "a";
}

std::string joinChoices(const std::vector<std::string>& choices) {
    std::string s;
    for (size_t k = 0; k < choices.size(); ++k) {
        if (k != 0) s += ", ";
        s += choices[k];
    }
    return s;
}

}  // namespace

const std::vector<TypeInfo>& partTypes() {
    static const std::vector<TypeInfo> types = {
        type("R", "Resistor", "R", { "a", "b" }, "value",
             { pd("value", "Resistance", "Ohm", 1000, Rule::Positive, Wheel::E12) }),
        type("C", "Capacitor", "C", { "a", "b" }, "value",
             { pd("value", "Capacitance", "F", 1e-6, Rule::Positive, Wheel::E12),
               pd("ic", "Initial voltage", "V", 0, Rule::Any, Wheel::Percent) }),
        type("L", "Inductor", "L", { "a", "b" }, "value",
             { pd("value", "Inductance", "H", 1e-3, Rule::Positive, Wheel::E12),
               pd("ic", "Initial current", "A", 0, Rule::Any, Wheel::Percent) }),
        type("V", "Voltage source", "V", { "a", "b" }, "", sourceParams("V")),
        type("I", "Current source", "I", { "a", "b" }, "", sourceParams("A")),
        type("D", "Diode", "D", { "anode", "cathode" }, "",
             { pd("is", "Saturation current", "A", 1e-14, Rule::Positive, Wheel::Percent),
               pd("n", "Emission coefficient", "", 1, Rule::Positive, Wheel::Percent),
               adv(pd("rs", "Series resistance", "Ohm", 0, Rule::NonNegative, Wheel::Percent)),
               adv(pd("cjo", "Zero-bias junction capacitance", "F", 0, Rule::NonNegative, Wheel::Percent)),
               adv(pd("vj", "Junction potential", "V", 1, Rule::Positive, Wheel::Percent)),
               adv(pd("m", "Grading coefficient", "", 0.5, Rule::Fraction, Wheel::Percent)),
               adv(pd("fc", "Forward-bias capacitance coefficient", "", 0.5, Rule::Fraction, Wheel::Percent)),
               adv(pd("tt", "Transit time", "s", 0, Rule::NonNegative, Wheel::Percent)),
               adv(pd("bv", "Reverse breakdown voltage", "V", 0, Rule::NonNegative, Wheel::Percent)),     // 0: no breakdown
               adv(pd("ibv", "Current at the breakdown voltage", "A", 1e-3, Rule::Positive, Wheel::Percent)) }),
        type("NPN", "NPN transistor", "Q", { "collector", "base", "emitter" }, "", bjtParams()),
        type("PNP", "PNP transistor", "Q", { "collector", "base", "emitter" }, "", bjtParams()),
        type("NMOS", "N-channel MOSFET", "M", { "drain", "gate", "source" }, "",
             { pd("vth", "Threshold voltage", "V", 2, Rule::Any, Wheel::Percent),
               pd("kp", "Transconductance", "A/V\xc2\xb2", 0.1, Rule::Positive, Wheel::Percent) }),
        type("OpAmp", "Op-amp", "U", { "out", "in+", "in-" }, "",
             { pd("gain", "Open-loop gain", "", 1e5, Rule::Positive, Wheel::Percent),
               pd("vmax", "Output maximum", "V", 15, Rule::Any, Wheel::Percent),
               pd("vmin", "Output minimum", "V", -15, Rule::Any, Wheel::Percent) }),
        type("Switch", "Switch", "S", { "a", "b" }, "",
             { withChoices(pd("closed", "State", "", 0, Rule::Flag, Wheel::Next), { "Open", "Closed" }) }),
    };
    return types;
}

const TypeInfo* findType(const std::string& name) {
    for (const TypeInfo& t : partTypes())
        if (t.name == name) return &t;
    return nullptr;
}

double Component::get(const std::string& name) const {
    const TypeInfo* t = findType(type);
    if (t == nullptr) throw CircuitError(id + ": there is no part type " + type);
    for (const ParamDef& p : t->params)
        if (p.name == name) {
            const auto it = params.find(name);
            return it == params.end() ? p.def : it->second;
        }
    throw CircuitError(id + ": " + article(t->title) + " " + t->title + " has no parameter " + name);
}

Component& Component::set(const std::string& name, double v) {
    params[name] = v;
    return *this;
}

Wave Component::wave() const {
    Wave w;
    w.type = static_cast<Wave::Type>(static_cast<int>(get("wave")));
    w.offset = get("offset");
    w.amplitude = get("amplitude");
    w.freq = get("freq");
    w.phaseDeg = get("phase");
    w.duty = get("duty");
    return w;
}

Component& Component::setWave(const Wave& w) {
    set("wave", static_cast<int>(w.type));
    set("offset", w.offset);
    set("amplitude", w.amplitude);
    set("freq", w.freq);
    set("phase", w.phaseDeg);
    set("duty", w.duty);
    return *this;
}

std::string checkComponent(const Component& c) {
    const TypeInfo* t = findType(c.type);
    if (t == nullptr) return c.id + ": there is no part type " + c.type;
    if (c.nodes.size() != t->pins.size())
        return c.id + ": " + article(t->title) + " " + t->title + " needs " + std::to_string(t->pins.size()) +
               " pins, got " + std::to_string(c.nodes.size());
    for (const auto& [name, value] : c.params) {
        bool known = false;
        for (const ParamDef& p : t->params)
            if (p.name == name) known = true;
        if (!known) return c.id + ": " + article(t->title) + " " + t->title + " has no parameter " + name;
    }
    for (const ParamDef& p : t->params) {
        const auto it = c.params.find(p.name);
        const double v = it == c.params.end() ? p.def : it->second;
        const std::string what = "the " + lower(p.label);
        switch (p.rule) {
            case Rule::Any:
                if (!std::isfinite(v)) return c.id + ": " + what + " must be a finite number";
                break;
            case Rule::Positive:
                if (!std::isfinite(v) || !(v > 0)) return c.id + ": " + what + " must be greater than 0";
                break;
            case Rule::NonNegative:
                if (!std::isfinite(v) || v < 0) return c.id + ": " + what + " must be 0 or more";
                break;
            case Rule::Fraction:
                if (!std::isfinite(v) || v < 0 || v > 1) return c.id + ": " + what + " must be between 0 and 1";
                break;
            case Rule::Choice:
                if (!std::isfinite(v) || v != std::floor(v) || v < 0 || v >= static_cast<double>(p.choices.size()))
                    return c.id + ": " + what + " must be one of: " + joinChoices(p.choices);
                break;
            case Rule::Flag:
                if (!(v == 0 || v == 1)) return c.id + ": " + what + " must be 0 or 1";
                break;
        }
    }
    // A diode's grading and forward-bias capacitance coefficients divide by 1 - m and 1 - fc.
    if (c.type == "D") {
        if (c.get("m") >= 0.95) return c.id + ": the grading coefficient must be below 0.95";
        if (c.get("fc") >= 0.95) return c.id + ": the forward-bias capacitance coefficient must be below 0.95";
    }
    if (c.type == "NPN" || c.type == "PNP") {
        if (c.get("mje") >= 0.95 || c.get("mjc") >= 0.95) return c.id + ": the grading coefficients must be below 0.95";
        if (c.get("fc") >= 0.95) return c.id + ": the forward-bias capacitance coefficient must be below 0.95";
    }
    // The rules between parameters: an op-amp's vmin must be below its vmax.
    const ParamDef* vmin = nullptr;
    const ParamDef* vmax = nullptr;
    for (const ParamDef& p : t->params) {
        if (p.name == "vmin") vmin = &p;
        if (p.name == "vmax") vmax = &p;
    }
    if (vmin != nullptr && vmax != nullptr) {
        auto valueOf = [&c, t](const ParamDef& p) {
            const auto it = c.params.find(p.name);
            return it == c.params.end() ? p.def : it->second;
        };
        if (!(valueOf(*vmin) < valueOf(*vmax))) return c.id + ": vmin must be below vmax";
    }
    return "";
}

}  // namespace ohm