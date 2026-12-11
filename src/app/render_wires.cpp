// src/app/render_wires.cpp - the wires, the buses and the dots where they join.
#include "render_internal.h"

#include "editor_internal.h"

#include <algorithm>
#include <map>
#include <set>

namespace ohm {

void drawWires(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Editor& e, const Engine& g) {
    const Schematic& sch = e.doc();
    const bool running = g.running();
    const std::vector<std::string> nodes = running ? wireNodes(e, g) : std::vector<std::string>{};
    const double vmax = running ? circuitMaxVoltage(e, g) : 0.0;
    const std::vector<int>& selWires = e.selectedWires();

    // The wires, coloured by their voltage while the simulation runs.
    for (size_t i = 0; i < sch.wires.size(); ++i) {
        const Wire& w = sch.wires[i];
        const bool selected = std::binary_search(selWires.begin(), selWires.end(), static_cast<int>(i));
        uint32_t col = theme::kWireIdle;
        if (!selected && running && s.prefs.voltageColours != 0 && i < nodes.size() && !nodes[i].empty())
            col = theme::wireColor(g.nodeVoltage(nodes[i]), vmax);
        if (w.bus) col = theme::kBus;
        if (selected) col = theme::kAccent;
        rt.DrawLine({s.sx(w.a.x), s.sy(w.a.y)}, {s.sx(w.b.x), s.sy(w.b.y)}, sc.brush(rt, col),
                     static_cast<float>(s.prefs.wireWidth) * (selected ? 1.5f : 1.0f) * (w.bus ? 2.2f : 1.0f));
    }

    // The joints: three or more wire ends or pins at one point, or an end or a pin touching the
    // middle of a wire.  Never at a plain crossing.
    {
        std::map<Pt, int> count;
        for (const Wire& w : sch.wires) {
            if (w.bus) continue;
            ++count[w.a];
            ++count[w.b];
        }
        for (const Part& p : sch.parts)
            for (const Pt pin : pinPositions(p)) ++count[pin];
        std::set<Pt> dots;
        for (const auto& c : count)
            if (c.second >= 3) dots.insert(c.first);
        for (size_t v = 0; v < sch.wires.size(); ++v) {
            for (size_t u = 0; u < sch.wires.size(); ++u) {
                if (u == v || sch.wires[u].bus != sch.wires[v].bus) continue;   // a tap on a bus is no joint
                for (Pt end : {sch.wires[u].a, sch.wires[u].b})
                    if (ed::onWire(end, sch.wires[v]) && end != sch.wires[v].a && end != sch.wires[v].b)
                        dots.insert(end);
            }
            for (const Part& p : sch.parts)
                for (Pt pin : pinPositions(p))
                    if (!sch.wires[v].bus && ed::onWire(pin, sch.wires[v]) && pin != sch.wires[v].a && pin != sch.wires[v].b)
                        dots.insert(pin);
        }
        ID2D1SolidColorBrush* ink = sc.brush(rt, running ? theme::mix(theme::kWireZero, theme::kPart, 0.35)
                                                         : theme::kWireIdle);
        for (const Pt d : dots) {
            const float x = s.sx(d.x), y = s.sy(d.y);
            rt.FillEllipse(D2D1::Ellipse({x, y}, 3.0f, 3.0f), ink);
        }
    }
}

}  // namespace ohm
