// src/core/sim_types_logic.cpp - the digital entries of the table of part types (sim_types.cpp).
#include "sim_types_param.h"

#include <utility>

namespace ohm::typedefs {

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

namespace {

/// The parameters of a digital part after its own: its supply, its thresholds (shares of the supply) and its timing.
std::vector<ParamDef> logicParams(std::vector<ParamDef> params) {
    params.push_back(pd("high", "High voltage", "V", 5, Rule::Positive, Wheel::Percent));
    params.push_back(pd("delay", "Delay", "s", 1e-8, Rule::Positive, Wheel::Percent));
    params.push_back(adv(pd("threshold", "Input threshold", "", 0.5, Rule::Fraction, Wheel::Percent)));
    params.push_back(pd("hyst", "Hysteresis (share of high)", "", 0.1, Rule::Fraction, Wheel::Percent));
    params.push_back(adv(pd("rout", "Output resistance", "Ohm", 50, Rule::Positive, Wheel::Percent)));
    params.push_back(adv(pd("edge", "Output edge time", "s", 5e-9, Rule::Positive, Wheel::Percent)));
    return params;
}

TypeInfo digital(TypeInfo t) {
    t.digital = t.name == "Gate" || t.name == "Inverter" ? "gate" : "flip-flop";
    return t;
}

}  // namespace

std::vector<TypeInfo> logicTypes() {
    return {
        digital(type("Gate", "Logic gate", "U", { "out", "in1", "in2" }, "",
                     logicParams({ withChoices(pd("kind", "Function", "", 0, Rule::Choice, Wheel::Next), { "AND", "NAND", "OR", "NOR", "XOR", "XNOR" }) }))),
        digital(type("Inverter", "Inverter", "U", { "out", "in" }, "",
                     logicParams({ withChoices(pd("kind", "Function", "", 0, Rule::Choice, Wheel::Next), { "Inverter", "Buffer" }) }))),
        digital(type("DFF", "D flip-flop", "U", { "q", "qn", "d", "clk", "set", "reset" }, "",
                     logicParams({ withChoices(pd("trigger", "Clocked by", "", 0, Rule::Choice, Wheel::Next), { "Rising edge", "Falling edge", "High level" }),
                                   withChoices(pd("first", "Starts at", "", 0, Rule::Flag, Wheel::Next), { "0", "1" }) }))),
        digital(type("JKFF", "JK flip-flop", "U", { "q", "qn", "j", "clk", "k", "set", "reset" }, "",
                     logicParams({ withChoices(pd("trigger", "Clocked by", "", 0, Rule::Choice, Wheel::Next), { "Rising edge", "Falling edge" }),
                                   withChoices(pd("first", "Starts at", "", 0, Rule::Flag, Wheel::Next), { "0", "1" }) }))),
    };
}

}  // namespace ohm::typedefs
