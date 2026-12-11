// src/app/layout_hover.cpp - the node of every wire, and what the status bar says about the thing under the mouse.
#include "render_internal.h"

#include "editor_internal.h"

#include <algorithm>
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
        if (sch.wires[i].bus) continue;   // a bus has no single node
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
                if (i == j || node[j].empty() || sch.wires[i].bus) continue;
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

void fitView(UiState& s, const Editor& e, const Engine& g) {
    const UiLayout l = layoutUi(s, e, g);
    const Rc& c = l.canvas;
    double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
    bool any = false;
    const auto expand = [&](double px, double py) {
        x0 = std::min(x0, px);
        y0 = std::min(y0, py);
        x1 = std::max(x1, px);
        y1 = std::max(y1, py);
        any = true;
    };
    for (const Part& p : e.doc().parts) {
        const Box b = partBox(p);
        expand(b.x0, b.y0);
        expand(b.x1, b.y1);
    }
    for (const Wire& w : e.doc().wires) {
        expand(w.a.x, w.a.y);
        expand(w.b.x, w.b.y);
    }
    if (!any) {
        s.zoom = 18;
        s.originX = c.x0 + c.w() / 2;
        s.originY = c.y0 + c.h() / 2;
        return;
    }
    x0 -= 2;
    y0 -= 2;
    x1 += 2;
    y1 += 2;  // a margin of two grid units
    const double bw = std::max(x1 - x0, 8.0), bh = std::max(y1 - y0, 8.0);
    const double z = std::min(static_cast<double>(c.w()) / bw, static_cast<double>(c.h()) / bh);
    s.zoom = std::clamp(z, 4.0, 80.0);
    s.originX = static_cast<float>(c.x0 + c.w() / 2 - (x0 + x1) / 2 * s.zoom);
    s.originY = static_cast<float>(c.y0 + c.h() / 2 - (y0 + y1) / 2 * s.zoom);
}

std::string describeHover(const UiState& s, const Editor& e, const Engine& g) {
    if (s.mouseX < 0 || s.mouseY < 0) return "";
    const Hit h = e.hit(s.toGrid(s.mouseX, s.mouseY));
    if (h.type == Hit::Type::None) return "";
    if (h.type == Hit::Type::Wire) {
        const std::vector<std::string> nodes = wireNodes(e, g);
        if (h.index >= 0 && h.index < static_cast<int>(nodes.size()) && !nodes[static_cast<size_t>(h.index)].empty())
            return narrow(num(showV(g.nodeVoltage(nodes[static_cast<size_t>(h.index)])), "V"));
        return e.doc().wires[static_cast<size_t>(h.index)].bus ? "Bus" : "Wire";
    }
    const std::vector<Part>& parts = e.doc().parts;
    if (h.index < 0 || h.index >= static_cast<int>(parts.size())) return "";
    const Part& p = parts[static_cast<size_t>(h.index)];
    std::wstring out = wide(p.comp.id);
    if (p.type == Part::Type::Component) {
        if (isBlock(p)) return narrow(out) + "   sheet " + p.comp.subckt + " (double-click to open it)";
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
