// src/core/sch_hints_circuit.cpp - sch_hints_circuit.h: reads the drawing.
#include "sch_hints_circuit.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace ohm::hints {

namespace {

constexpr double kNone = std::numeric_limits<double>::quiet_NaN();

/// The voltage of a diode at a current, from its model.
double forward(const Component& c, double amps) {
    return c.get("n") * 0.025852 * std::log(amps / c.get("is") + 1) + (findType(c.type) != nullptr ? c.get("rs") : 0) * amps;
}

}  // namespace

double ownValue(const Component& c, const std::string& name) {
    try {
        if ((c.type == "V" || c.type == "I") && (name == "dc" || name == "high" || name == "low")) {
            const Wave w = c.wave();
            double hi = w.offset, lo = w.offset;
            switch (w.type) {
                case Wave::Type::DC: break;
                case Wave::Type::Pulse: hi = std::max(w.v1, w.v2), lo = std::min(w.v1, w.v2); break;
                case Wave::Type::Pwl:
                    if (!w.points.empty()) hi = lo = w.points[0].second;
                    for (const auto& [t, v] : w.points) hi = std::max(hi, v), lo = std::min(lo, v);
                    break;
                default: hi = w.offset + std::abs(w.amplitude), lo = w.offset - std::abs(w.amplitude); break;
            }
            return name == "high" ? hi : name == "low" ? lo : w.type == Wave::Type::DC ? w.offset : kNone;
        }
        if (c.type == "D" && name == "vf") return forward(c, 0.01);
        return c.get(name);
    } catch (const CircuitError&) {
        return kNone;
    }
}

Circuit::Circuit(const Library& lib, const Schematic& whole, const std::string& prefix) : s(whole) {
    s.real = false;   // as drawn: Real mode builds parts out of several
    for (const Part& p : s.parts) grounds += p.type == Part::Type::Ground || (p.type == Part::Type::Label && p.comp.expr == "0");
    for (const Sheet& q : s.sheets)
        for (const Part& p : q.parts) grounds += p.type == Part::Type::Ground;
    if (grounds == 0) {   // a ground on its own: the drawing can be read all the same
        Part g;
        g.type = Part::Type::Ground;
        g.comp.id = "GND?";
        g.pos = { -999999, -999999 };
        s.parts.push_back(g);
    }
    refreshBlocks(s);
    const Netlist net = buildNetlist(s);
    const Netlist view = sheetView(net, prefix);
    for (const Component& c : net.circuit.components) {
        for (const std::string& n : c.nodes) ++pins[n];
        if (c.type == "V" && c.wave().type == Wave::Type::DC) supply = std::max(supply, std::abs(c.wave().offset));
    }
    voltages(net.circuit.components);
    const std::vector<Part>* parts = &s.parts;
    for (std::string rest = prefix; !rest.empty();) {   // "X1.X2."
        const std::string id = rest.substr(0, rest.find('.'));
        rest.erase(0, id.size() + 1);
        const auto b = std::find_if(parts->begin(), parts->end(), [&](const Part& p) { return p.comp.id == id && isBlock(p); });
        const Sheet* sheet = b == parts->end() ? nullptr : findSheet(s, b->comp.subckt);
        if (sheet == nullptr) return;
        parts = &sheet->parts;
    }
    for (const Part& p : *parts) {
        if (p.type != Part::Type::Component || isBlock(p)) continue;
        const auto at = view.pinNodes.find(p.comp.id);
        if (at == view.pinNodes.end()) continue;
        placed.push_back({ &p, at->second, p.comp.model.empty() && p.comp.subckt.empty() ? "" : lib.note(p.comp.type == "X" ? p.comp.subckt : p.comp.model) });
    }
    for (size_t i = 0; i < placed.size(); ++i)
        for (const std::string& n : placed[i].nodes) {
            std::vector<int>& on = onNet[n];
            if (on.empty() || on.back() != static_cast<int>(i)) on.push_back(static_cast<int>(i));
        }
}

std::string Circuit::nodeOf(const std::string& part, int pin) const {
    for (const Placed& p : placed)
        if (p.part->comp.id == part) return pin < 0 || pin >= static_cast<int>(p.nodes.size()) ? "" : p.nodes[static_cast<size_t>(pin)];
    return {};
}

/// The nets with a known steady voltage: ground, and what batteries make of it.
void Circuit::voltages(const std::vector<Component>& parts) {
    volts["0"] = 0;
    for (int round = 0; round < 20; ++round) {
        bool more = false;
        for (const Component& c : parts) {
            if (c.type != "V" || c.nodes.size() != 2) continue;
            const Wave w = c.wave();
            const auto a = volts.find(c.nodes[0]), b = volts.find(c.nodes[1]);
            if ((a == volts.end()) == (b == volts.end())) continue;
            const std::string& other = a == volts.end() ? c.nodes[0] : c.nodes[1];
            if (w.type != Wave::Type::DC) signals.insert(other);
            else volts[other] = a == volts.end() ? b->second + w.offset : a->second - w.offset, more = true;
        }
        if (!more) break;
    }
}

}  // namespace ohm::hints
