// src/app/editor_edit.cpp - place, wires, delete, move, rotate, copy and paste.
#include "editor_internal.h"
#include "../core/sch_code.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <map>
#include <utility>
#include <vector>

namespace ohm {

using ed::addPt;
using ed::onWire;
using ed::straightWire;
using ed::subPt;
using ed::turn;

namespace {

/// True when q lies strictly between the ends of the straight segment s..t.
bool strictlyInside(Pt q, Pt s, Pt t) {
    if (q == s || q == t) return false;
    if (s.y == t.y) return q.y == s.y && q.x > std::min(s.x, t.x) && q.x < std::max(s.x, t.x);
    if (s.x == t.x) return q.x == s.x && q.y > std::min(s.y, t.y) && q.y < std::max(s.y, t.y);
    return false;
}

/// The interior corners of a route from a to b that joins no wires that were not joined: no
/// corner may sit on another wire or a pin, and no segment may pass through another wire's end
/// or a pin strictly between its own ends.  When both plain corners would join, the route goes
/// round by one more grid unit past b.  `context` holds every other wire of the final document.
/// The caller emits the straight segments a-corner-..-corner-b; when nothing fits, the first
/// plain corner comes back, which still keeps every segment straight.
std::vector<Pt> routeCorners(Pt a, Pt b, const std::vector<Wire>& context, const std::vector<Pt>& pins) {
    auto vertexFree = [&](Pt c) {
        for (const Wire& w : context)
            if (onWire(c, w)) return false;
        for (const Pt q : pins)
            if (q == c) return false;
        return true;
    };
    auto segmentFree = [&](Pt s, Pt t) {
        for (const Wire& w : context)
            if (strictlyInside(w.a, s, t) || strictlyInside(w.b, s, t)) return false;
        for (const Pt q : pins)
            if (strictlyInside(q, s, t)) return false;
        return true;
    };
    auto pathGood = [&](const std::vector<Pt>& path) {
        for (size_t i = 1; i + 1 < path.size(); ++i)
            if (!vertexFree(path[i])) return false;
        for (size_t i = 0; i + 1 < path.size(); ++i)
            if (!segmentFree(path[i], path[i + 1])) return false;
        return true;
    };
    const Pt c1{b.x, a.y}, c2{a.x, b.y};
    if (pathGood({a, c1, b})) return {c1};
    if (pathGood({a, c2, b})) return {c2};
    const int sx = b.x >= a.x ? 1 : -1;
    for (const int dir : {sx, -sx}) {
        const std::vector<Pt> path{{a, {b.x + dir, a.y}, {b.x + dir, b.y}, b}};
        if (pathGood(path)) return {path[1], path[2]};
    }
    const int sy = b.y >= a.y ? 1 : -1;
    for (const int dir : {sy, -sy}) {
        const std::vector<Pt> path{{a, {a.x, b.y + dir}, {b.x, b.y + dir}, b}};
        if (pathGood(path)) return {path[1], path[2]};
    }
    return {c1};
}

}  // namespace

int Editor::place(Part::Type type, const std::string& typeName, Pt at, int rot, const std::string& model) {
    Impl& I = *p;
    I.preEdit = I.doc;
    Part part;
    part.type = type;
    part.pos = at;
    part.rot = type == Part::Type::Component ? rot & 7 : rot & 3;
    if (type == Part::Type::Component) {
        part.comp.type = typeName;
        // Every parameter of the type, with its default; a V or an I becomes a 1 V sine.  The
        // simulator's own validator accepts every one of these.
        if (const TypeInfo* ti = findType(typeName)) {
            for (const ParamDef& pd : ti->params)
                if (!pd.advanced) part.comp.params[pd.name] = pd.def;   // an advanced parameter keeps its default unstored
            if (typeName == "F" || typeName == "H") part.comp.refs = {"V1"};   // to be named by the person; a start that loads
            if (typeName == "K") part.comp.refs = {"L1", "L2"};
            if (typeName == "B") part.comp.expr = "1";
            if (typeName == "Laplace") part.comp.expr = "1/(1+s*1m)";
            if (typeName == "X" && model.rfind("sheet:", 0) == 0) {
                std::string name = model.substr(6);
                if (name.empty()) {
                    name = ed::freeSheetName(I.doc);
                    I.doc.sheets.push_back({ name, {}, {} });
                } else if (!I.cur().empty() && sheetHolds(whole(), name, I.cur())) {
                    return -1;   // it would hold itself
                }
                const Part ghost = blockGhost(name);
                part.comp.subckt = name;
                part.comp.model = "sheet";
                part.comp.nodes = ghost.comp.nodes;
                part.left = ghost.left;
            } else if (typeName == "X") {   // an op-amp, or the library's first definition; another one is picked in its Model field
                if (I.lib.subckts.empty()) return -1;
                const Subcircuit* named = I.lib.subckt(model.empty() ? "TL072" : model);
                const Subcircuit& s = named != nullptr ? *named : I.lib.subckts.front();
                ed::bringSubckt(I.doc, s);
                part.comp.subckt = subcktTitle(s);
                part.comp.nodes = s.pins;
                part.left = drawnLeft(s);
                part.drawing = drawingOf(s);
                part.comp.expr = starterProgram(s);   // a microcontroller blinks at once
                if (drawnAsAmp(s)) part.comp.model = "opamp";
            }
            if (typeName == "V" || typeName == "I") {
                part.comp.params["wave"] = static_cast<double>(Wave::Type::Sine);
                part.comp.params["amplitude"] = 1;
            }
        }
    }
    if (const LibraryModel* m = type != Part::Type::Component || model.empty() || typeName == "X" ? nullptr : I.lib.model(model);
        m != nullptr && ed::modelFits(part.comp, *m))
        applyModel(part.comp, *m);
    const bool port = type == Part::Type::Label && model == "port";
    if (port) part.comp.type = "port";
    if (type == Part::Type::Label) part.comp.expr = ed::freeNetName(I.doc, port ? "IO" : "NET");
    if (type == Part::Type::Note) part.comp.expr = "Text";
    if (type == Part::Type::Probe) part.comp.model = model;   // a current probe: the part it measures
    if (type == Part::Type::Note) part.rot = 0;   // never turned
    if (type == Part::Type::Label) part.rot = ed::labelDirection(I.doc, at, part.rot);
    part.comp.id = ed::nextFreeId(I.doc, type, part.comp.type);
    I.doc.parts.push_back(std::move(part));
    I.selParts.assign(1, static_cast<int>(I.doc.parts.size()) - 1);
    I.selWires.clear();
    ++I.structureRev;
    I.pushUndo();
    return static_cast<int>(I.doc.parts.size()) - 1;
}

void Editor::addWire(Pt a, Pt b, bool horizontalFirst, bool bus) {
    if (a == b) return;  // nothing happened: no undo step
    Impl& I = *p;
    I.preEdit = I.doc;
    if (straightWire(a, b)) {
        I.doc.wires.push_back({a, b, bus});
    } else {
        const Pt corner = horizontalFirst ? Pt{b.x, a.y} : Pt{a.x, b.y};
        I.doc.wires.push_back({a, corner, bus});
        I.doc.wires.push_back({corner, b, bus});
    }
    ++I.structureRev;
    I.pushUndo();
}

void Editor::deleteSelection() {
    Impl& I = *p;
    if (I.selParts.empty() && I.selWires.empty()) return;
    I.preEdit = I.doc;
    // Only what is selected goes; wires of a deleted part stay, so that another part can take its place.
    std::vector<char> gone(I.doc.parts.size(), 0);
    for (const int i : I.selParts) gone[i] = 1;
    std::vector<Wire> wires;
    for (size_t w = 0; w < I.doc.wires.size(); ++w)
        if (!I.isSelectedWire(static_cast<int>(w))) wires.push_back(I.doc.wires[w]);
    std::vector<Part> parts;
    for (size_t i = 0; i < I.doc.parts.size(); ++i)
        if (!gone[i]) parts.push_back(std::move(I.doc.parts[i]));
    I.doc.parts = std::move(parts);
    I.doc.wires = std::move(wires);
    I.selParts.clear();
    I.selWires.clear();
    ++I.structureRev;
    I.pushUndo();
}

void Editor::rotateSelection() {
    Impl& I = *p;
    if (I.selParts.empty() && I.selWires.empty()) return;
    I.preEdit = I.doc;
    if (I.selParts.size() == 1 && I.selWires.empty()) {
        // One part turns about its own centre; its attached wires stay where they are.
        Part& q = I.doc.parts[I.selParts[0]];
        if (q.type == Part::Type::Note) return;   // never turned: nothing to do
        q.rot = (q.rot & 4) | ((q.rot + 1) & 3);
    } else {
        // The selection turns about the centre of its extent, rounded to the grid.
        int x0 = INT_MAX, y0 = INT_MAX, x1 = INT_MIN, y1 = INT_MIN;
        const auto include = [&](Pt q) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); y0 = std::min(y0, q.y); y1 = std::max(y1, q.y); };
        for (const int i : I.selParts) include(I.doc.parts[i].pos);
        for (const int i : I.selWires) { include(I.doc.wires[i].a); include(I.doc.wires[i].b); }
        const Pt c{x0 + (x1 - x0) / 2, y0 + (y1 - y0) / 2};
        const auto turned = [&](Pt q) { return addPt(c, turn(subPt(q, c))); };
        for (const int i : I.selParts) {
            I.doc.parts[i].pos = turned(I.doc.parts[i].pos);
            const Part::Type t = I.doc.parts[i].type;
            if (t != Part::Type::Note) I.doc.parts[i].rot = (I.doc.parts[i].rot & 4) | ((I.doc.parts[i].rot + 1) & 3);
        }
        for (const int i : I.selWires) I.doc.wires[i] = {turned(I.doc.wires[i].a), turned(I.doc.wires[i].b), I.doc.wires[i].bus};
    }
    ++I.structureRev;
    I.pushUndo();
}

