// src/app/editor.cpp - the document, undo and redo, the dirty flag, revisions, selection and hit testing.
#include "editor_internal.h"

#include <algorithm>
#include <utility>

namespace ohm {

Editor::Editor() : p(std::make_unique<Impl>()) {}
Editor::~Editor() = default;

const Schematic& Editor::doc() const { return p->doc; }

void Editor::load(Schematic s) {
    Impl& I = *p;
    I.doc = std::move(s);
    I.savedText = saveSchematic(I.doc);
    I.undoStack.clear();
    I.redoStack.clear();
    I.selParts.clear();
    I.selWires.clear();
    I.inMove = false;
    I.moveOffset = {0, 0};
    I.structureRev = 0;
    I.valueRev = 0;
}

/// Dirty means the document text differs from the last load() or markSaved(); comparing the text
/// makes undo back to the saved state clean, and redo correct, without any bookkeeping per edit.
bool Editor::dirty() const { return saveSchematic(p->doc) != p->savedText; }

void Editor::markSaved() { p->savedText = saveSchematic(p->doc); }

int Editor::structureRevision() const { return p->structureRev; }
int Editor::valueRevision() const { return p->valueRev; }

const std::vector<int>& Editor::selectedParts() const { return p->selParts; }
const std::vector<int>& Editor::selectedWires() const { return p->selWires; }

void Editor::clearSelection() {
    p->selParts.clear();
    p->selWires.clear();
}

void Editor::selectAll() {
    Impl& I = *p;
    I.selParts.resize(I.doc.parts.size());
    std::generate(I.selParts.begin(), I.selParts.end(), [n = 0]() mutable { return n++; });
    I.selWires.resize(I.doc.wires.size());
    std::generate(I.selWires.begin(), I.selWires.end(), [n = 0]() mutable { return n++; });
}

void Editor::click(Vec at, bool toggle) {
    Impl& I = *p;
    const Hit h = hit(at);
    switch (h.type) {
        case Hit::Type::Part:
        case Hit::Type::Pin: {
            const int part = h.index;  // for a pin hit, index is the part that owns it
            if (toggle) I.toggleSelected(I.selParts, part);
            else {
                I.selParts.assign(1, part);
                I.selWires.clear();
            }
            break;
        }
        case Hit::Type::Wire:
            if (toggle) I.toggleSelected(I.selWires, h.index);
            else {
                I.selWires.assign(1, h.index);
                I.selParts.clear();
            }
            break;
        case Hit::Type::None:
            if (!toggle) clearSelection();
            break;
    }
}

/// What is at a position: pins within 0.45 first, then part symbols, then wires within 0.35.
Hit Editor::hit(Vec at) const {
    const Impl& I = *p;
    Hit best;
    double bestPin = 0.45;
    for (size_t i = 0; i < I.doc.parts.size(); ++i) {
        const std::vector<Pt> pins = pinPositions(I.doc.parts[i]);
        for (size_t k = 0; k < pins.size(); ++k) {
            const double dx = at.x - pins[k].x, dy = at.y - pins[k].y;
            const double d = std::sqrt(dx * dx + dy * dy);
            if (d <= bestPin) {
                bestPin = d;
                best = {Hit::Type::Pin, static_cast<int>(i), static_cast<int>(k)};
            }
        }
    }
    if (best.type == Hit::Type::Pin) return best;
    for (size_t i = 0; i < I.doc.parts.size(); ++i) {
        const Box b = partBox(I.doc.parts[i]);
        if (at.x >= b.x0 && at.x <= b.x1 && at.y >= b.y0 && at.y <= b.y1) return {Hit::Type::Part, static_cast<int>(i), -1};
    }
    double bestWire = 0.35;
    for (size_t i = 0; i < I.doc.wires.size(); ++i) {
        const double d = ed::distToWire(at, I.doc.wires[i]);
        if (d <= bestWire) {
            bestWire = d;
            best = {Hit::Type::Wire, static_cast<int>(i), -1};
        }
    }
    return best;
}

void Editor::selectBox(Vec a, Vec b, bool add) {
    Impl& I = *p;
    if (!add) clearSelection();
    const double x0 = std::min(a.x, b.x), x1 = std::max(a.x, b.x);
    const double y0 = std::min(a.y, b.y), y1 = std::max(a.y, b.y);
    for (size_t i = 0; i < I.doc.parts.size(); ++i) {
        const Pt q = I.doc.parts[i].pos;
        if (q.x >= x0 && q.x <= x1 && q.y >= y0 && q.y <= y1) {
            if (!I.isSelectedPart(static_cast<int>(i))) I.selParts.push_back(static_cast<int>(i));
        }
    }
    for (size_t i = 0; i < I.doc.wires.size(); ++i) {
        const Pt q = I.doc.wires[i].a, r = I.doc.wires[i].b;
        if (q.x >= x0 && q.x <= x1 && q.y >= y0 && q.y <= y1 && r.x >= x0 && r.x <= x1 && r.y >= y0 && r.y <= y1) {
            if (!I.isSelectedWire(static_cast<int>(i))) I.selWires.push_back(static_cast<int>(i));
        }
    }
    std::sort(I.selParts.begin(), I.selParts.end());
    std::sort(I.selWires.begin(), I.selWires.end());
}

bool Editor::canUndo() const { return !p->undoStack.empty(); }
bool Editor::canRedo() const { return !p->redoStack.empty(); }

void Editor::undo() {
    Impl& I = *p;
    if (I.undoStack.empty()) return;
    I.redoStack.push_back(I.doc);
    if (I.redoStack.size() > 200) I.redoStack.erase(I.redoStack.begin());
    I.doc = std::move(I.undoStack.back());
    I.undoStack.pop_back();
    I.selParts.clear();
    I.selWires.clear();
    I.inMove = false;
}

void Editor::redo() {
    Impl& I = *p;
    if (I.redoStack.empty()) return;
    I.undoStack.push_back(I.doc);
    if (I.undoStack.size() > 200) I.undoStack.erase(I.undoStack.begin());
    I.doc = std::move(I.redoStack.back());
    I.redoStack.pop_back();
    I.selParts.clear();
    I.selWires.clear();
    I.inMove = false;
}

/// Bounding box of a part's symbol including its pins: the pins' box, one grid unit of margin,
/// rotation applied.  Ground and Probe have a single pin.
Box partBox(const Part& p) {
    Box b{-2, -1, 2, 1};  // the symbol at rot 0, pins included
    if (p.type == Part::Type::Ground) b = {-1, 0, 1, 1.5};
    else if (p.type == Part::Type::Probe) b = {-0.3, -1.3, 1.1, 0.3};
    else if (p.comp.kind == Kind::OpAmp) b = {-3, -1.8, 3, 1.8};
    else if (p.comp.kind == Kind::NPN || p.comp.kind == Kind::PNP) b = {-2, -2, 2.05, 2};
    else if (p.comp.kind == Kind::NMOS) b = {-2, -2, 1.3, 2};
    else if (p.comp.kind == Kind::V || p.comp.kind == Kind::I) b = {-2, -1.3, 2, 1.3};
    for (int r = ((p.rot % 4) + 4) % 4; r > 0; --r) b = {-b.y1, b.x0, -b.y0, b.x1};
    return {b.x0 + p.pos.x, b.y0 + p.pos.y, b.x1 + p.pos.x, b.y1 + p.pos.y};
}

}  // namespace ohm