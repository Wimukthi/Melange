// src/core/sch_layout.cpp - the example builders' helpers.
#include "sch_layout.h"

#include <utility>

namespace ohm {

Pt Layout::pin(const Part& p, int k) { return pinPositions(p)[static_cast<size_t>(k)]; }

Part& Layout::comp(const char* id, const char* type, int x, int y, int rot) {
    Part p;
    p.comp.id = id;
    p.comp.type = type;
    p.pos = {x, y};
    p.rot = rot;
    s.parts.push_back(p);
    return s.parts.back();
}

Part& Layout::ground(const char* id, int x, int y) {
    Part p;
    p.type = Part::Type::Ground;
    p.comp.id = id;
    p.pos = {x, y};
    s.parts.push_back(p);
    return s.parts.back();
}

Part& Layout::probe(const char* id, int x, int y) {
    Part p;
    p.type = Part::Type::Probe;
    p.comp.id = id;
    p.pos = {x, y};
    s.parts.push_back(p);
    return s.parts.back();
}

void Layout::wire(Pt a, Pt b) {
    if (a != b) s.wires.push_back({a, b});
}

void Layout::route(Pt a, Pt b, bool horizFirst) {
    if (a.x == b.x || a.y == b.y) {
        wire(a, b);
        return;
    }
    const Pt corner = horizFirst ? Pt{b.x, a.y} : Pt{a.x, b.y};
    wire(a, corner);
    wire(corner, b);
}

void Layout::wireFrom(const Part& p, int k, Pt to) {
    const Pt from = pin(p, k);
    const int dx = from.x - p.pos.x, dy = from.y - p.pos.y;
    route(from, to, dx != 0 && dy == 0);  // leave a side pin horizontally, a top or bottom pin vertically
}

void Layout::connect(const Part& a, int ka, const Part& b, int kb) {
    const Pt pa = pin(a, ka), pb = pin(b, kb);
    const int dx = pa.x - a.pos.x, dy = pa.y - a.pos.y;
    route(pa, pb, dx != 0 && dy == 0);
}

}  // namespace ohm