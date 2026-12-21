// src/app/editor_makesheet.cpp - "Make a sheet of the selection": the selected parts move into a new sheet, a block takes
// their place.  Wherever a selected thing touched another one, a net label takes the place of the touch on both sides
// (the sheet's first of each net is its port, and the block's pin gets one too), so every connection stays.
#include "editor_internal.h"
#include "../core/sch_analysis.h"

#include <map>
#include <set>

namespace ohm {

using ed::onWire;

namespace {

/// A drawing's things that can touch: wires, and the pins of its parts.
struct Things {
    std::vector<Wire> wires;
    std::vector<Pt> pins;
    bool at(Pt q) const {
        for (const Wire& w : wires)
            if (onWire(q, w)) return true;
        return std::find(pins.begin(), pins.end(), q) != pins.end();
    }
    std::vector<Pt> ends() const {
        std::vector<Pt> out = pins;
        for (const Wire& w : wires) out.insert(out.end(), { w.a, w.b });
        return out;
    }
};

/// The net names a side's labels use; a bus label all of its nets.
std::set<std::string> namesOf(const std::vector<Part>& parts) {
    std::set<std::string> out;
    for (const Part& q : parts) {
        if (q.type != Part::Type::Label) continue;
        const std::vector<std::string> nets = busNets(q.comp.expr);
        if (nets.empty() && q.comp.expr != "0") out.insert(q.comp.expr);
        out.insert(nets.begin(), nets.end());
    }
    return out;
}

Part mark(Part::Type type, const std::string& net, Pt at, int rot, bool port) {
    Part q;
    q.type = type;
    q.pos = at;
    q.rot = type == Part::Type::Ground ? 0 : rot;
    if (type == Part::Type::Label) q.comp.expr = net;
    if (port) q.comp.type = "port";
    return q;
}

void add(Schematic& d, Part q) {
    q.comp.id = ed::nextFreeId(d, q.type, q.comp.type);
    d.parts.push_back(std::move(q));
}

}  // namespace

bool Editor::makeSheet(std::string& error) {
    Impl& I = *p;
    const Schematic before = I.doc;
    const size_t nParts = before.parts.size(), nWires = before.wires.size();
    std::vector<char> in(nParts, 0), wireIn(nWires, 0);
    for (const int i : I.selParts) in[static_cast<size_t>(i)] = 1;
    for (const int i : I.selWires) wireIn[static_cast<size_t>(i)] = 1;
    bool any = false;
    for (size_t i = 0; i < nParts; ++i) any = any || (in[i] && before.parts[i].type == Part::Type::Component);
    if (!any) {
        error = "Select the parts that make the sheet first";
        return false;
    }
    for (size_t i = 0; i < nParts; ++i)
        for (const std::string& r : before.parts[i].comp.refs)
            for (size_t k = 0; k < nParts; ++k)
                if (before.parts[k].comp.id == r && in[i] != in[k]) {
                    error = before.parts[i].comp.id + " names " + r + ": select both or neither";
                    return false;
                }
    // The wires that only lead from selected parts to selected parts come along.
    std::vector<size_t> run(nWires);
    for (size_t w = 0; w < nWires; ++w) run[w] = w;
    const auto root = [&](size_t w) {
        while (run[w] != w) w = run[w];
        return w;
    };
    for (size_t w = 0; w < nWires; ++w)
        for (size_t v = 0; v < nWires; ++v)
            if (onWire(before.wires[w].a, before.wires[v]) || onWire(before.wires[w].b, before.wires[v])) run[root(w)] = root(v);
    std::vector<char> inner(nWires, 0), outer(nWires, 0);
    for (size_t i = 0; i < nParts; ++i)
        for (const Pt pin : pinPositions(before.parts[i]))
            for (size_t w = 0; w < nWires; ++w)
                if (onWire(pin, before.wires[w])) (in[i] ? inner : outer)[root(w)] = 1;
    for (size_t w = 0; w < nWires; ++w)
        if (inner[root(w)] && !outer[root(w)]) wireIn[w] = 1;

    // The two sides, and the points where they touch.
    Sheet sheet;
    sheet.name = ed::freeSheetName(I.doc);
    Schematic rest = before;
    rest.parts.clear();
    rest.wires.clear();
    Things a, b;
    Box box{ 1e9, 1e9, -1e9, -1e9 };
    for (size_t i = 0; i < nParts; ++i) {
        const Part& q = before.parts[i];
        (in[i] ? sheet.parts : rest.parts).push_back(q);
        const std::vector<Pt> pins = pinPositions(q);
        Things& side = in[i] ? a : b;
        side.pins.insert(side.pins.end(), pins.begin(), pins.end());
        if (!in[i]) continue;
        const Box pb = partBox(q);
        box = { std::min(box.x0, pb.x0), std::min(box.y0, pb.y0), std::max(box.x1, pb.x1), std::max(box.y1, pb.y1) };
    }
    for (size_t w = 0; w < nWires; ++w) {
        (wireIn[w] ? sheet.wires : rest.wires).push_back(before.wires[w]);
        (wireIn[w] ? a : b).wires.push_back(before.wires[w]);
    }
    std::set<Pt> touch;
    for (const Pt q : a.ends())
        if (b.at(q)) touch.insert(q);
    for (const Pt q : b.ends())
        if (a.at(q)) touch.insert(q);
    const Pt mid{ static_cast<int>(std::lround((box.x0 + box.x1) / 2)), static_cast<int>(std::lround((box.y0 + box.y1) / 2)) };
    for (const Pt q : touch)
        for (const Wire& w : before.wires)
            if (w.bus && onWire(q, w)) {
                error = "A bus leads out of the selection: select all of its wires too, or none of what it joins";
                return false;
            }

    // The net at each touch, from the netlist of this drawing with a probe there.
    std::map<Pt, std::string> netAt;
    std::set<std::string> taken = namesOf(before.parts);
    const std::set<std::string> insideNames = namesOf(sheet.parts), outsideNames = namesOf(rest.parts);
    try {
        Schematic probe = before;
        ed::swapSheet(probe, I.cur(), "");   // its blocks may hold any sheet ...
        probe.parts = before.parts;          // ... but this drawing alone is read
        probe.wires = before.wires;
        Part g;
        g.type = Part::Type::Ground;
        g.comp.id = "~g";
        g.pos = { 900000, 900000 };
        probe.parts.push_back(g);
        int n = 0;
        for (const Pt q : touch) {
            Part pr;
            pr.type = Part::Type::Probe;
            pr.comp.id = "~" + std::to_string(n++);
            pr.pos = q;
            probe.parts.push_back(pr);
        }
        const Netlist net = buildNetlist(probe);
        std::map<std::string, std::string> nameOf;   // node -> the label it gets
        n = 0;
        for (const Pt q : touch) {
            const std::string node = net.probes.at("~" + std::to_string(n++));
            std::string& name = nameOf[node];
            if (name.empty()) {
                if (node == "0" || taken.count(node) != 0) name = node;
                for (int k = 1; name.empty(); ++k)
                    if (const std::string free = "NET" + std::to_string(k); taken.insert(free).second) name = free;
            }
            netAt[q] = name;
        }
    } catch (const CircuitError& e) {
        error = e.what();
        return false;
    }

    // Inside: the ports.  A label both sides use becomes one where it is, every other net one at its first touch.
    const auto outward = [&](Pt q) { return q.x < mid.x ? 2 : 0; };
    std::set<std::string> ports;
    for (Part& q : sheet.parts) {
        if (q.type != Part::Type::Label || q.comp.expr == "0" || ports.count(q.comp.expr) != 0) continue;
        bool crosses = isPort(q);
        std::vector<std::string> nets = busNets(q.comp.expr);
        if (nets.empty()) nets.push_back(q.comp.expr);
        for (const std::string& n : nets) crosses = crosses || outsideNames.count(n) != 0;
        for (const auto& [at, n] : netAt) crosses = crosses || n == q.comp.expr;
        if (!crosses) continue;
        q.comp.type = "port";
        q.rot = outward(q.pos);
        ports.insert(q.comp.expr);
    }
    Schematic inside;
    inside.parts = std::move(sheet.parts);
    for (const auto& [at, n] : netAt)
        if (n == "0") add(inside, mark(Part::Type::Ground, "", at, 0, false));
        else add(inside, mark(Part::Type::Label, n, at, outward(at), ports.insert(n).second));
    sheet.parts = std::move(inside.parts);

    // Outside: the labels, then the block where it touches nothing, as near as can be.
    for (const auto& [at, n] : netAt)
        if (n == "0") add(rest, mark(Part::Type::Ground, "", at, 0, false));
        else add(rest, mark(Part::Type::Label, n, at, outward(at) == 2 ? 0 : 2, false));
    rest.sheets.push_back(sheet);
    Part block;
    block.comp.type = "X";
    block.comp.model = "sheet";
    block.comp.subckt = sheet.name;
    block.comp.id = ed::nextFreeId(before, Part::Type::Component, "X");
    Schematic ready;
    ready.parts = { block };
    ready.sheets = { sheet };
    refreshBlocks(ready);
    block = ready.parts[0];
    const auto fits = [&](Pt at, bool roomy) {
        block.pos = at;
        for (const Pt pin : pinPositions(block))
            if (b.at(pin)) return false;
        if (!roomy) return true;
        const Box r = partBox(block);
        for (const Part& q : rest.parts) {
            const Box o = partBox(q);
            if (o.x0 < r.x1 && o.x1 > r.x0 && o.y0 < r.y1 && o.y1 > r.y0) return false;
        }
        for (const Wire& w : rest.wires)
            if (std::min(w.a.x, w.b.x) <= r.x1 && std::max(w.a.x, w.b.x) >= r.x0 && std::min(w.a.y, w.b.y) <= r.y1 && std::max(w.a.y, w.b.y) >= r.y0) return false;
        return true;
    };
    bool placed = false;
    for (const bool roomy : { true, false })
        for (int r = 0; r <= (roomy ? 16 : 80) && !placed; ++r)
            for (int dy = -r; dy <= r && !placed; ++dy)
                for (int dx = -r; dx <= r && !placed; dx += std::abs(dy) == r || r == 0 ? 1 : 2 * r) placed = fits({ mid.x + dx, mid.y + dy }, roomy);
    const std::vector<Pt> pins = pinPositions(block);
    for (size_t k = 0; k < pins.size(); ++k) {
        Part q = mark(Part::Type::Label, block.comp.nodes[k], pins[k], static_cast<int>(k) < block.left ? 2 : 0, false);
        add(rest, std::move(q));
    }
    const std::string id = block.comp.id;
    rest.parts.push_back(block);

    // What the analyses say about a part that moved.
    if (I.path.empty()) {
        std::set<std::string> moved;
        for (size_t i = 0; i < nParts; ++i)
            if (in[i]) moved.insert(before.parts[i].comp.id);
        for (Analysis& an : rest.analyses) {
            std::vector<OwnTolerance> own = ownTolerances(an.step.own);
            for (OwnTolerance& o : own)
                if (moved.count(o.part) != 0) o.part = id + "." + o.part;
            an.step.own = ownText(own);
            for (std::string* name : { &an.part, &an.source, &an.step.part, &an.output, &an.outputRef })
                if (moved.count(name->substr(0, name->find('.'))) != 0) *name = id + "." + *name;
        }
    }
    I.doc = std::move(rest);
    I.preEdit = before;
    I.selParts.assign(1, static_cast<int>(I.doc.parts.size()) - 1);
    I.selWires.clear();
    ++I.structureRev;
    I.pushUndo();
    return true;
}

}  // namespace ohm
