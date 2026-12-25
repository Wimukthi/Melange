// src/core/sim_spice_after.cpp - the last steps of a deck (SpiceDeckBuilder::finish): currents in expressions, the area of
// a diode or transistor, LTspice's ideal diode; the logic blocks of library chips.  See sim_spice.h.
#include "sim_spice.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace ohm {

size_t spiceLogicWord(const std::vector<std::string>& tokens, std::string* type) {
    static const std::pair<const char*, const char*> own[] = { { "logic", "Logic" }, { "gate", "Gate" }, { "inverter", "Inverter" }, { "dff", "DFF" }, { "jkff", "JKFF" }, { "clock", "Clock" }, { "pwm", "PWM" }, { "mcu", "MCU" }, { "micro", "Micro" } };
    size_t k = tokens.size();
    while (k > 1 && tokens[k - 1].find('=') != std::string::npos) --k;
    for (const auto& [word, name] : own)
        if (k > 2 && tokens[k - 1] == word) {
            if (type != nullptr) *type = name;
            return k - 1;
        }
    return tokens.size();
}

/// U name nodes... logic program=#k [high= delay= ...]: a logic block of a library chip (sim_spice_subckt.cpp gives it its
/// program).
void spiceLogicElement(SpiceDeckBuilder& b, const std::vector<std::string>& tokens, int line) {
    const std::string id = tokens[0];
    Component comp;
    const size_t k = spiceLogicWord(tokens, &comp.type);
    if (k >= tokens.size()) b.fail(line, id + ": a U line is a logic block of a subcircuit: U name nodes... logic outputs=N code=NAME");
    comp.id = id;
    comp.nodes.assign(tokens.begin() + 1, tokens.begin() + static_cast<long long>(k));
    for (size_t j = k + 1; j < tokens.size(); ++j) {
        const size_t eq = tokens[j].find('=');
        if (eq == std::string::npos) b.fail(line, id + ": " + tokens[j] + " is not name=value");
        const std::string key = tokens[j].substr(0, eq), value = tokens[j].substr(eq + 1);
        if (key == "program" && value.size() > 1 && value[0] == '#') {
            const size_t n = static_cast<size_t>(std::atoi(value.c_str() + 1));
            if (n >= b.programs.size()) b.fail(line, id + ": its program is missing");
            comp.expr = b.programs[n];
        } else {
            comp.set(key, b.number(value, line, id));
        }
    }
    if (comp.expr.empty() && (comp.type == "Logic" || comp.type == "MCU" || comp.type == "Micro")) b.fail(line, id + ": a logic block is only read inside a subcircuit, with its .code");
    b.addComponent(std::move(comp), line);
}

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
