// src/core/sim_spice_vdmos.cpp - the SPICE reader's power MOSFETs: a .model of type VDMOS, N-channel unless it says pchan.
#include "sim_spice.h"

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
        comp.set(name, value);
    }
    for (const auto& [key, value] : pe.inst)
        if (key == "m") comp.set("parallel", value);
}

}  // namespace ohm
