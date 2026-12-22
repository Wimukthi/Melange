// src/core/sch_kicad_extra.cpp - the import's placing of one part, and the sources and probes it adds, see sch_kicad.h.
#include "sch_kicad.h"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cstdlib>
#include <set>

namespace ohm::kicad {

void dress(Part& q, const std::vector<Subcircuit>& subckts) {
    for (const Subcircuit& def : subckts)
        if (q.comp.type == "X" && def.name == q.comp.subckt) {
            q.drawing = drawingOf(def);
            if (!isAmp(q.comp)) q.left = drawnLeft(def);
        }
}

int outward(const Part& q, size_t k, Pt o) {
    if (k < q.drawing.pins.size()) {
        const char side = q.drawing.pins[k].side;
        int way = side == 'R' ? 0 : side == 'B' ? 1 : side == 'L' ? 2 : 3;
        if ((q.rot & 4) != 0 && way % 2 == 0) way = 2 - way;
        return (way + q.rot) & 3;
    }
    const bool across = q.comp.type == "X" ? std::abs(o.x) >= 3 : std::abs(o.x) >= std::abs(o.y);
    return across ? (o.x > 0 ? 0 : 2) : (o.y > 0 ? 1 : 3);
}

/// Where and how to put a part so that its pins are as near as can be to where KiCad has them.
void fit(Part& q, const std::vector<Pt>& want, const std::vector<char>& known, Pt fallback) {
    long best = LONG_MAX;
    Part result = q;
    for (int rot = 0; rot < 8; ++rot) {
        Part t = q;
        t.rot = rot;
        t.pos = { 0, 0 };
        const std::vector<Pt> pins = pinPositions(t);
        std::vector<int> xs, ys;
        for (size_t k = 0; k < pins.size(); ++k)
            if (known[k]) xs.push_back(want[k].x - pins[k].x), ys.push_back(want[k].y - pins[k].y);
        if (xs.empty()) {
            q.pos = fallback;
            return;
        }
        std::set<int> cx(xs.begin(), xs.end()), cy(ys.begin(), ys.end());
        const auto middle = [](const std::vector<int>& v) { const auto [a, b] = std::minmax_element(v.begin(), v.end()); return (*a + *b) / 2; };
        cx.insert(middle(xs));
        cy.insert(middle(ys));
        for (const int x : cx)
            for (const int y : cy) {
                long cost = rot >= 4 ? 1 : 0;
                for (size_t k = 0; k < pins.size(); ++k) {
                    if (!known[k]) continue;
                    const int dx = want[k].x - pins[k].x - x, dy = want[k].y - pins[k].y - y;
                    cost += 2 * (std::abs(dx) + std::abs(dy)) + (dx != 0 && dy != 0 ? 8 : 0);
                    const int way = outward(t, k, pins[k]);   // a wire that would run back over the part
                    const int along = way == 0 ? dx : way == 2 ? -dx : way == 1 ? dy : -dy;
                    if (along < 0) cost += 12;
                }
                if (cost < best) {
                    best = cost;
                    result = t;
                    result.pos = { x, y };
                }
            }
    }
    q = result;
}

/// Sources for the supplies that the board gets from outside: "+5V" with no source on it.
void supplies(Schematic& s, const Design& d, const Parts& p, const std::vector<std::string>& names, std::vector<std::string>& notes) {
    std::set<int> fed;
    for (const Placed& pl : p.placed)
        for (size_t k = 0; k < pl.pins.size(); ++k) {
            const bool out = pl.comp.type == "X" && k < pl.comp.nodes.size() && (pl.comp.nodes[k] == "vout" || pl.comp.nodes[k] == "plus");
            if (pl.comp.type == "V" || out) fed.insert(pl.pins[k].net);
        }
    std::set<int> used;
    for (const Placed& pl : p.placed)
        for (const Placed::Use& u : pl.pins) used.insert(u.net);
    int x0 = INT_MAX, y1 = INT_MIN;
    for (const Part& q : s.parts) x0 = std::min(x0, q.pos.x), y1 = std::max(y1, q.pos.y);
    std::string made;
    int count = 0;
    for (size_t k = 0; k < d.nets.size(); ++k) {
        double volts = 0;
        bool rail = false;
        for (const std::string& n : d.nets[k].names) rail = rail || railVoltage(n, volts);
        if (!rail || d.nets[k].ground || volts == 0 || fed.count(static_cast<int>(k)) != 0 || used.count(static_cast<int>(k)) == 0) continue;
        const Pt at{ x0 + 2 + 8 * count, y1 + 10 };
        Part v;
        v.comp.type = "V";
        v.comp.id = "VSUP" + std::to_string(++count);
        v.comp.nodes = findType("V")->pins;
        v.comp.set("offset", volts);
        v.pos = at;
        v.rot = 1;
        Part l;
        l.type = Part::Type::Label;
        l.comp.id = "LBLS" + std::to_string(count);
        l.comp.expr = names[k];
        l.pos = { at.x, at.y - 2 };
        l.rot = 3;
        Part g;
        g.type = Part::Type::Ground;
        g.comp.id = "GNDS" + std::to_string(count);
        g.pos = { at.x, at.y + 2 };
        s.parts.push_back(v);
        s.parts.push_back(l);
        s.parts.push_back(g);
        made += (made.empty() ? "" : ", ") + names[k];
    }
    if (!made.empty()) notes.push_back("A source was added for each supply without one: " + made);
}

void ownIds(Schematic& s) {
    std::set<std::string> taken;
    for (const Part& q : s.parts)
        if (q.type == Part::Type::Component) taken.insert(q.comp.id);
    for (Part& q : s.parts)
        if (q.type != Part::Type::Component)
            while (!taken.insert(q.comp.id).second) q.comp.id += "_";
}

/// The probes a person would set: on the nets called in and out.
void probes(Schematic& s, bool always) {
    std::set<int> done;
    int count = 0;
    for (const Part& q : std::vector<Part>(s.parts)) {
        if (q.type != Part::Type::Label || count >= 4) continue;
        std::string n;
        for (char c : q.comp.expr) n += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (n != "in" && n != "out" && n != "vin" && n != "vout" && n != "input" && n != "output" && n.rfind("out_", 0) != 0) continue;
        bool twice = false;
        for (const Part& o : s.parts) twice = twice || (o.type == Part::Type::Probe && o.comp.expr == n);
        if (twice) continue;
        Part p;
        p.type = Part::Type::Probe;
        p.comp.id = "P" + std::to_string(++count);
        p.comp.expr = n;
        p.pos = q.pos;
        s.parts.push_back(std::move(p));
    }
    const auto put = [&](Pt at) {
        Part p;
        p.type = Part::Type::Probe;
        p.comp.id = "P" + std::to_string(++count);
        p.pos = at;
        s.parts.push_back(std::move(p));
    };
    if (always && count == 0)
        for (const Part& q : s.parts)
            if (q.type == Part::Type::Component && q.comp.type == "V" && q.comp.get("wave") != 0) {
                put(pinPositions(q)[0]);
                break;
            }
    if (always && count < 2) {   // the last op-amp's output, or else the resistor to ground furthest right
        const Part* best = nullptr;
        size_t pin = 0;
        for (const Part& q : s.parts)
            if ((isAmp(q.comp) || q.comp.type == "OpAmp") && (best == nullptr || q.pos.x > best->pos.x)) best = &q, pin = isAmp(q.comp) ? 4 : 0;
        bool ground = false;
        for (const Part& q : s.parts) ground = ground || q.type == Part::Type::Ground;
        if (best == nullptr && ground) {
            const Netlist n = buildNetlist(s);
            for (const Part& q : s.parts) {
                if (q.type != Part::Type::Component || q.comp.type != "R" || (best != nullptr && q.pos.x <= best->pos.x)) continue;
                const std::vector<std::string>& at = n.pinNodes.at(q.comp.id);
                if ((at[0] == "0") == (at[1] == "0")) continue;
                best = &q;
                pin = at[0] == "0" ? 1 : 0;
            }
        }
        if (best != nullptr) put(pinPositions(*best)[pin]);
    }
    for (Part& q : s.parts)
        if (q.type == Part::Type::Probe) q.comp.expr.clear();
}

}  // namespace ohm::kicad
