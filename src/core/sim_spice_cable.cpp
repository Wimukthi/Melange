// src/core/sim_spice_cable.cpp - the transmission lines of the SPICE reader: T, and O with its LTRA model.
#include "sim_spice.h"

#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace ohm {

/// T a+ a- b+ b- Z0=50 TD=10n | F=freq [NL=0.25], and O a+ a- b+ b- model, a line with losses.
void spiceCable(SpiceDeckBuilder& b, const std::vector<std::string>& tokens, int line) {
    const std::string& id = tokens[0];
    if (tokens.size() < 6) b.fail(line, id + (id[0] == 't' ? ": needs four nodes, Z0= and TD=" : ": needs four nodes and a model"));
    Component comp;
    comp.id = id;
    comp.type = "T";
    comp.nodes = { tokens[1], tokens[2], tokens[3], tokens[4] };
    if (id[0] == 'o') {
        const size_t index = b.addComponent(std::move(comp), line);
        b.pending.push_back({ index, 'o', tokens[5], line, {} });
        return;
    }
    double f = 0, nl = 0.25;
    bool delay = false;
    for (size_t k = 5; k < tokens.size(); ++k) {
        const size_t eq = tokens[k].find('=');
        const std::string key = tokens[k].substr(0, eq), value = eq == std::string::npos ? "" : tokens[k].substr(eq + 1);
        if (key == "z0" || key == "zo") comp.set("z0", b.number(value, line, id));
        else if (key == "td") comp.set("td", b.number(value, line, id)), delay = true;
        else if (key == "f") f = b.number(value, line, id);
        else if (key == "nl") nl = b.number(value, line, id);
        else if (key != "ic" && key != "rel" && key != "abs") b.fail(line, id + ": " + tokens[k] + " is not supported yet");
    }
    if (!delay && !(f > 0)) b.fail(line, id + ": needs its delay, TD= or F=");
    if (!delay) comp.set("td", nl / f);
    b.addComponent(std::move(comp), line);
}

void spiceLine(const SpiceDeckBuilder::Pending& pe, const SpiceDeckBuilder::ModelDef& md, Component& comp) {
    const std::string who = comp.id + ": the model " + pe.model;
    if (md.type != "ltra") SpiceDeckBuilder::fail(pe.line, who + " is not a transmission line");
    const auto get = [&](const char* key, double other) { const auto it = md.params.find(key); return it == md.params.end() ? other : it->second; };
    const double l = get("l", 0), c = get("c", 0), length = get("len", 1);
    if (!(l > 0) || !(c > 0)) SpiceDeckBuilder::fail(pe.line, who + " has no L or no C; a line of only R and C is not supported yet");
    if (get("g", 0) != 0) SpiceDeckBuilder::fail(pe.line, who + " has a conductance G, which is not supported yet");
    comp.set("z0", std::sqrt(l / c)).set("td", length * std::sqrt(l * c)).set("r", length * get("r", 0));
}

}  // namespace ohm
