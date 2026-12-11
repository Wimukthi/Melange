// src/app/editor_sheets.cpp - sheets: which one is shown, and how deep; a sheet's name.  editor_makesheet.cpp makes one
// of the selection.
#include "editor_internal.h"

#include <set>

namespace ohm {

namespace ed {

void swapSheet(Schematic& d, const std::string& from, const std::string& to) {
    if (from == to) return;
    const auto entry = [&](const std::string& name) -> Sheet* {
        for (Sheet& sh : d.sheets)
            if (sh.name == name) return &sh;
        return nullptr;
    };
    if (entry(to) == nullptr) return;
    if (from.empty()) d.sheets.insert(d.sheets.begin(), Sheet{});
    Sheet& f = *entry(from);
    f.parts = std::move(d.parts);
    f.wires = std::move(d.wires);
    Sheet& t = *entry(to);
    d.parts = std::move(t.parts);
    d.wires = std::move(t.wires);
    t.parts.clear();
    t.wires.clear();
    if (to.empty()) d.sheets.erase(d.sheets.begin() + (&t - d.sheets.data()));
}

std::string freeSheetName(const Schematic& s) {
    for (int n = 1;; ++n)
        if (const std::string name = "Sheet" + std::to_string(n); findSheet(s, name) == nullptr) return name;
}

}  // namespace ed

const std::vector<Part>& Editor::Impl::partsOf(const std::string& sheet) const {
    static const std::vector<Part> none;
    if (sheet == cur()) return doc.parts;
    const Sheet* sh = findSheet(doc, sheet);
    return sh == nullptr ? none : sh->parts;
}

std::vector<SheetStep> Editor::Impl::steps(const std::vector<std::string>& ids) const {
    std::vector<SheetStep> out;
    std::string at;
    for (const std::string& id : ids) {
        const Part* block = nullptr;
        for (const Part& q : partsOf(at))
            if (isBlock(q) && q.comp.id == id) block = &q;
        if (block == nullptr || out.size() >= 50 || (block->comp.subckt != cur() && findSheet(doc, block->comp.subckt) == nullptr)) break;
        at = block->comp.subckt;
        out.push_back({ id, at });
    }
    return out;
}

void Editor::Impl::goTo(const std::vector<SheetStep>& to) {
    const std::string target = to.empty() ? std::string() : to.back().sheet;
    bool same = to.size() == path.size() && target == cur();
    for (size_t k = 0; k < to.size() && same; ++k) same = to[k].id == path[k].id;
    if (same) return;
    if (inMove) {
        inMove = false;
        doc = moveBase;
    }
    ed::swapSheet(doc, cur(), "");
    refreshBlocks(doc);   // a sheet's ports may have changed
    ed::swapSheet(doc, "", target);
    path = to;
    selParts.clear();
    selWires.clear();
}

Schematic Editor::whole() const {
    Schematic s = p->doc;
    ed::swapSheet(s, p->cur(), "");
    if (!s.sheets.empty()) refreshBlocks(s);
    return s;
}

const std::string& Editor::sheet() const {
    static const std::string main;
    return p->path.empty() ? main : p->path.back().sheet;
}

std::vector<std::string> Editor::path() const {
    std::vector<std::string> out;
    for (const SheetStep& s : p->path) out.push_back(s.id);
    return out;
}

std::vector<std::string> Editor::pathSheets() const {
    std::vector<std::string> out;
    for (const SheetStep& s : p->path) out.push_back(s.sheet);
    return out;
}

std::string Editor::prefix() const {
    std::string out;
    for (const SheetStep& s : p->path) out += s.id + ".";
    return out;
}

namespace {

struct Place {
    std::string prefix, sheet;
};

/// Every drawing of the document in the netlist's order: the main one, then its blocks', then theirs.
template <class PartsOf>
std::vector<Place> places(PartsOf partsOf) {
    std::vector<Place> out{ {} };
    for (size_t i = 0; i < out.size(); ++i)
        for (const Part& q : partsOf(out[i].sheet))
            if (isBlock(q) && out.size() < 2000) out.push_back({ out[i].prefix + q.comp.id + ".", q.comp.subckt });
    return out;
}

}  // namespace

std::vector<std::string> Editor::instances() const {
    std::vector<std::string> out;
    for (const Place& at : places([&](const std::string& s) -> const std::vector<Part>& { return p->partsOf(s); }))
        if (at.sheet == sheet()) out.push_back(at.prefix);
    return out;
}

std::vector<std::string> Editor::probeIds() const {
    std::vector<std::string> out;
    for (const Place& at : places([&](const std::string& s) -> const std::vector<Part>& { return p->partsOf(s); }))
        for (const Part& q : p->partsOf(at.sheet))
            if (q.type == Part::Type::Probe) out.push_back(at.prefix + q.comp.id);
    return out;
}

bool Editor::show(const std::vector<std::string>& ids) {
    const std::vector<SheetStep> to = p->steps(ids);
    p->goTo(to);
    return to.size() == ids.size();
}

bool Editor::locate(const std::vector<std::string>& ids) const {
    if (ids.empty()) return false;
    const std::vector<std::string> blocks(ids.begin(), ids.end() - 1);
    const std::vector<SheetStep> to = p->steps(blocks);
    if (to.size() != blocks.size()) return false;
    for (const Part& q : p->partsOf(to.empty() ? std::string() : to.back().sheet))
        if (q.comp.id == ids.back()) return true;
    return false;
}

std::vector<std::string> Editor::sheetNames() const {
    std::vector<std::string> out;
    for (const Sheet& sh : p->doc.sheets)
        if (!sh.name.empty()) out.push_back(sh.name);
    return out;
}

Part Editor::blockGhost(const std::string& sheet) const {
    Schematic one;
    one.sheets.push_back({ sheet, p->partsOf(sheet), {} });
    Part b;
    b.comp.type = "X";
    b.comp.model = "sheet";
    b.comp.subckt = sheet;
    one.parts.push_back(std::move(b));
    refreshBlocks(one);
    return one.parts[0];
}

bool Editor::renameSheet(const std::string& from, const std::string& to, std::string& error) {
    Impl& I = *p;
    if (from == to) return true;
    error = checkLabelName(to).empty() && busNets(to).empty() ? "" : "A sheet's name has only letters, digits, _ + and -";
    if (error.empty() && findSheet(I.doc, to) != nullptr) error = "Another sheet is named " + to;
    for (const SheetStep& s : I.path)
        if (error.empty() && s.sheet == from) error = "The sheet holds itself";
    if (!error.empty()) return false;
    I.preEdit = I.doc;
    const auto follow = [&](std::vector<Part>& parts) {
        for (Part& q : parts)
            if (isBlock(q) && q.comp.subckt == from) q.comp.subckt = to;
    };
    follow(I.doc.parts);
    for (Sheet& sh : I.doc.sheets) {
        follow(sh.parts);
        if (sh.name == from) sh.name = to;
    }
    ++I.structureRev;
    I.pushUndo();
    return true;
}

}  // namespace ohm
