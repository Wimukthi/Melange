// src/app/editor_internal.h - Editor::Impl, shared by the editor files.  Own header.
#pragma once
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>
#include "editor.h"
#include "../core/library.h"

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

/// The number of pins a part has: the pin count of its type, 1 for Ground, Probe and Label, 0 for a Note.
inline int pinCount(const Part& p) {
    if (p.type == Part::Type::Note) return 0;
    if (p.type != Part::Type::Component) return 1;
    if (p.comp.type == "X") return static_cast<int>(p.comp.nodes.size());   // its definition's pins
    const TypeInfo* ti = findType(p.comp.type);
    return ti == nullptr ? 2 : static_cast<int>(ti->pins.size());
}

/// The id prefix of a part: TypeInfo::idPrefix for its type, GND or P for the markers.
inline std::string idPrefix(Part::Type type, const std::string& typeName) {
    if (type == Part::Type::Ground) return "GND";
    if (type == Part::Type::Probe) return "P";
    if (type == Part::Type::Label) return "LBL";
    if (type == Part::Type::Note) return "NOTE";
    const TypeInfo* ti = findType(typeName);
    return ti == nullptr ? std::string("P") : ti->idPrefix;
}

/// The first id prefix+number that no part of the document uses; deleted ids are reused.
inline std::string nextFreeId(const Schematic& s, Part::Type type, const std::string& typeName) {
    const std::string prefix = idPrefix(type, typeName);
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

namespace ed {
/// The "model" field (editor_model.cpp): the library model of a D Q M J part, the definition of an X part.
enum class Change { None, Values, Structure };
bool hasModel(const Component& c);
std::string modelText(const Component& c);
/// Sets the part's model or definition in the document; false with an error when the library has no such one.
bool setModel(Schematic& doc, const Library& lib, int part, const std::string& text, std::string& error, Change& change);
/// The next (or previous) one of the library's of that kind.
Change stepModel(Schematic& doc, const Library& lib, int part, int steps);
/// A library definition into the document, in place of one of the same name.
void bringSubckt(Schematic& doc, const Subcircuit& s);
/// The library models a part takes: a LibraryModel::type, "X" for the subcircuits, "" for none (editor_model.cpp).
std::string modelKind(const Component& c);
/// Whether the part takes the model: one of its kind, and for a MOSFET without a bulk pin also a power MOSFET's.
bool modelFits(const Component& c, const LibraryModel& m);
/// A Label's or Note's own fields (editor_annotate.cpp): a label's "net", a note's "text".
std::vector<Field> annotationFields(const Part& p);
/// Sets one; false with an error for bad text.  `changed`: the document changed (one undo step for the caller).
bool setAnnotationField(Part& p, const std::string& key, const std::string& text, std::string& error, bool& changed);
/// A probe's scope channel as fields (editor_probe.cpp): show, vdiv, pos, coupling, invert.  set: false with an error for
/// bad text; step: the wheel or a click on a choice; both say whether the part changed.
std::vector<Field> probeFields(const Part& p);
/// `doc` is the sheet the probe is on: "of" (Measures) names one of its parts, whose current the probe shows.
bool setProbeField(const Schematic& doc, Part& p, const std::string& key, const std::string& text, std::string& error, bool& changed);
bool stepProbeField(const Schematic& doc, Part& p, const std::string& key, int steps);
/// The parts of the sheet a probe can measure the current of, in part order.
std::vector<std::string> currentParts(const Schematic& doc);
/// Real mode (editor_real.cpp): the kinds the document uses copied into it (none when Real mode is off); the kind
/// names of a type; a part's "Real part" field and its kind's note; setting and stepping it (Component::model, "" for
/// the automatic kind).
void refreshRealKinds(Schematic& doc, const Library& lib);
std::vector<std::string> realKindNames(const Schematic& doc, const Library& lib, const std::string& type);
Field realKindField(const Schematic& doc, const Library& lib, const Component& c);
std::string realKindNote(const Schematic& doc, const Library& lib, const Component& c);
bool setRealKind(Schematic& doc, const Library& lib, Component& c, const std::string& text, std::string& error, bool& changed);
bool stepRealKind(const Schematic& doc, const Library& lib, Component& c, int steps);
/// The way a new label at `at` points: away from the part whose pin is there, else `rot`.
int labelDirection(const Schematic& s, Pt at, int rot);
/// A new label's name: NET1, NET2 ... the first no label of the document has.
std::string freeNetName(const Schematic& s, const char* prefix = "NET");
/// The document `d` showing sheet `from` made to show `to` ("" the main drawing).
void swapSheet(Schematic& d, const std::string& from, const std::string& to);
std::string freeSheetName(const Schematic& s);
}  // namespace ed

/// A sheet shown: the block it was entered through and its name.
struct SheetStep {
    std::string id, sheet;
};

struct Editor::Impl {
    Impl() { savedText = saveSchematic(doc); }  // a new editor starts clean

    Schematic doc;                            ///< as Editor::doc: while a sheet is shown, its own entry of doc.sheets is empty and the main drawing is the entry ""
    std::vector<SheetStep> path;              ///< how the sheet shown was reached; empty: the main drawing
    Library lib = standardLibrary();         ///< the models and subcircuits a part can take
    std::string savedText;                    ///< saveSchematic of the last load() or markSaved()
    struct Snapshot {
        Schematic doc;
        std::vector<SheetStep> path;
    };
    std::vector<Snapshot> undoStack;          ///< whole-schematic snapshots, at most 200
    std::vector<Snapshot> redoStack;

    // editor_sheets.cpp
    std::string cur() const { return path.empty() ? std::string() : path.back().sheet; }
    const std::vector<Part>& partsOf(const std::string& sheet) const;   ///< of any sheet, shown or not
    void goTo(const std::vector<SheetStep>& to);   ///< shows that sheet
    void restore(const Snapshot& to);         ///< editor.cpp
    std::vector<SheetStep> steps(const std::vector<std::string>& ids) const;   ///< as many of them as are there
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
        ed::refreshRealKinds(doc, lib);   // a part placed, removed or given another kind
        undoStack.push_back({ std::move(preEdit), path });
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