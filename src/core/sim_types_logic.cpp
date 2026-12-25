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

/// The part's text (Component::expr) is a program, not an expression: see TypeInfo::program.
TypeInfo withExpressionText(TypeInfo t) {
    t.program = true;
    return t;
}

/// A library chip's logic block: its pins are those its program names (sim_mcu.h); not in the palette.
TypeInfo logicBlock(TypeInfo t) {
    t.palette = false;
    return t;
}

TypeInfo digital(TypeInfo t) {
    t.digital = t.name == "Gate" || t.name == "Inverter" ? "gate" : t.name == "Clock" || t.name == "PWM" ? "clock" : t.name == "MCU" ? "microcontroller" : t.name == "Logic" ? "logic" : "flip-flop";
    return t;
}

/// A share shown and typed as a percentage, the wheel in steps of 5 %.
ParamDef percent(ParamDef p) {
    p.display = 100;
    p.wheelStep = 0.05;
    return p;
}

/// A timed part's output: its high voltage, resistance and edge.
std::vector<ParamDef> outputParams(std::vector<ParamDef> params) {
    params.push_back(pd("high", "High voltage", "V", 5, Rule::Positive, Wheel::Percent));
    params.push_back(adv(pd("rout", "Output resistance", "Ohm", 50, Rule::Positive, Wheel::Percent)));
    params.push_back(adv(pd("edge", "Output edge time", "s", 5e-9, Rule::Positive, Wheel::Percent)));
    return params;
}

}  // namespace

std::vector<TypeInfo> logicTypes() {
    return {
        digital(type("Gate", "Logic gate", "U", { "out", "in1", "in2", "vdd", "vss" }, "",
                     logicParams({ withChoices(pd("kind", "Function", "", 0, Rule::Choice, Wheel::Next), { "AND", "NAND", "OR", "NOR", "XOR", "XNOR" }) }))),
        digital(type("Inverter", "Inverter", "U", { "out", "in", "vdd", "vss" }, "",
                     logicParams({ withChoices(pd("kind", "Function", "", 0, Rule::Choice, Wheel::Next), { "Inverter", "Buffer" }) }))),
        digital(type("DFF", "D flip-flop", "U", { "q", "qn", "d", "clk", "set", "reset", "vdd", "vss" }, "",
                     logicParams({ withChoices(pd("trigger", "Clocked by", "", 0, Rule::Choice, Wheel::Next), { "Rising edge", "Falling edge", "High level" }),
                                   withChoices(pd("first", "Starts at", "", 0, Rule::Flag, Wheel::Next), { "0", "1" }) }))),
        digital(type("JKFF", "JK flip-flop", "U", { "q", "qn", "j", "clk", "k", "set", "reset", "vdd", "vss" }, "",
                     logicParams({ withChoices(pd("trigger", "Clocked by", "", 0, Rule::Choice, Wheel::Next), { "Rising edge", "Falling edge" }),
                                   withChoices(pd("first", "Starts at", "", 0, Rule::Flag, Wheel::Next), { "0", "1" }) }))),
        digital(type("Clock", "Clock", "U", { "out", "vdd", "vss" }, "freq",
                     outputParams({ pd("freq", "Frequency", "Hz", 1000, Rule::Positive, Wheel::Percent),
                                    percent(pd("duty", "Duty", "%", 0.5, Rule::Fraction, Wheel::Add)),
                                    pd("td", "Starts after", "s", 0, Rule::NonNegative, Wheel::Percent) }))),
        digital(type("PWM", "PWM generator", "U", { "out", "in", "vdd", "vss" }, "freq",
                     outputParams({ pd("freq", "Frequency", "Hz", 1000, Rule::Positive, Wheel::Percent) }))),
        logicBlock(withExpressionText(digital(type("MCU", "Microcontroller", "U", { "out1", "out2", "out3", "out4", "in1", "in2", "in3", "in4", "vdd", "vss" }, "",
                     logicParams({ pd("rate", "Program runs per second", "Hz", 100000, Rule::Positive, Wheel::Percent),
                                   pd("pwmfreq", "PWM frequency", "Hz", 1000, Rule::Positive, Wheel::Percent) }))))),
        logicBlock(withExpressionText(type("Micro", "Microcontroller", "U", {}, "", { pd("clock", "Clock", "Hz", 0, Rule::NonNegative, Wheel::Percent) }))),
        logicBlock(withExpressionText(digital(type("Logic", "Logic block", "U", {}, "", logicParams({}))))),
    };
}

}  // namespace ohm::typedefs
