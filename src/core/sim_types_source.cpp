// src/core/sim_types_source.cpp - the parameters of the V and I sources: the waveform and what each waveform uses.
// A PWL source keeps its points as text in Component::expr ("0 0 1m 5 2m 0": time value pairs).
#include "sim_types_param.h"

namespace ohm::typedefs {

std::vector<ParamDef> sourceParams(const char* unit) {
    ParamDef duty = pd("duty", "Duty", "%", 0.5, Rule::Fraction, Wheel::Add);
    duty.display = 100;
    duty.wheelStep = 0.05;
    ParamDef repeat = withChoices(pd("repeat", "Repeat", "", 0, Rule::Flag, Wheel::Next), { "Once", "Repeat" });
    return {
        withChoices(pd("wave", "Waveform", "", 0, Rule::Choice, Wheel::Next), { "DC", "Sine", "Square", "Triangle", "Pulse", "PWL" }),
        onlyWhen(pd("offset", "Offset", unit, 0, Rule::Any, Wheel::Percent), "wave", { 0, 1, 2, 3 }),
        onlyWhen(pd("amplitude", "Amplitude", unit, 0, Rule::Any, Wheel::Percent), "wave", { 1, 2, 3 }),
        onlyWhen(pd("freq", "Frequency", "Hz", 1000, Rule::Positive, Wheel::Percent), "wave", { 1, 2, 3 }),
        onlyWhen(pd("phase", "Phase", "deg", 0, Rule::Any, Wheel::Percent), "wave", { 1, 3 }),
        onlyWhen(duty, "wave", { 2 }),
        onlyWhen(pd("v1", "Initial value", unit, 0, Rule::Any, Wheel::Percent), "wave", { 4 }),
        onlyWhen(pd("v2", "Pulsed value", unit, 1, Rule::Any, Wheel::Percent), "wave", { 4 }),
        onlyWhen(pd("td", "Delay", "s", 0, Rule::NonNegative, Wheel::Percent), "wave", { 1, 4, 5 }),
        onlyWhen(pd("theta", "Damping", "1/s", 0, Rule::Any, Wheel::Percent), "wave", { 1 }),
        onlyWhen(pd("tr", "Rise time", "s", 1e-6, Rule::NonNegative, Wheel::Percent), "wave", { 4 }),
        onlyWhen(pd("tf", "Fall time", "s", 1e-6, Rule::NonNegative, Wheel::Percent), "wave", { 4 }),
        onlyWhen(pd("pw", "Pulse width", "s", 0.5e-3, Rule::NonNegative, Wheel::Percent), "wave", { 4 }),
        onlyWhen(pd("per", "Period", "s", 1e-3, Rule::NonNegative, Wheel::Percent), "wave", { 4 }),
        onlyWhen(repeat, "wave", { 5 }),
    };
}

std::vector<ParamDef> voltageSourceParams() {
    std::vector<ParamDef> p = sourceParams("V");   // and a bench supply's constant-current limit
    p.push_back(adv(pd("ilim", "Current limit (0: none)", "A", 0, Rule::NonNegative, Wheel::Percent)));
    return p;
}

}  // namespace ohm::typedefs
