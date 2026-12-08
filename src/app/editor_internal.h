// src/app/editor_internal.h - Editor::Impl, shared by the editor files.  Own header.
#pragma once
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>
#include "editor.h"

namespace ohm {

/// Helpers shared by the editor implementation files.
namespace ed {

/// One quarter turn clockwise, the rotation of Part::rot: an offset (dx, dy) becomes (-dy, dx).
inline Pt turn(Pt o) { return {-o.y, o.x}; }

inline Pt addPt(Pt a, Pt b) { return {a.x + b.x, a.y + b.y}; }

inline Pt subPt(Pt a, Pt b) { return {a.x - b.x, a.y - b.y}; }

/// True when a wire from a to b is straight (or a single point).
inline bool straightWire(Pt a, Pt b) { return a == b || (a.x == b.x) != (a.y == b.y); }

/// True when p lies on the wire, ends included.
inline bool onWire(Pt p, const Wire& w) {
    if (w.a == w.b) return p == w.a;
    if (w.a.y == w.b.y) return p.y == w.a.y && p.x >= std::min(w.a.x, w.b.x) && p.x <= std::max(w.a.x, w.b.x);
    if (w.a.x == w.b.x) return p.x == w.a.x && p.y >= std::min(w.a.y, w.b.y) && p.y <= std::max(w.a.y, w.b.y);
    return p == w.a || p == w.b;  // a diagonal wire (which the editor never makes) joins only at its ends
}

/// Distance from a point to a wire segment.
inline double distToWire(Vec at, const Wire& w) {
    const double px = static_cast<double>(w.a.x), py = static_cast<double>(w.a.y);
    if (w.a.y == w.b.y) return std::abs(at.y - py);
    if (w.a.x == w.b.x) return std::abs(at.x - px);
    const double dx = static_cast<double>(w.b.x - w.a.x), dy = static_cast<double>(w.b.y - w.a.y);
    double t = ((at.x - px) * dx + (at.y - py) * dy) / (dx * dx + dy * dy);
    t = std::clamp(t, 0.0, 1.0);
    const double qx = px + t * dx - at.x, qy = py + t * dy - at.y;
    return std::sqrt(qx * qx + qy * qy);
}

/// The number of pins a part has.
inline int pinCount(const Part& p) {
    if (p.type != Part::Type::Component) return 1;
    switch (p.comp.kind) {
        case Kind::NPN:
        case Kind::PNP:
        case Kind::NMOS:
        case Kind::OpAmp:
            return 3;
        default:
            return 2;
    }
}

/// The id prefix of a part: R, C, L, V, I, D, Q, M, U, S, GND or P.
inline const char* idPrefix(Part::Type type, Kind kind) {
    if (type == Part::Type::Ground) return "GND";
    if (type == Part::Type::Probe) return "P";
    switch (kind) {
        case Kind::R: return "R";
        case Kind::C: return "C";
        case Kind::L: return "L";
        case Kind::V: return "V";
        case Kind::I: return "I";
        case Kind::D: return "D";
        case Kind::NPN:
        case Kind::PNP: return "Q";
        case Kind::NMOS: return "M";
        case Kind::OpAmp: return "U";
        case Kind::Switch: return "S";
    }
    return "P";
}

/// The first id prefix+number that no part of the document uses; deleted ids are reused.
inline std::string nextFreeId(const Schematic& s, Part::Type type, Kind kind) {
    const std::string prefix = idPrefix(type, kind);
    for (int n = 1;; ++n) {
        const std::string candidate = prefix + std::to_string(n);
        bool used = false;
        for (const Part& p : s.parts)
            if (p.comp.id == candidate) {
                used = true;
                break;
            }
        if (!used) return candidate;
    }
}

}  // namespace ed

struct Editor::Impl {
    Impl() { savedText = saveSchematic(doc); }  // a new editor starts clean

    Schematic doc;
    std::string savedText;                    ///< saveSchematic of the last load() or markSaved()
    std::vector<Schematic> undoStack;         ///< whole-schematic snapshots, at most 200
    std::vector<Schematic> redoStack;
    int structureRev = 0, valueRev = 0;
    std::vector<int> selParts, selWires;      ///< sorted

    bool inMove = false;
    std::vector<int> moveWires;               ///< the selected wires at beginMove; a move can renumber the wires
    Schematic moveBase;                       ///< the document of beginMove; every moveBy restarts from it
    Pt moveOffset{0, 0};

    bool haveClip = false;
    Schematic clip;                           ///< the copied parts and wires

    /// The document before the edit being made, for the undo step of the edit.
    Schematic preEdit;

    void pushUndo() {
        undoStack.push_back(std::move(preEdit));
        if (undoStack.size() > 200) undoStack.erase(undoStack.begin());
        redoStack.clear();
        preEdit = Schematic{};
    }

    bool isSelectedPart(int i) const { return std::binary_search(selParts.begin(), selParts.end(), i); }
    bool isSelectedWire(int i) const { return std::binary_search(selWires.begin(), selWires.end(), i); }

    void toggleSelected(std::vector<int>& v, int i) {
        auto it = std::lower_bound(v.begin(), v.end(), i);
        if (it != v.end() && *it == i) v.erase(it);
        else v.insert(it, i);
    }
};

}  // namespace ohm