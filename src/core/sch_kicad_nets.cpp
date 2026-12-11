// src/core/sch_kicad_nets.cpp - the nets of an imported drawing: their names, and whether they came out right; and the
// time base.  See sch_kicad.h.
#include "sch_kicad.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>

namespace ohm::kicad {

/// A name a Melange label may have for every net, no two the same.
std::vector<std::string> labelNames(const Design& d) {
    std::vector<std::string> out;
    std::set<std::string> taken;
    int n = 0;
    for (const Net& net : d.nets) {
        std::string name;
        for (char c : net.names.empty() ? std::string() : net.names[0]) {
            if (std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '+' || c == '-') name += c;
            else if (c != '~' && c != '{' && c != '}') name += '_';
        }
        if (name.size() > 34) name.resize(34);
        if (name.empty() || (name == "0" && !net.ground)) name = "n" + std::to_string(++n);
        if (net.ground) name = "0";
        std::string unique = name;
        const auto key = [](std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; };
        for (int k = 2; !taken.insert(key(unique)).second; ++k) unique = name + "_" + std::to_string(k);
        out.push_back(unique);
    }
    return out;
}

/// The nets of the drawing that are not those of the design.
std::set<int> wrongNets(const Schematic& s, const Parts& p, const Design& d) {
    Schematic t = s;
    Part ground;   // a net list needs one
    ground.type = Part::Type::Ground;
    ground.comp.id = "GND0";
    ground.pos = { -100000, -100000 };
    t.parts.push_back(ground);
    const Netlist n = buildNetlist(t);
    std::map<int, std::string> nodeOf;
    std::map<std::string, std::set<int>> netsOf;
    std::set<int> wrong;
    for (const Placed& pl : p.placed) {
        if (pl.pins.empty()) continue;   // a coupling
        const std::vector<std::string>& nodes = n.pinNodes.at(pl.comp.id);
        for (size_t k = 0; k < pl.pins.size(); ++k) {
            const int net = pl.pins[k].net;
            if (net < 0) continue;
            const auto [it, fresh] = nodeOf.try_emplace(net, nodes[k]);
            if (!fresh && it->second != nodes[k]) wrong.insert(net);
            netsOf[nodes[k]].insert(net);
        }
    }
    for (const auto& [node, nets] : netsOf) {
        if (nets.size() > 1) wrong.insert(nets.begin(), nets.end());
        if (node == "0" && !d.nets[static_cast<size_t>(*nets.begin())].ground) wrong.insert(nets.begin(), nets.end());
    }
    for (const auto& [net, node] : nodeOf)
        if (d.nets[static_cast<size_t>(net)].ground && node != "0") wrong.insert(net);
    return wrong;
}

namespace {

/// The next of 1 2 5 10 20 ... at or below v.
double oneTwoFive(double v) {
    const double p = std::pow(10.0, std::floor(std::log10(v)));
    const double m = v / p;
    return p * (m >= 5 ? 5 : m >= 2 ? 2 : 1);
}

}  // namespace

/// "a, b, c and 4 more".
std::string listed(const std::vector<std::string>& all, size_t most) {
    std::string out;
    for (size_t k = 0; k < all.size() && k < most; ++k) out += (k ? ", " : "") + all[k];
    if (all.size() > most) out += " and " + std::to_string(all.size() - most) + " more";
    return out;
}

void timeBase(Schematic& s, const Parts& p) {
    double tone = 0;   // the slowest sine; a run of hundreds of its periods is no time base
    for (const Placed& pl : p.placed)
        if ((pl.comp.type == "V" || pl.comp.type == "I") && pl.comp.get("wave") == static_cast<double>(Wave::Type::Sine) && pl.comp.get("freq") > 0)
            tone = tone == 0 ? pl.comp.get("freq") : std::min(tone, pl.comp.get("freq"));
    for (const Analysis& a : s.analyses)
        if (a.type == Analysis::Type::Tran && a.tstop > 0 && a.tstop * tone < 100) {
            s.secondsPerDiv = std::clamp(oneTwoFive(a.tstop / 8), 1e-9, 1.0);
            s.dt = s.secondsPerDiv / 500;
            return;
        }
    // Two periods or so of the slowest source on ten divisions.
    double slowest = 0;
    for (const Placed& pl : p.placed) {
        if (pl.comp.type != "V" && pl.comp.type != "I") continue;
        const double wave = pl.comp.get("wave"), per = pl.comp.get("per");
        const double f = wave >= 1 && wave <= 3 ? pl.comp.get("freq") : wave == 4 && per > 0 ? 1 / per : 0;
        if (f > 0 && (slowest == 0 || f < slowest)) slowest = f;
    }
    if (slowest > 0) {
        s.secondsPerDiv = std::clamp(oneTwoFive(0.35 / slowest), 1e-9, 1.0);
        s.dt = s.secondsPerDiv / 500;
    }
}

}  // namespace ohm::kicad
