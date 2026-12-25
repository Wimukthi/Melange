// src/app/editor.cpp - the document, undo and redo, the dirty flag, revisions, selection and hit testing.
#include "editor_internal.h"

#include <algorithm>
#include <utility>

namespace ohm {

Editor::Editor() : p(std::make_unique<Impl>()) {}
Editor::~Editor() = default;

const Schematic& Editor::doc() const { return p->doc; }
void Editor::setLibrary(Library lib) { p->lib = std::move(lib); }
const Library& Editor::library() const { return p->lib; }

void Editor::load(Schematic s) {
    Impl& I = *p;
    I.doc = std::move(s);
    I.path.clear();
    refreshBlocks(I.doc);
    if (I.doc.real) ed::refreshRealKinds(I.doc, I.lib);   // a kind the file lacks comes from the library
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

void Editor::adopt(Schematic s) {
    Impl& I = *p;
    if (I.inMove) cancelMove();
    const std::vector<std::string> ids = path();
    I.preEdit = std::move(I.doc);
    I.doc = std::move(s);
    I.pushUndo();   // with the sheet that was shown
    I.path.clear();
    refreshBlocks(I.doc);
    I.selParts.clear();
    I.selWires.clear();
    ++I.structureRev;
    I.goTo(I.steps(ids));
}

/// Dirty means the document text differs from the last load() or markSaved(); comparing the text
/// makes undo back to the saved state clean, and redo correct, without any bookkeeping per edit.
bool Editor::dirty() const { return saveSchematic(whole()) != p->savedText; }

void Editor::markSaved() { p->savedText = saveSchematic(whole()); }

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

/// Do two documents differ only in values?  Then the running simulation can carry on.
static bool sameStructure(const Schematic& a, const Schematic& b) {
    if (a.parts.size() != b.parts.size() || a.wires.size() != b.wires.size() || a.sheets.size() != b.sheets.size()) return false;
    for (size_t i = 0; i < a.sheets.size(); ++i)
        if (a.sheets[i].name != b.sheets[i].name) return false;
    for (size_t i = 0; i < a.parts.size(); ++i) {
        const Part &p = a.parts[i], &q = b.parts[i];
        if (p.type != q.type || p.comp.id != q.comp.id || p.comp.type != q.comp.type || p.comp.subckt != q.comp.subckt || p.pos != q.pos || p.rot != q.rot)
            return false;
    }
    for (size_t i = 0; i < a.wires.size(); ++i)
        if (a.wires[i].a != b.wires[i].a || a.wires[i].b != b.wires[i].b || a.wires[i].bus != b.wires[i].bus) return false;
    return true;
}

/// The document of an undo step, shown on the sheet it was made on (already shown, as goTo did).
void Editor::Impl::restore(const Snapshot& to) {
    const bool values = sameStructure(doc, to.doc);
    doc = to.doc;
    path = to.path;
    if (values) {
        ++valueRev;  // the selection stays
        return;
    }
    ++structureRev;
    selParts.clear();
    selWires.clear();
}

void Editor::undo() {
    Impl& I = *p;
    if (I.undoStack.empty()) return;
    const Impl::Snapshot to = std::move(I.undoStack.back());
    I.undoStack.pop_back();
    I.inMove = false;
    I.goTo(to.path);
    I.redoStack.push_back({ I.doc, I.path });
    if (I.redoStack.size() > 200) I.redoStack.erase(I.redoStack.begin());
    I.restore(to);
}

void Editor::redo() {
    Impl& I = *p;
    if (I.redoStack.empty()) return;
    const Impl::Snapshot to = std::move(I.redoStack.back());
    I.redoStack.pop_back();
    I.inMove = false;
    I.goTo(to.path);
    I.undoStack.push_back({ I.doc, I.path });
    if (I.undoStack.size() > 200) I.undoStack.erase(I.undoStack.begin());
    I.restore(to);
}

/// Bounding box of a part's symbol including its pins, rotation applied.
Box partBox(const Part& p) {
    if (p.type == Part::Type::Label || p.type == Part::Type::Note) {   // unturned; as wide as the text (annotationWidth)
        const double w = annotationWidth(p);
        Box a{0, -0.8, w, 0.4};   // a note
        if (p.type == Part::Type::Label) {
            switch (p.rot & 3) {
                case 1: a = {-w / 2 + 0.25, 0, w / 2 - 0.25, 1.6}; break;    // down: the point at the top
                case 2: a = {-w, -0.5, 0, 0.5}; break;
                case 3: a = {-w / 2 + 0.25, -1.6, w / 2 - 0.25, 0}; break;
                default: a = {0, -0.5, w, 0.5}; break;
            }
        }
        return {a.x0 + p.pos.x, a.y0 + p.pos.y, a.x1 + p.pos.x, a.y1 + p.pos.y};
    }
    Box b{-2, -1, 2, 1};  // the symbol at rot 0, pins included
    if (p.comp.type == "Inverter") b = {-2, -2, 2, 2};
    if (p.type == Part::Type::Ground) b = {-1, 0, 1, 1.5};
    else if (p.type == Part::Type::Probe) b = {-0.3, -1.3, 1.1, 0.3};
    else if (p.comp.type == "OpAmp") b = {-3, -1.8, 3, 1.8};
    else if (p.comp.type == "Gate") b = {-3, -2, 3, 2};
    else if (p.comp.type == "DFF" || p.comp.type == "JKFF") b = {-3, -3, 3, 3};
    else if (p.comp.type == "Clock") b = {-1.6, -2, 2, 2};
    else if (p.comp.type == "PWM") b = {-2, -2, 2, 2};
    else if (p.comp.type == "MCU") b = {-4, -5, 4, 5};
    else if (p.comp.type == "NPN" || p.comp.type == "PNP") b = {-2, -2, 1.85, 2};
    else if (p.comp.type == "NMOS" || p.comp.type == "PMOS" || p.comp.type == "NVDMOS" || p.comp.type == "PVDMOS" || p.comp.type == "NJFET" || p.comp.type == "PJFET") b = {-2, -2, 1.3, 2};
    else if (p.comp.type == "NMOS4" || p.comp.type == "PMOS4") b = {-2, -2, 2, 2};
    else if (p.comp.type == "V" || p.comp.type == "I") b = {-2, -1.3, 2, 1.3};
    else if (p.comp.type == "E" || p.comp.type == "G") b = {-2, -2.3, 2, 1.1};
    else if (p.comp.type == "F" || p.comp.type == "H" || p.comp.type == "B") b = {-2, -1.1, 2, 1.1};
    else if (p.comp.type == "T" || p.comp.type == "Laplace") b = {-3, -1.6, 3, 1.6};
    else if (p.comp.type == "K") b = {-0.6, -1.2, 0.6, 1.2};
    else if (p.comp.type == "X" && p.drawing.has()) {
        const ChipSize z = chipSize(p.drawing);
        b = {-1.0 * z.w, -1.0 * z.h, 1.0 * z.w, 1.0 * z.h};
        for (const PinSpot& s : p.drawing.pins) {   // and the leads
            const Pt at = chipPin(p.drawing, s);
            b = {std::min(b.x0, 1.0 * at.x), std::min(b.y0, 1.0 * at.y), std::max(b.x1, 1.0 * at.x), std::max(b.y1, 1.0 * at.y)};
        }
    }
    else if (isAmp(p.comp)) b = {-3, -2, 3, 2};
    else if (p.comp.type == "X") {   // the box grows with the pins of its longer side
        const size_t n = p.comp.nodes.size(), left = p.left >= 0 ? std::min(static_cast<size_t>(p.left), n) : (n + 1) / 2;
        const double h = static_cast<double>(std::max<size_t>(1, std::max(left, n - left))), x = isBlock(p) ? 5 : 3;
        b = {-x, -h, x, h};
    }
    if (p.rot & 4) b = {-b.x1, b.y0, -b.x0, b.y1};   // mirrored
    for (int r = p.rot & 3; r > 0; --r) b = {-b.y1, b.x0, -b.y0, b.x1};
    return {b.x0 + p.pos.x, b.y0 + p.pos.y, b.x1 + p.pos.x, b.y1 + p.pos.y};
}

}  // namespace ohm