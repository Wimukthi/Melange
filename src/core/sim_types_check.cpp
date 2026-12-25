// src/core/sim_types_check.cpp - checkComponent: whether a part is valid, by its type's table and the rules between
// parameters.  The one place that decides it; the editor, the file loader and the simulator all call it.
#include "circuit.h"
#include "sim_expr.h"
#include "sim_mcu.h"
#include "sim_micro.h"
#include "sim_transfer.h"

#include <cmath>
#include <string>
#include <vector>

namespace ohm {
namespace {

using Rule = ParamDef::Rule;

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

std::string checkComponent(const Component& c) {
    const TypeInfo* t = findType(c.type);
    if (t == nullptr) return c.id + ": there is no part type " + c.type;
    if (c.type == "X") {   // its pins and parameters are its definition's: flattening checks them
        if (c.subckt.empty()) return c.id + ": a subcircuit part names no subcircuit";
        if (c.nodes.empty()) return c.id + ": a subcircuit part needs pins";
        for (const auto& [name, value] : c.params)
            if (!std::isfinite(value)) return c.id + ": the parameter " + name + " must be a finite number";
        if (!c.refs.empty()) return c.id + ": a subcircuit part names no parts";   // its expr: a microcontroller's program
        return "";
    }
    if (!c.subckt.empty()) return c.id + ": only a subcircuit part names a subcircuit";
    size_t pinCount = t->pins.size();
    if (c.type == "Logic") {   // its pins are those its program names
        try {
            sim::McuProgram::Pins p;
            const sim::McuProgram program(sim::McuProgram::header(c.expr, p), p);
            pinCount = p.ins.size() + p.outs.size() + (p.supply ? 2 : 0);
        } catch (const CircuitError& e) {
            return c.id + ": " + e.what();
        }
    }
    if (c.type == "Micro") {
        const std::string error = sim::checkMicro(c.expr, c.nodes.size(), c.get("clock"));
        return error.empty() ? "" : c.id.substr(0, c.id.rfind('.')) + ": " + error;   // the X part that holds it
    }
    if (!t->digital.empty() && c.type != "Logic" && c.nodes.size() + 2 == pinCount) pinCount -= 2;   // no supply pins: its high
    if (c.nodes.size() != pinCount)
        return c.id + ": " + article(t->title) + " " + t->title + " needs " + std::to_string(pinCount) +
               " pins, got " + std::to_string(c.nodes.size());
    if (c.refs.size() != t->refs.size())
        return c.id + ": " + article(t->title) + " " + t->title + " names " + std::to_string(t->refs.size()) + " other parts, got " +
               std::to_string(c.refs.size());
    for (size_t k = 0; k < c.refs.size(); ++k)
        if (c.refs[k].empty()) return c.id + ": the " + lower(t->refs[k]) + " is not named";
    if (t->expression) {
        try {
            const sim::Expression e(c.expr);
        } catch (const CircuitError& e) {
            return c.id + ": " + e.what();
        }
    } else if (t->transfer) {
        try {
            (void) sim::parseTransfer(c.expr);
        } catch (const CircuitError& e) {
            return c.id + ": " + e.what();
        }
    } else if (t->program) {
        try {
            if (c.type == "MCU") (void) sim::McuProgram(c.expr);
        } catch (const CircuitError& e) {
            return c.id + ": " + e.what();
        }
    } else if ((c.type == "V" || c.type == "I") && c.get("wave") == static_cast<int>(Wave::Type::Pwl)) {
        try {
            (void) parsePwl(c.expr);   // a PWL source's points
        } catch (const CircuitError& e) {
            return c.id + ": " + e.what();
        }
    } else if (!c.expr.empty()) {
        return c.id + ": " + article(t->title) + " " + t->title + " has no expression";
    }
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
    if (!t->digital.empty() && t->digital != "clock") {
        const double middle = c.get("threshold"), half = c.get("hyst") / 2;
        if (!(middle - half > 0) || !(middle + half < 1)) return c.id + ": the input thresholds must lie between 0 and the high voltage";
    }
    // A diode's grading and forward-bias capacitance coefficients divide by 1 - m and 1 - fc.
    if (c.type == "D") {
        if (c.get("m") >= 0.95) return c.id + ": the grading coefficient must be below 0.95";
        if (c.get("fc") >= 0.95) return c.id + ": the forward-bias capacitance coefficient must be below 0.95";
    }
    if (c.type == "NMOS" || c.type == "PMOS" || c.type == "NMOS4" || c.type == "PMOS4") {
        if (!(c.get("l") - 2 * c.get("ld") > 0)) return c.id + ": the channel length must be more than twice the lateral diffusion";
        if (c.get("mj") >= 0.95 || c.get("mjsw") >= 0.95) return c.id + ": the grading coefficients must be below 0.95";
        if (c.get("fc") >= 0.95) return c.id + ": the forward-bias capacitance coefficient must be below 0.95";
    }
    if (c.type == "NVDMOS" || c.type == "PVDMOS") {
        if (c.get("m") >= 0.95) return c.id + ": the grading coefficient must be below 0.95";
        if (c.get("fc") >= 0.95) return c.id + ": the forward-bias capacitance coefficient must be below 0.95";
        if (c.get("cgdmin") > c.get("cgdmax")) return c.id + ": the smallest gate-drain capacitance must not be above the largest";
    }
    if (c.type == "NJFET" || c.type == "PJFET") {
        if (c.get("fc") >= 0.95) return c.id + ": the forward-bias capacitance coefficient must be below 0.95";
        if (!(c.get("pb") > c.get("vto"))) return c.id + ": the junction potential must be above the pinch-off voltage";
    }
    if (c.type == "NPN" || c.type == "PNP") {
        if (c.get("mje") >= 0.95 || c.get("mjc") >= 0.95) return c.id + ": the grading coefficients must be below 0.95";
        if (c.get("fc") >= 0.95) return c.id + ": the forward-bias capacitance coefficient must be below 0.95";
    }
    if ((c.type == "V" || c.type == "I") && c.get("wave") == static_cast<int>(Wave::Type::Pulse) && c.get("per") > 0 &&
        c.get("tr") + c.get("pw") + c.get("tf") > c.get("per") * (1 + 1e-12))
        return c.id + ": the rise, the width and the fall of a pulse must fit in its period";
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

Wave Component::wave() const {
    Wave w;
    w.type = static_cast<Wave::Type>(static_cast<int>(get("wave")));
    w.offset = get("offset");
    w.amplitude = get("amplitude");
    w.freq = get("freq");
    w.phaseDeg = get("phase");
    w.duty = get("duty");
    w.td = get("td");
    w.theta = get("theta");
    w.v1 = get("v1");
    w.v2 = get("v2");
    w.tr = get("tr");
    w.tf = get("tf");
    w.pw = get("pw");
    w.per = get("per");
    w.repeat = get("repeat") != 0;
    if (w.type == Wave::Type::Pwl) w.points = parsePwl(expr);
    return w;
}

Component& Component::setWave(const Wave& w) {
    set("wave", static_cast<int>(w.type));
    set("offset", w.offset);
    set("amplitude", w.amplitude);
    set("freq", w.freq);
    set("phase", w.phaseDeg);
    set("duty", w.duty);
    set("td", w.td);
    set("theta", w.theta);
    set("v1", w.v1);
    set("v2", w.v2);
    set("tr", w.tr);
    set("tf", w.tf);
    set("pw", w.pw);
    set("per", w.per);
    set("repeat", w.repeat ? 1 : 0);
    expr = w.type == Wave::Type::Pwl ? formatPwl(w.points) : std::string();
    return *this;
}

}  // namespace ohm
