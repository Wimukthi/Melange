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

/// The temperature parameters (advanced) of the parts that have them, by name, appended to `params`.
std::vector<ParamDef> withTemp(std::vector<ParamDef> params, std::initializer_list<const char*> names) {
    static const ParamDef all[] = {
        pd("tnom", "Temperature the model was measured at", "degC", 27, Rule::Any, Wheel::Percent),
        pd("eg", "Activation energy", "eV", 1.11, Rule::Positive, Wheel::Percent),
        pd("xti", "Saturation current temperature exponent", "", 3, Rule::Any, Wheel::Percent),
        pd("xtb", "Beta temperature exponent", "", 0, Rule::Any, Wheel::Percent),
        pd("vtotc", "Threshold temperature coefficient", "V/degC", 0, Rule::Any, Wheel::Percent),
        pd("betatce", "Beta temperature coefficient", "%/degC", 0, Rule::Any, Wheel::Percent),
        pd("tc1", "Linear temperature coefficient", "1/degC", 0, Rule::Any, Wheel::Percent),
        pd("tc2", "Quadratic temperature coefficient", "1/degC^2", 0, Rule::Any, Wheel::Percent),
    };
    for (const char* n : names)
        for (const ParamDef& p : all)
            if (p.name == n) params.push_back(adv(p));
    return params;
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
/// The MOSFET's parameters; vth is SPICE's VTO (negative for a PMOS), kp its KP, the rest level-1 model and instance
/// parameters at SPICE's defaults (W = L = 100 um, so that kp is the transconductance factor itself).
std::vector<ParamDef> mosParams(double vth) {
    return withTemp({
        pd("vth", "Threshold voltage", "V", vth, Rule::Any, Wheel::Percent),
        pd("kp", "Transconductance", "A/V\xc2\xb2", 0.1, Rule::Positive, Wheel::Percent),
        adv(pd("w", "Channel width", "m", 0.0001, Rule::Positive, Wheel::Percent)),
        adv(pd("l", "Channel length", "m", 0.0001, Rule::Positive, Wheel::Percent)),
        adv(pd("ld", "Lateral diffusion", "m", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("lambda", "Channel-length modulation", "1/V", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("gamma", "Body effect coefficient", "V^0.5", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("phi", "Surface potential", "V", 0.6, Rule::Positive, Wheel::Percent)),
        adv(pd("rd", "Drain resistance", "Ohm", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("rs", "Source resistance", "Ohm", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("is", "Bulk junction saturation current", "A", 1e-14, Rule::NonNegative, Wheel::Percent)),
        adv(pd("cbd", "Zero-bias B-D capacitance", "F", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("cbs", "Zero-bias B-S capacitance", "F", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("pb", "Bulk junction potential", "V", 0.8, Rule::Positive, Wheel::Percent)),
        adv(pd("cj", "Bulk junction bottom capacitance per area", "F/m^2", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("mj", "Bulk junction bottom grading coefficient", "", 0.5, Rule::Fraction, Wheel::Percent)),
        adv(pd("cjsw", "Bulk junction sidewall capacitance per length", "F/m", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("mjsw", "Bulk junction sidewall grading coefficient", "", 0.5, Rule::Fraction, Wheel::Percent)),
        adv(pd("fc", "Forward-bias capacitance coefficient", "", 0.5, Rule::Fraction, Wheel::Percent)),
        adv(pd("cgso", "G-S overlap capacitance per width", "F/m", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("cgdo", "G-D overlap capacitance per width", "F/m", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("cgbo", "G-B overlap capacitance per length", "F/m", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("tox", "Oxide thickness (0: no gate capacitance)", "m", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("ad", "Drain area", "m^2", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("as", "Source area", "m^2", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("pd", "Drain perimeter", "m", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("ps", "Source perimeter", "m", 0, Rule::NonNegative, Wheel::Percent)),
    }, { "tnom" });
}

/// The mouse wheel adds `step` (Wheel::Add).
ParamDef stepBy(ParamDef p, double step) {
    p.wheelStep = step;
    return p;
}

/// The type's parts have an expression: see TypeInfo::expression.
TypeInfo withExpression(TypeInfo t) {
    t.expression = true;
    return t;
}

/// The type's parts name other parts: see TypeInfo::refs.
TypeInfo withRefs(TypeInfo t, std::initializer_list<const char*> refs) {
    for (const char* r : refs) t.refs.push_back(r);
    return t;
}

/// The type is left out of the palette: see TypeInfo::palette.
TypeInfo hidden(TypeInfo t) {
    t.palette = false;
    return t;
}

/// The JFET's parameters, SPICE's names and defaults: Id = beta (vgs - vto)^2 (1 + lambda vds) in saturation.  vto is
/// negative for both polarities (the device-polarity pinch-off voltage, as in SPICE).
std::vector<ParamDef> jfetParams() {
    return withTemp({
        pd("vto", "Pinch-off voltage", "V", -2, Rule::Any, Wheel::Percent),
        pd("beta", "Transconductance", "A/V\xc2\xb2", 1e-4, Rule::Positive, Wheel::Percent),
        adv(pd("lambda", "Channel-length modulation", "1/V", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("b", "Doping tail parameter", "", 1, Rule::Positive, Wheel::Percent)),
        adv(pd("rd", "Drain resistance", "Ohm", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("rs", "Source resistance", "Ohm", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("cgs", "Zero-bias G-S capacitance", "F", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("cgd", "Zero-bias G-D capacitance", "F", 0, Rule::NonNegative, Wheel::Percent)),
        adv(pd("pb", "Gate junction potential", "V", 1, Rule::Positive, Wheel::Percent)),
        adv(pd("is", "Gate junction saturation current", "A", 1e-14, Rule::Positive, Wheel::Percent)),
        adv(pd("n", "Gate junction emission coefficient", "", 1, Rule::Positive, Wheel::Percent)),
        adv(pd("fc", "Forward-bias capacitance coefficient", "", 0.5, Rule::Fraction, Wheel::Percent)),
    }, { "tnom", "vtotc", "betatce" });
}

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

/// "a" or "an" before a part title (also in sim_types_check.cpp).
const char* article(const std::string& title) {
    static const std::string kAnFirst = "AEIOUaeiouFHLMNRSXfhlmnrsx";
    return !title.empty() && kAnFirst.find(title[0]) != std::string::npos ? "an" : "a";
}

}  // namespace

const std::vector<TypeInfo>& partTypes() {
    static const std::vector<TypeInfo> types = {
        type("R", "Resistor", "R", { "a", "b" }, "value",
             withTemp({ pd("value", "Resistance", "Ohm", 1000, Rule::Positive, Wheel::E12) }, { "tc1", "tc2" })),
        type("C", "Capacitor", "C", { "a", "b" }, "value",
             withTemp({ pd("value", "Capacitance", "F", 1e-6, Rule::Positive, Wheel::E12),
                        pd("ic", "Initial voltage", "V", 0, Rule::Any, Wheel::Percent) }, { "tc1", "tc2" })),
        type("L", "Inductor", "L", { "a", "b" }, "value",
             withTemp({ pd("value", "Inductance", "H", 1e-3, Rule::Positive, Wheel::E12),
                        pd("ic", "Initial current", "A", 0, Rule::Any, Wheel::Percent) }, { "tc1", "tc2" })),
        type("V", "Voltage source", "V", { "a", "b" }, "", sourceParams("V")),
        type("I", "Current source", "I", { "a", "b" }, "", sourceParams("A")),
        type("D", "Diode", "D", { "anode", "cathode" }, "",
             withTemp({ pd("is", "Saturation current", "A", 1e-14, Rule::Positive, Wheel::Percent),
               pd("n", "Emission coefficient", "", 1, Rule::Positive, Wheel::Percent),
               adv(pd("rs", "Series resistance", "Ohm", 0, Rule::NonNegative, Wheel::Percent)),
               adv(pd("cjo", "Zero-bias junction capacitance", "F", 0, Rule::NonNegative, Wheel::Percent)),
               adv(pd("vj", "Junction potential", "V", 1, Rule::Positive, Wheel::Percent)),
               adv(pd("m", "Grading coefficient", "", 0.5, Rule::Fraction, Wheel::Percent)),
               adv(pd("fc", "Forward-bias capacitance coefficient", "", 0.5, Rule::Fraction, Wheel::Percent)),
               adv(pd("tt", "Transit time", "s", 0, Rule::NonNegative, Wheel::Percent)),
               adv(pd("bv", "Reverse breakdown voltage", "V", 0, Rule::NonNegative, Wheel::Percent)),     // 0: no breakdown
               adv(pd("ibv", "Current at the breakdown voltage", "A", 1e-3, Rule::Positive, Wheel::Percent)) }, { "tnom", "eg", "xti" })),
        type("NPN", "NPN transistor", "Q", { "collector", "base", "emitter" }, "", withTemp(bjtParams(), { "tnom", "eg", "xti", "xtb" })),
        type("PNP", "PNP transistor", "Q", { "collector", "base", "emitter" }, "", withTemp(bjtParams(), { "tnom", "eg", "xti", "xtb" })),
        type("NMOS", "N-channel MOSFET", "M", { "drain", "gate", "source" }, "", mosParams(2)),
        type("PMOS", "P-channel MOSFET", "M", { "drain", "gate", "source" }, "", mosParams(-2)),
        type("NJFET", "N-channel JFET", "J", { "drain", "gate", "source" }, "", jfetParams()),
        type("PJFET", "P-channel JFET", "J", { "drain", "gate", "source" }, "", jfetParams()),
        type("E", "Voltage-controlled voltage source", "E", { "out+", "out-", "in+", "in-" }, "gain",
             { pd("gain", "Voltage gain", "", 1, Rule::Any, Wheel::Percent) }),
        type("G", "Voltage-controlled current source", "G", { "out+", "out-", "in+", "in-" }, "gm",
             { pd("gm", "Transconductance", "S", 1e-3, Rule::Any, Wheel::Percent) }),
        withRefs(type("F", "Current-controlled current source", "F", { "out+", "out-" }, "gain",
                      { pd("gain", "Current gain", "", 1, Rule::Any, Wheel::Percent) }), { "Controlling source" }),
        withRefs(type("H", "Current-controlled voltage source", "H", { "out+", "out-" }, "r",
                      { pd("r", "Transresistance", "Ohm", 1000, Rule::Any, Wheel::Percent) }), { "Controlling source" }),
        withRefs(type("K", "Inductor coupling", "K", {}, "k",
                      { stepBy(pd("k", "Coupling coefficient", "", 1, Rule::Fraction, Wheel::Add), 0.01) }), { "Inductor 1", "Inductor 2" }),
        withExpression(type("B", "Behavioural source", "B", { "+", "-" }, "",
                            { withChoices(pd("output", "Output", "", 0, Rule::Choice, Wheel::Next), { "Voltage", "Current" }) })),
        type("OpAmp", "Op-amp", "U", { "out", "in+", "in-" }, "",
             { pd("gain", "Open-loop gain", "", 1e5, Rule::Positive, Wheel::Percent),
               pd("vmax", "Output maximum", "V", 15, Rule::Any, Wheel::Percent),
               pd("vmin", "Output minimum", "V", -15, Rule::Any, Wheel::Percent) }),
        type("Switch", "Switch", "S", { "a", "b" }, "",
             { withChoices(pd("closed", "State", "", 0, Rule::Flag, Wheel::Next), { "Open", "Closed" }) }),
        // With their own bulk pin: from SPICE decks and files; the palette gets them with the part search (Phase 4).
        hidden(type("NMOS4", "N-channel MOSFET with bulk", "M", { "drain", "gate", "source", "bulk" }, "", mosParams(2))),
        hidden(type("PMOS4", "P-channel MOSFET with bulk", "M", { "drain", "gate", "source", "bulk" }, "", mosParams(-2))),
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

}  // namespace ohm