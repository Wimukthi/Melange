// src/core/sim_spice_vdmos.cpp - the SPICE reader's power MOSFETs: a .model of type VDMOS, N-channel unless it says pchan.
#include "sim_spice.h"

#include <cmath>

namespace ohm {
namespace {

/// The other names LTspice and ngspice have for a parameter.
const std::pair<const char*, const char*> kOther[] = { { "vto", "vth" }, { "vth0", "vth" }, { "vtotc", "tcvth" }, { "bex", "mu" }, { "cj0", "cjo" },
                                                       { "mj", "m" }, { "tt1", "ttt1" }, { "tt2", "ttt2" } };

}  // namespace

const std::vector<std::string>& spiceVdmosKeys() {
    static const std::vector<std::string> keys = [] {
        std::vector<std::string> k;
        for (const ParamDef& p : findType("NVDMOS")->params)
            if (p.name != "vth" && p.name != "parallel") k.push_back(p.name);
        for (const auto& o : kOther) k.push_back(o.first);
        return k;
    }();
    return keys;
}

void spiceVdmos(const SpiceDeckBuilder::Pending& pe, const SpiceDeckBuilder::ModelDef& md, Component& comp) {
    if (comp.nodes.size() != 3) SpiceDeckBuilder::fail(pe.line, comp.id + ": a power MOSFET has its body on its source");
    comp.type = md.params.count("pchan") != 0 ? "PVDMOS" : "NVDMOS";
    for (const auto& [key, value] : md.params) {
        if (key == "pchan" || key == "tnom") continue;
        std::string name = key;
        for (const auto& [other, ours] : kOther)
            if (name == other) name = ours;
        comp.set(name, name == "is" && !(value > 0) ? 1e-30 : value);   // no body diode
    }
    for (const auto& [key, value] : pe.inst)
        if (key == "m") comp.set("parallel", value);
}

/// The conductance goes from 1/ROFF to 1/RON, its logarithm as a tanh of the control: LTspice's smooth switch (a negative
/// VH is half the width of its change).  A switch with hysteresis (VH > 0) changes at VT, without it.
void spiceSwitch(SpiceDeckBuilder& b, const SpiceDeckBuilder::Pending& pe, const SpiceDeckBuilder::ModelDef& md, Component& comp) {
    const bool current = pe.letter == 'w';
    if (md.type != (current ? "csw" : "sw")) SpiceDeckBuilder::fail(pe.line, comp.id + ": the model " + pe.model + " is not a switch of this kind");
    const auto get = [&](const char* key, double other) {
        const auto it = md.params.find(key);
        return it == md.params.end() ? other : it->second;
    };
    double at = get(current ? "it" : "vt", 0), half = get(current ? "ih" : "vh", 0);
    if (md.params.count("von") || md.params.count("voff")) {   // PSpice's VSWITCH
        const double on = get("von", 1), off = get("voff", 0);
        at = (on + off) / 2;
        half = -(on - off) / 2;
    }
    const double ron = get("ron", 1), roff = get("roff", 1e12);
    if (!(ron > 0) || !(roff > 0)) SpiceDeckBuilder::fail(pe.line, comp.id + ": RON and ROFF must be positive");
    if (half > 0) b.deck.warnings.push_back("line " + std::to_string(pe.line) + ": " + comp.id + " switches without its hysteresis");
    const bool turned = half < 0 && md.params.count("voff") && get("voff", 0) > get("von", 1);
    double width = std::fabs(half) / 2;
    if (half >= 0) width = current ? 1e-4 + 0.01 * std::fabs(at) : 0.01 + 0.01 * std::fabs(at);
    const double middle = -(std::log(ron) + std::log(roff)) / 2, swing = (std::log(roff) - std::log(ron)) / 2 * (turned ? -1 : 1);
    comp.expr = "v(" + comp.nodes[0] + "," + comp.nodes[1] + ")*exp(" + spiceFmt(middle) + "+(" + spiceFmt(swing) + ")*tanh((" + comp.expr + "-(" + spiceFmt(at) + "))/" +
                spiceFmt(width) + "))";
}

}  // namespace ohm
