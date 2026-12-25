// src/app/editor_model.cpp - the "model" field of the properties panel: a diode, transistor or JFET takes a model of
// the library (its parameters become the model's), a subcircuit part takes a definition of the library (it comes into
// the document).  Typing names one; the mouse wheel steps through the library's ones of that kind.
#include "editor_internal.h"
#include "../core/sch_code.h"

#include <cctype>

namespace ohm::ed {
namespace {

std::string lowerOf(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

/// The library model type a part takes: its own, NMOS or PMOS for every MOSFET; "" for none.
std::string modelType(const std::string& type) {
    if (type == "NMOS4" || type == "NVDMOS") return "NMOS";
    if (type == "PMOS4" || type == "PVDMOS") return "PMOS";
    for (const char* t : { "D", "NPN", "PNP", "NMOS", "PMOS", "NJFET", "PJFET" })
        if (type == t) return type;
    return "";
}

/// Whether the part takes this model: one of its kind; a MOSFET without a bulk pin takes the power MOSFETs too.
bool fits(const Component& c, const LibraryModel& m) {
    const std::string kind = modelType(c.type);
    return !kind.empty() && (m.type == kind || (findType(c.type)->pins.size() == 3 && modelType(m.type) == kind));
}

/// The names this part can take, in library order.
std::vector<std::string> choices(const Library& lib, const Component& c) {
    std::vector<std::string> out;
    if (c.type == "X") {
        for (const Subcircuit& s : lib.subckts) out.push_back(subcktTitle(s));
        return out;
    }
    for (const LibraryModel& m : lib.models)
        if (fits(c, m)) out.push_back(m.name);
    return out;
}

std::string listOf(const std::vector<std::string>& names) {
    std::string s;
    for (size_t k = 0; k < names.size() && k < 12; ++k) s += (k == 0 ? "" : ", ") + names[k];
    if (names.size() > 12) s += " ...";
    return s;
}

}  // namespace

bool modelFits(const Component& c, const LibraryModel& m) { return !isBlock(c) && fits(c, m); }

std::string modelKind(const Component& c) { return isBlock(c) ? "" : c.type == "X" ? c.type : modelType(c.type); }

bool hasModel(const Component& c) { return !modelKind(c).empty(); }

std::string modelText(const Component& c) {
    if (c.type == "X") return c.subckt;
    return c.model.empty() ? "none" : c.model;
}

void bringSubckt(Schematic& doc, const Subcircuit& s) {
    for (Subcircuit& d : doc.subckts)
        if (d.name == s.name) {
            d = s;
            return;
        }
    doc.subckts.push_back(s);
}

bool setModel(Schematic& doc, const Library& lib, int part, const std::string& text, std::string& error, Change& change) {
    change = Change::None;
    Component& c = doc.parts[static_cast<size_t>(part)].comp;
    const std::vector<std::string> names = choices(lib, c);
    if (c.type == "X") {
        const Subcircuit* s = lib.subckt(text);
        if (s == nullptr) {
            error = "The library has no subcircuit " + text + (names.empty() ? "" : "; it has " + listOf(names));
            return false;
        }
        if (lowerOf(c.subckt) == s->name) return true;
        const Subcircuit def = *s;
        bringSubckt(doc, def);
        Component& x = doc.parts[static_cast<size_t>(part)].comp;
        x.subckt = subcktTitle(def);
        if (!drawnAsAmp(def)) x.model.clear();   // drawn as a box
        x.nodes = def.pins;   // its pins may differ: the wires stay where they are
        doc.parts[static_cast<size_t>(part)].left = drawnLeft(def);
        doc.parts[static_cast<size_t>(part)].drawing = drawingOf(def);
        x.params.clear();
        if (microCode(def).empty()) x.expr.clear();   // a program is for microcontrollers; another one of them keeps it
        else if (x.expr.empty()) x.expr = starterProgram(def);
        change = Change::Structure;
        return true;
    }
    if (text.empty() || lowerOf(text) == "none") {   // the values stay; only the name goes
        if (c.model.empty()) return true;
        c.model.clear();
        change = Change::Values;
        return true;
    }
    const LibraryModel* m = lib.model(text);
    if (m == nullptr || !fits(c, *m)) {
        const TypeInfo* ti = findType(c.type);
        error = "The library has no " + std::string(ti ? ti->title : c.type) + " model " + text +
                (names.empty() ? "" : "; it has " + listOf(names));
        return false;
    }
    if (c.model == m->name && c.params == m->params) return true;
    if (c.type != "NMOS4" && c.type != "PMOS4") c.type = m->type;   // a power MOSFET model makes it a power MOSFET
    applyModel(c, *m);
    change = Change::Structure;   // a model can bring a series resistance the running simulation does not have
    return true;
}

Change stepModel(Schematic& doc, const Library& lib, int part, int steps) {
    const Component& c = doc.parts[static_cast<size_t>(part)].comp;
    const std::vector<std::string> names = choices(lib, c);
    if (names.empty() || steps == 0) return Change::None;
    const int n = static_cast<int>(names.size());
    int at = -1;
    for (int k = 0; k < n; ++k)
        if (lowerOf(names[static_cast<size_t>(k)]) == lowerOf(modelText(c))) at = k;
    const int next = at < 0 ? (steps > 0 ? 0 : n - 1) : ((at + steps) % n + n) % n;
    std::string error;
    Change change = Change::None;
    setModel(doc, lib, part, names[static_cast<size_t>(next)], error, change);
    return change;
}

}  // namespace ohm::ed

int ohm::Editor::renewComponent(const std::string& name) {
    Impl& I = *p;
    const std::string low = ed::lowerOf(name);
    const Subcircuit* def = I.lib.subckt(name);
    const LibraryModel* model = I.lib.model(name);
    Schematic before = I.doc;
    int n = 0;
    bool same = false;
    if (def != nullptr)
        for (Subcircuit& s : I.doc.subckts)
            if (s.name == low && s.pins == def->pins && s.text != def->text) s = *def, same = true;
    const auto renew = [&](std::vector<Part>& parts) {
        for (Part& q : parts) {
            if (q.type != Part::Type::Component || isBlock(q)) continue;
            if (q.comp.type == "X") {
                if (!same || ed::lowerOf(q.comp.subckt) != low) continue;
                q.drawing = drawingOf(*def);
                q.left = drawnLeft(*def);
                q.comp.model = drawnAsAmp(*def) ? "opamp" : "";
            } else {
                if (model == nullptr || ed::lowerOf(q.comp.model) != low || q.comp.params == model->params || !ed::modelFits(q.comp, *model)) continue;
                applyModel(q.comp, *model);
            }
            ++n;
        }
    };
    renew(I.doc.parts);
    for (Sheet& sh : I.doc.sheets) renew(sh.parts);
    if (n == 0) {
        I.doc = std::move(before);
        return 0;
    }
    I.preEdit = std::move(before);
    ++I.structureRev;
    I.pushUndo();
    return n;
}
