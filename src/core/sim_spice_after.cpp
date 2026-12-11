// src/core/sim_spice_after.cpp - the last steps of a deck (SpiceDeckBuilder::finish): currents in expressions, the area of
// a diode or transistor, LTspice's ideal diode.  See sim_spice.h.
#include "sim_spice.h"

#include <algorithm>
#include <cctype>

namespace ohm {

void spiceCurrents(std::vector<Component>& all) {
    std::map<std::string, size_t> at;
    for (size_t k = 0; k < all.size(); ++k) at[all[k].id] = k;
    for (Component& c : all) {
        if (c.type != "B") continue;
        for (int round = 0; round < 8; ++round) {   // an expression put in may read a current itself
            std::string out;
            bool changed = false;
            for (size_t p = 0; p < c.expr.size();) {
                const bool call = c.expr.compare(p, 2, "i(") == 0 && (p == 0 || !(std::isalnum(static_cast<unsigned char>(c.expr[p - 1])) || c.expr[p - 1] == '_'));
                const size_t close = call ? c.expr.find(')', p) : std::string::npos;
                const auto it = close == std::string::npos ? at.end() : at.find(spiceTrim(c.expr.substr(p + 2, close - p - 2)));
                const Component* of = it == at.end() ? nullptr : &all[it->second];
                if (of != nullptr && of != &c && of->type == "R") out += "(v(" + of->nodes[0] + "," + of->nodes[1] + ")/" + spiceFmt(of->get("value")) + ")";
                else if (of != nullptr && of != &c && of->type == "B" && of->get("output") == 1 && out.size() < 20000) out += "(" + of->expr + ")";
                else {
                    out += c.expr[p++];
                    continue;
                }
                changed = true;
                p = close + 1;
            }
            c.expr = out;
            if (!changed) break;
        }
    }
}

void spiceArea(const SpiceDeckBuilder::Pending& pe, Component& comp) {
    if (comp.type == "D" && comp.get("is") <= 0) comp.set("is", 1e-30);   // a diode that only breaks down
    for (const auto& [key, area] : pe.inst) {
        if (key != "area" || area == 1 || !(area > 0)) continue;
        const bool diode = comp.type == "D";
        for (const char* k : diode ? std::vector<const char*>{ "is", "cjo", "ibv" } : std::vector<const char*>{ "is", "ikf", "ikr", "ise", "isc", "itf", "irb", "cje", "cjc" })
            comp.set(k, comp.get(k) * area);
        for (const char* k : diode ? std::vector<const char*>{ "rs" } : std::vector<const char*>{ "rb", "rbm", "re", "rc" }) comp.set(k, comp.get(k) / area);
    }
}

bool spiceIdealDiode(const SpiceDeckBuilder::ModelDef& md, Component& comp) {
    const auto get = [&](const char* key, double other) {
        const auto it = md.params.find(key);
        return it == md.params.end() ? other : it->second;
    };
    bool ideal = false;
    for (const char* key : { "ron", "roff", "vfwd", "vrev" }) ideal = ideal || md.params.count(key) != 0;
    if (!ideal) return false;
    const double ron = std::max(get("ron", 1), 1e-6), soft = std::max(get("epsilon", 0), 1e-3), limit = get("ilimit", 0);
    const std::string v = "v(" + comp.nodes[0] + "," + comp.nodes[1] + ")";
    // how far x is above 0, with a corner `e` wide
    const auto ramp = [](const std::string& x, double e) { return "(0.5*(" + x + "+sqrt((" + x + ")^2+" + spiceFmt(e * e) + ")))"; };
    const auto limited = [](const std::string& i, double most) { return most > 0 ? spiceFmt(most) + "*tanh(" + i + "/" + spiceFmt(most) + ")" : i; };
    std::string e = v + "/" + spiceFmt(std::max(get("roff", 1 / 1e-12), ron)) + "+" + limited(ramp("(" + v + "-(" + spiceFmt(get("vfwd", 0)) + "))", soft) + "/" + spiceFmt(ron), limit);
    if (md.params.count("vrev")) {
        const double r = std::max(get("rrev", ron), 1e-6);
        e += "-(" + limited(ramp("(-" + v + "-" + spiceFmt(get("vrev", 0)) + ")", std::max(get("revepsilon", 0), 1e-3)) + "/" + spiceFmt(r), get("revilimit", 0)) + ")";
    }
    comp.type = "B";
    comp.params.clear();
    comp.set("output", 1);
    comp.expr = e;
    return true;
}

}  // namespace ohm
