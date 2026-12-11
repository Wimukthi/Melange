// src/core/sim_types_vdmos.cpp - the power MOSFETs' entries of the table of part types (sim_types.cpp): SPICE's VDMOS
// model, its parameters under SPICE's names (VTO is vth) and at ngspice's defaults.
#include "sim_types_param.h"

namespace ohm::typedefs {
namespace {

std::vector<ParamDef> vdmosParams(double vth, double kp) {
    const auto any = [](const char* name, const char* label, const char* unit, double def) { return adv(pd(name, label, unit, def, Rule::Any, Wheel::Percent)); };
    const auto pos = [](const char* name, const char* label, const char* unit, double def) { return adv(pd(name, label, unit, def, Rule::Positive, Wheel::Percent)); };
    const auto non = [](const char* name, const char* label, const char* unit, double def) { return adv(pd(name, label, unit, def, Rule::NonNegative, Wheel::Percent)); };
    return {
        pd("vth", "Threshold voltage", "V", vth, Rule::Any, Wheel::Percent),
        pd("kp", "Transconductance", "A/V\xc2\xb2", kp, Rule::Positive, Wheel::Percent),
        pd("rd", "Drain resistance", "Ohm", 0, Rule::NonNegative, Wheel::Percent),
        pd("rs", "Source resistance", "Ohm", 0, Rule::NonNegative, Wheel::Percent),
        pd("bv", "Breakdown voltage", "V", 0, Rule::NonNegative, Wheel::Percent),
        non("rg", "Gate resistance", "Ohm", 0),
        any("lambda", "Channel-length modulation", "1/V", 0),
        non("theta", "Vertical-field mobility reduction", "1/V", 0),
        pos("mtriode", "Linear-region conductance multiplier", "", 1),
        pos("ksubthres", "Subthreshold slope", "V", 0.1),
        any("subshift", "Subthreshold shift", "V", 0),
        non("rq", "Quasi-saturation resistance", "Ohm", 0),
        non("vq", "Quasi-saturation voltage", "V", 0),
        non("rds", "Drain-source leakage resistance (0: none)", "Ohm", 0),
        non("cgs", "Gate-source capacitance", "F", 1.4e-9),
        non("cgdmax", "Largest gate-drain capacitance", "F", 2e-9),
        non("cgdmin", "Smallest gate-drain capacitance", "F", 2e-11),
        pos("a", "Gate-drain capacitance sharpness", "1/V", 1),
        pos("is", "Body diode saturation current", "A", 1e-14),
        pos("n", "Body diode emission coefficient", "", 1),
        non("rb", "Body diode series resistance", "Ohm", 0),
        non("cjo", "Body diode zero-bias capacitance", "F", 5e-10),
        pos("vj", "Body diode junction potential", "V", 0.8),
        adv(pd("m", "Body diode grading coefficient", "", 0.5, Rule::Fraction, Wheel::Percent)),
        adv(pd("fc", "Forward-bias capacitance coefficient", "", 0.5, Rule::Fraction, Wheel::Percent)),
        non("tt", "Body diode transit time", "s", 0),
        pos("ibv", "Current at breakdown", "A", 1e-10),
        pos("nbv", "Breakdown emission coefficient", "", 1),
        pos("parallel", "Devices in parallel", "", 1),
        any("tnom", "Temperature the model was measured at", "degC", 27),
        pos("eg", "Activation energy", "eV", 1.11),
        any("xti", "Saturation current temperature exponent", "", 3),
        any("mu", "Transconductance temperature exponent", "", -1.5),
        any("tcvth", "Threshold temperature coefficient", "V/degC", 0),
        any("tksubthres1", "Subthreshold slope, linear temperature coefficient", "1/degC", 0),
        any("tksubthres2", "Subthreshold slope, quadratic temperature coefficient", "1/degC^2", 0),
        any("texp0", "Drain resistance temperature exponent (0: TRD1, TRD2)", "", 0),
        any("texp1", "Quasi-saturation resistance temperature exponent", "", 0.3),
        any("trd1", "Drain resistance, linear temperature coefficient", "1/degC", 0),
        any("trd2", "Drain resistance, quadratic temperature coefficient", "1/degC^2", 0),
        any("trs1", "Source resistance, linear temperature coefficient", "1/degC", 0),
        any("trs2", "Source resistance, quadratic temperature coefficient", "1/degC^2", 0),
        any("trg1", "Gate resistance, linear temperature coefficient", "1/degC", 0),
        any("trg2", "Gate resistance, quadratic temperature coefficient", "1/degC^2", 0),
        any("trb1", "Body diode resistance, linear temperature coefficient", "1/degC", 0),
        any("trb2", "Body diode resistance, quadratic temperature coefficient", "1/degC^2", 0),
        any("ttt1", "Transit time, linear temperature coefficient", "1/degC", 0),
        any("ttt2", "Transit time, quadratic temperature coefficient", "1/degC^2", 0),
        non("kf", "Flicker noise coefficient", "", 0),
        pos("af", "Flicker noise exponent", "", 1),
    };
}

}  // namespace

std::vector<TypeInfo> vdmosTypes() {
    std::vector<TypeInfo> v = { type("NVDMOS", "N-channel power MOSFET", "M", { "drain", "gate", "source" }, "", vdmosParams(3, 20)),
                                type("PVDMOS", "P-channel power MOSFET", "M", { "drain", "gate", "source" }, "", vdmosParams(-3, 10)) };
    for (TypeInfo& t : v) t.palette = false;   // Find part has them, and the model field of an NMOS or PMOS
    return v;
}

}  // namespace ohm::typedefs
