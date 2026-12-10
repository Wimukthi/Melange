// src/app/layout_hover.cpp - the node of every wire, and what the status bar says about the thing under the mouse.
#include "render_internal.h"

#include "editor_internal.h"

#include <string>
#include <vector>

namespace ohm {

namespace {

/// UTF-16 to UTF-8.
std::string narrow(const std::wstring& s) {
    if (s.empty()) return {};
    const int n =
        WideCharToMultiByte(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(n), '\0');
    if (n > 0)
        WideCharToMultiByte(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), n, nullptr, nullptr);
    return out;
}

}  // namespace

std::vector<std::string> wireNodes(const Editor& e, const Engine& g) { return wireNodesOf(e.doc(), g.netlist()); }

std::vector<std::string> wireNodesOf(const Schematic& sch, const Netlist& net) {
    std::vector<std::string> node(sch.wires.size());
    // Every pin position with its node name.
    std::vector<std::pair<Pt, const std::string*>> pins;
    for (const Part& p : sch.parts) {
        auto it = net.pinNodes.find(p.comp.id);
        if (it == net.pinNodes.end()) continue;
        const std::vector<Pt> pp = pinPositions(p);
        for (size_t k = 0; k < pp.size() && k < it->second.size(); ++k) pins.emplace_back(pp[k], &it->second[k]);
    }
    for (size_t i = 0; i < sch.wires.size(); ++i) {
        for (const auto& pin : pins)
            if (ed::onWire(pin.first, sch.wires[i])) {
                node[i] = *pin.second;
                break;
            }
    }
    // A wire end that touches another wire connects, in both directions; until nothing changes.
    for (;;) {
        bool changed = false;
        for (size_t i = 0; i < sch.wires.size(); ++i) {
            if (!node[i].empty()) continue;
            for (size_t j = 0; j < sch.wires.size(); ++j) {
                if (i == j || node[j].empty()) continue;
                if (ed::onWire(sch.wires[i].a, sch.wires[j]) || ed::onWire(sch.wires[i].b, sch.wires[j]) ||
                    ed::onWire(sch.wires[j].a, sch.wires[i]) || ed::onWire(sch.wires[j].b, sch.wires[i])) {
                    node[i] = node[j];
                    changed = true;
                    break;
                }
            }
        }
        if (!changed) break;
    }
    return node;
}

std::string describeHover(const UiState& s, const Editor& e, const Engine& g) {
    if (s.mouseX < 0 || s.mouseY < 0) return "";
    const Hit h = e.hit(s.toGrid(s.mouseX, s.mouseY));
    if (h.type == Hit::Type::None) return "";
    if (h.type == Hit::Type::Wire) {
        const std::vector<std::string> nodes = wireNodes(e, g);
        if (h.index >= 0 && h.index < static_cast<int>(nodes.size()) && !nodes[static_cast<size_t>(h.index)].empty())
            return narrow(num(showV(g.nodeVoltage(nodes[static_cast<size_t>(h.index)])), "V"));
        return "Wire";
    }
    const std::vector<Part>& parts = e.doc().parts;
    if (h.index < 0 || h.index >= static_cast<int>(parts.size())) return "";
    const Part& p = parts[static_cast<size_t>(h.index)];
    std::wstring out = wide(p.comp.id);
    if (p.type == Part::Type::Component) {
        const std::wstring mv = mainValue(p.comp);
        if (!mv.empty()) out += L"   " + mv;
        out += L"   " + num(showA(g.current(p.comp.id)), "A");
        const std::vector<Pt> pins = pinPositions(p);
        if (pins.size() == 2)
            out += L"   " +
                   num(showV(g.pinVoltage(p.comp.id, 0) - g.pinVoltage(p.comp.id, 1)), "V");
    } else if (p.type == Part::Type::Probe) {
        const auto it = g.netlist().probes.find(p.comp.id);
        if (it != g.netlist().probes.end()) out += L"   " + num(showV(g.nodeVoltage(it->second)), "V");
    } else if (p.type == Part::Type::Label) {
        out += L"   net " + wide(p.comp.expr);
        const auto it = g.netlist().pinNodes.find(p.comp.id);
        if (it != g.netlist().pinNodes.end() && !it->second.empty()) out += L"   " + num(showV(g.nodeVoltage(it->second[0])), "V");
    } else if (p.type == Part::Type::Note) {
        out = L"Note";
    } else {
        out += L"   0 V";
    }
    return narrow(out);
}

}  // namespace ohm