void Editor::beginMove() {
    Impl& I = *p;
    I.moveBase = I.doc;
    I.moveWires = I.selWires;
    I.moveOffset = {0, 0};
    I.inMove = true;
}

void Editor::moveBy(int dx, int dy) {
    Impl& I = *p;
    if (!I.inMove) return;
    I.moveOffset = {dx, dy};
    // Everything is rebuilt from the document of beginMove, so errors never add up.
    I.doc = I.moveBase;
    I.selWires = I.moveWires;
    const Pt off = I.moveOffset;
    if (off.x == 0 && off.y == 0) return;
    std::vector<char> moved(I.doc.parts.size(), 0);
    bool anyPart = false;
    for (const int i : I.selParts)
        if (i >= 0 && i < static_cast<int>(moved.size())) {
            moved[i] = 1;
            anyPart = true;
        }
    bool anyWire = false;
    for (const int i : I.selWires)
        if (i >= 0 && i < static_cast<int>(I.doc.wires.size())) anyWire = true;
    if (!anyPart && !anyWire) return;

    // Where every pin of a moved part goes.
    std::map<Pt, Pt> pinMove;
    std::vector<std::pair<Pt, Pt>> movedPins;
    for (size_t i = 0; i < I.doc.parts.size(); ++i) {
        if (!moved[i]) continue;
        const std::vector<Pt> oldPins = pinPositions(I.moveBase.parts[i]);
        Part shifted = I.moveBase.parts[i];
        shifted.pos = addPt(shifted.pos, off);
        const std::vector<Pt> newPins = pinPositions(shifted);
        for (size_t k = 0; k < oldPins.size(); ++k)
            if (oldPins[k] != newPins[k]) {
                pinMove[oldPins[k]] = newPins[k];
                movedPins.emplace_back(oldPins[k], newPins[k]);
            }
    }
    for (size_t i = 0; i < I.doc.parts.size(); ++i)
        if (moved[i]) I.doc.parts[i].pos = addPt(I.moveBase.parts[i].pos, off);

    std::vector<Wire> wires;
    std::vector<int> newSelection;
    std::vector<Wire> diagonals;
    std::vector<Wire> extras;
    std::vector<Pt> joints;  // every place where something can be joined to the middle of a wire
    for (const Wire& w : I.moveBase.wires) joints.insert(joints.end(), {w.a, w.b});
    for (const Part& part : I.moveBase.parts) {
        const std::vector<Pt> q = pinPositions(part);
        joints.insert(joints.end(), q.begin(), q.end());
    }
    for (size_t w = 0; w < I.moveBase.wires.size(); ++w) {
        Pt a = I.moveBase.wires[w].a, b = I.moveBase.wires[w].b;
        if (I.isSelectedWire(static_cast<int>(w))) {
            a = addPt(a, off);
            b = addPt(b, off);
        } else {
            // Something joined to the middle of this wire would lose it if the wire changed its shape: then it stays
            // and a new wire leads from its old end to the moved pin.
            const bool holdsOthers = std::any_of(joints.begin(), joints.end(), [&](Pt q) { return strictlyInside(q, I.moveBase.wires[w].a, I.moveBase.wires[w].b); });
            for (Pt* end : {&a, &b})
                if (auto it = pinMove.find(*end); it != pinMove.end()) {
                    if (holdsOthers) extras.push_back({*end, it->second, I.moveBase.wires[w].bus});
                    else *end = it->second;
                }
        }
        if (a == b) continue;  // zero-length wires are removed
        if (I.isSelectedWire(static_cast<int>(w))) newSelection.push_back(static_cast<int>(wires.size()));
        const bool bus = I.moveBase.wires[w].bus;
        if (straightWire(a, b)) wires.push_back({a, b, bus});
        else diagonals.push_back({a, b, bus});
    }

    // A moved pin that was joined through the middle of a wire or pin to pin: keep the connection
    // with a new wire from the old place to the new one.  Wire ends at the pin have followed it
    // already; a wire crossing the pin's old place has not, so the new wire is needed even when
    // the pin also had wire ends.
    for (const auto& [oldP, newP] : movedPins) {
        bool onBody = false, bus = false;
        for (const Wire& w : I.moveBase.wires)
            if (w.a != oldP && w.b != oldP && onWire(oldP, w)) onBody = true, bus = w.bus;
        bool pinOnPin = false;
        for (size_t i = 0; i < I.doc.parts.size(); ++i) {
            if (moved[i]) continue;
            for (const Pt q : pinPositions(I.doc.parts[i]))
                if (q == oldP) pinOnPin = true;
        }
        if (onBody || pinOnPin) extras.push_back({oldP, newP, bus});
    }

    // A selected wire that moves away from something unselected it was connected to: same.
    for (const int w : I.selWires) {
        if (w < 0 || w >= static_cast<int>(I.moveBase.wires.size())) continue;
        for (const Pt oldE : {I.moveBase.wires[w].a, I.moveBase.wires[w].b}) {
            bool touched = false;
            for (size_t i = 0; i < I.doc.parts.size(); ++i) {
                if (moved[i]) continue;
                for (const Pt q : pinPositions(I.doc.parts[i]))
                    if (q == oldE) touched = true;
            }
            for (size_t v = 0; v < I.moveBase.wires.size(); ++v) {
                if (static_cast<int>(v) == w || I.isSelectedWire(static_cast<int>(v))) continue;
                if (onWire(oldE, I.moveBase.wires[v])) touched = true;
            }
            if (touched) extras.push_back({oldE, addPt(oldE, off), I.moveBase.wires[w].bus});
        }
    }

    // The other way round: an unselected wire end or pin that sits on a selected wire.  (Ends at a moved pin have followed it.)
    std::vector<Pt> staying;
    for (size_t v = 0; v < I.moveBase.wires.size(); ++v)
        if (!I.isSelectedWire(static_cast<int>(v)))
            for (const Pt q : {I.moveBase.wires[v].a, I.moveBase.wires[v].b})
                if (!pinMove.count(q)) staying.push_back(q);
    for (size_t i = 0; i < I.doc.parts.size(); ++i)
        if (!moved[i])
            for (const Pt q : pinPositions(I.doc.parts[i])) staying.push_back(q);
    for (const Pt q : staying)
        for (const int w : I.selWires)
            if (w >= 0 && w < static_cast<int>(I.moveBase.wires.size()) && onWire(q, I.moveBase.wires[w])) extras.push_back({q, addPt(q, off), I.moveBase.wires[w].bus});
    // One connecting wire per place is enough.
    const auto key = [](const Wire& w) { return std::pair(w.a, w.b); };
    std::sort(extras.begin(), extras.end(), [&](const Wire& l, const Wire& r) { return key(l) < key(r); });
    extras.erase(std::unique(extras.begin(), extras.end(), [&](const Wire& l, const Wire& r) { return key(l) == key(r); }), extras.end());

    // Split every diagonal against the final wires and pins: a new corner must not join wires
    // that were not joined.
    std::vector<Pt> pins;
    for (const Part& part : I.doc.parts) {
        const std::vector<Pt> q = pinPositions(part);
        pins.insert(pins.end(), q.begin(), q.end());
    }
    for (const auto& [a, b, bus] : diagonals) {
        Pt prev = a;
        for (const Pt c : routeCorners(a, b, wires, pins)) {
            if (c != prev) wires.push_back({prev, c, bus});
            prev = c;
        }
        if (b != prev) wires.push_back({prev, b, bus});
    }
    for (Wire w : extras) {
        if (straightWire(w.a, w.b)) {
            wires.push_back(w);
            continue;
        }
        Pt prev = w.a;
        for (const Pt c : routeCorners(w.a, w.b, wires, pins)) {
            if (c != prev) wires.push_back({prev, c, w.bus});
            prev = c;
        }
        if (w.b != prev) wires.push_back({prev, w.b, w.bus});
    }
    I.doc.wires = std::move(wires);
    I.selWires = std::move(newSelection);
}

void Editor::endMove() {
    Impl& I = *p;
    if (!I.inMove) return;
    I.inMove = false;
    if (saveSchematic(I.doc) == saveSchematic(I.moveBase)) return;  // nothing changed: no undo step
    ++I.structureRev;
    I.preEdit = I.moveBase;
    I.pushUndo();
    I.moveOffset = {0, 0};
}

void Editor::cancelMove() {
    Impl& I = *p;
    if (!I.inMove) return;
    I.inMove = false;
    I.doc = I.moveBase;
    I.selWires = I.moveWires;
    I.moveOffset = {0, 0};
}

void Editor::toggleSwitch(int part) {
    Impl& I = *p;
    if (part < 0 || part >= static_cast<int>(I.doc.parts.size())) return;
    Part& q = I.doc.parts[part];
    if (q.type != Part::Type::Component || q.comp.type != "Switch") return;
    I.preEdit = I.doc;
    const auto it = q.comp.params.find("closed");
    const double closed = it == q.comp.params.end() ? 0 : it->second;
    q.comp.params["closed"] = closed == 0 ? 1 : 0;
    ++I.valueRev;
    I.pushUndo();
}

}  // namespace ohm