// src/app/editor_clip.cpp - copy and paste, also from one document into another.
#include "editor_internal.h"

#include <cctype>

namespace ohm {

using ed::addPt;

namespace {

bool sameName(const std::string& a, const std::string& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
           });
}

}  // namespace

void Editor::copy() {
    Impl& I = *p;
    if (I.selParts.empty() && I.selWires.empty()) return;
    I.clip.parts.clear();
    I.clip.wires.clear();
    for (const int i : I.selParts) I.clip.parts.push_back(I.doc.parts[i]);
    for (const int i : I.selWires) I.clip.wires.push_back(I.doc.wires[i]);
    I.clip.sheets = whole().sheets;   // what its blocks and X parts need in another document
    I.clip.subckts = I.doc.subckts;
    I.haveClip = true;
}

void Editor::insert(const Schematic& block, Pt offset) {
    Impl& I = *p;
    Schematic kept = std::exchange(I.clip, block);
    const bool had = std::exchange(I.haveClip, true);
    paste(offset);
    I.clip = std::move(kept);
    I.haveClip = had;
}

void Editor::paste(Pt offset) {
    Impl& I = *p;
    if (!I.haveClip || (I.clip.parts.empty() && I.clip.wires.empty())) return;
    I.preEdit = I.doc;
    const size_t first = I.doc.parts.size();
    for (const Part& src : I.clip.parts) {
        Part np = src;
        np.pos = addPt(np.pos, offset);
        if (isBlock(np)) {
            for (const Sheet& sh : I.clip.sheets)   // its sheet, and every sheet that one holds
                if (sheetHolds(I.clip, np.comp.subckt, sh.name) && findSheet(I.doc, sh.name) == nullptr) I.doc.sheets.push_back(sh);
        } else if (np.comp.type == "X") {
            for (const Subcircuit& d : I.clip.subckts)
                if (sameName(d.name, np.comp.subckt) && std::none_of(I.doc.subckts.begin(), I.doc.subckts.end(), [&](const Subcircuit& h) { return h.name == d.name; }))
                    I.doc.subckts.push_back(d);
        }
        np.comp.id = ed::nextFreeId(I.doc, np.type, np.comp.type);
        I.doc.parts.push_back(std::move(np));
    }
    for (const Wire& w : I.clip.wires) I.doc.wires.push_back({addPt(w.a, offset), addPt(w.b, offset), w.bus});
    I.selParts.clear();
    for (size_t i = first; i < I.doc.parts.size(); ++i) I.selParts.push_back(static_cast<int>(i));
    I.selWires.clear();
    for (size_t i = I.doc.wires.size() - I.clip.wires.size(); i < I.doc.wires.size(); ++i)
        I.selWires.push_back(static_cast<int>(i));
    ++I.structureRev;
    I.pushUndo();
}

}  // namespace ohm
