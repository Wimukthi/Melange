// src/app/editor_real.cpp - Real mode in the editor: switching it, each part's real kind as a field, and the copy of
// the kinds the document uses (Schematic::realKinds) kept in step after every change.
#include "editor_internal.h"

#include <algorithm>
#include <functional>

namespace ohm {

namespace ed {

namespace {

/// Every kind the document may take: the library's, those of the document's own copy in their place, then the
/// document's kinds the library does not have (a file from another computer).
std::vector<RealKind> pool(const Schematic& doc, const Library& lib) {
    std::vector<RealKind> out = lib.realKinds;
    for (const RealKind& k : doc.realKinds) {
        auto it = std::find_if(out.begin(), out.end(), [&](const RealKind& o) { return o.type == k.type && o.name == k.name; });
        if (it != out.end()) *it = k;
        else out.push_back(k);
    }
    return out;
}

void eachComponent(const Schematic& doc, const std::function<void(const Component&)>& f) {
    for (const Part& p : doc.parts)
        if (p.type == Part::Type::Component) f(p.comp);
    for (const Sheet& s : doc.sheets)
        for (const Part& p : s.parts)
            if (p.type == Part::Type::Component) f(p.comp);
}

}  // namespace

void refreshRealKinds(Schematic& doc, const Library& lib) {
    if (!doc.real) {
        doc.realKinds.clear();
        return;
    }
    // The kinds the parts take, in the pool's order: then each part finds the same one in the copy alone.
    const std::vector<RealKind> all = pool(doc, lib);
    std::vector<char> used(all.size(), 0);
    eachComponent(doc, [&](const Component& c) {
        if (const RealKind* k = realKindOf(c, all)) used[static_cast<size_t>(k - all.data())] = 1;
    });
    std::vector<RealKind> kinds;
    for (size_t i = 0; i < all.size(); ++i)
        if (used[i]) kinds.push_back(all[i]);
    doc.realKinds = std::move(kinds);
}

std::vector<std::string> realKindNames(const Schematic& doc, const Library& lib, const std::string& type) {
    std::vector<std::string> out;
    for (const RealKind& k : pool(doc, lib))
        if (k.type == type) out.push_back(k.name);
    return out;
}

Field realKindField(const Schematic& doc, const Library& lib, const Component& c) {
    Field f;
    f.key = "kind";
    f.label = "Real part";
    f.choice = true;
    const std::vector<RealKind> all = pool(doc, lib);
    const RealKind* k = realKindOf(c, all);
    f.text = k == nullptr ? "none" : (c.model.empty() || k->name != c.model ? "Auto: " : "") + k->name;
    return f;
}

bool setRealKind(Schematic& doc, const Library& lib, Component& c, const std::string& text, std::string& error, bool& changed) {
    std::string name = text;
    if (name.rfind("Auto", 0) == 0 || name == "auto" || name.empty()) {
        name.clear();
    } else {
        const std::vector<std::string> names = realKindNames(doc, lib, c.type);
        if (std::find(names.begin(), names.end(), name) == names.end()) {
            error = "There is no real " + c.type + " named " + name;
            return false;
        }
    }
    changed = c.model != name;
    c.model = name;
    return true;
}

bool stepRealKind(const Schematic& doc, const Library& lib, Component& c, int steps) {
    std::vector<std::string> options = realKindNames(doc, lib, c.type);
    options.insert(options.begin(), std::string());   // Auto first
    const auto at = std::find(options.begin(), options.end(), c.model);
    const int n = static_cast<int>(options.size());
    const int i = at == options.end() ? 0 : static_cast<int>(at - options.begin());
    const std::string next = options[static_cast<size_t>(((i + steps) % n + n) % n)];
    if (next == c.model) return false;
    c.model = next;
    return true;
}

std::string realKindNote(const Schematic& doc, const Library& lib, const Component& c) {
    const std::vector<RealKind> all = pool(doc, lib);
    const RealKind* k = realKindOf(c, all);
    return k == nullptr ? std::string() : k->note;
}

}  // namespace ed

void Editor::setReal(bool on) {
    Impl& I = *p;
    if (I.doc.real == on) return;
    I.preEdit = I.doc;
    I.doc.real = on;
    ++I.structureRev;
    I.pushUndo();
}

bool Editor::real() const { return p->doc.real; }

void Editor::setGhosts(bool on) {
    Impl& I = *p;
    if (I.doc.ghosts == on) return;
    I.preEdit = I.doc;
    I.doc.ghosts = on;
    ++I.structureRev;
    I.pushUndo();
}

}  // namespace ohm
