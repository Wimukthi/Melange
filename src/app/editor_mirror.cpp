// src/app/editor_mirror.cpp - mirroring the selection left to right.
#include "editor_internal.h"

#include <algorithm>
#include <climits>

namespace ohm {

using namespace ed;

void Editor::mirrorSelection() {
    Impl& I = *p;
    if (I.selParts.empty() && I.selWires.empty()) return;
    const Schematic before = I.doc;
    // About the middle of the extent of the parts' places and the wires' ends, rounded to the grid; one part about its own.
    int x0 = INT_MAX, x1 = INT_MIN;
    const auto include = [&](Pt q) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); };
    for (const int i : I.selParts) include(I.doc.parts[static_cast<size_t>(i)].pos);
    for (const int i : I.selWires) { include(I.doc.wires[static_cast<size_t>(i)].a); include(I.doc.wires[static_cast<size_t>(i)].b); }
    const int sum = 2 * (x0 + (x1 - x0) / 2);
    bool changed = !I.selWires.empty() || I.selParts.size() > 1;
    for (const int i : I.selParts) {
        Part& q = I.doc.parts[static_cast<size_t>(i)];
        q.pos.x = sum - q.pos.x;
        if (q.type == Part::Type::Component) {   // a mirror after the turns is one before them and the turns the other way
            q.rot = ((q.rot & 4) ^ 4) | ((4 - (q.rot & 3)) & 3);
            changed = true;
        } else if (q.type == Part::Type::Label || q.type == Part::Type::Ground) {
            if (q.type == Part::Type::Label ? (q.rot & 1) == 0 : (q.rot & 1) != 0) {
                q.rot = (q.rot + 2) & 3;
                changed = true;
            }
        }
    }
    for (const int i : I.selWires) {
        Wire& w = I.doc.wires[static_cast<size_t>(i)];
        w.a.x = sum - w.a.x;
        w.b.x = sum - w.b.x;
    }
    if (!changed) return;
    I.preEdit = before;
    ++I.structureRev;
    I.pushUndo();
}

}  // namespace ohm
