// src/app/code_files.cpp - the program editor's Open and Save as, and an Arduino sketch opened from a file or dropped on
// the window: it goes into the chip that is meant, or into a new Arduino Uno.
#include "app_internal.h"
#include "../core/sch_code.h"
#include "../core/sch_sketch.h"

#include <algorithm>
#include <cmath>
#include <fstream>

namespace ohm {

namespace {

/// The chip a sketch is for: the selected one, else the only one of the sheet; -1 for none.
int chipFor(const Editor& ed) {
    std::vector<int> chips;
    const std::vector<int> selected = ed.selectedParts();
    for (size_t k = 0; k < ed.doc().parts.size(); ++k) {
        const Part& p = ed.doc().parts[k];
        if (p.type != Part::Type::Component || microOf(ed.doc(), p.comp) == nullptr) continue;
        if (std::find(selected.begin(), selected.end(), static_cast<int>(k)) != selected.end()) return static_cast<int>(k);
        chips.push_back(static_cast<int>(k));
    }
    return chips.size() == 1 ? chips[0] : -1;
}

/// A new Arduino Uno with its ground, right of what is there.
int newUno(App& a) {
    int right = 0, y = 0;
    bool any = false;
    for (const Part& p : a.ed.doc().parts)
        for (const Pt& q : pinPositions(p)) {
            y = any ? std::min(y, q.y) : q.y;
            right = any ? std::max(right, q.x) : q.x;
            any = true;
        }
    const int part = a.ed.place(Part::Type::Component, "X", any ? Pt{ right + 14, y + 8 } : Pt{ 0, 0 }, 0, "Arduino_Uno");
    if (part < 0) return part;
    const Part chip = a.ed.doc().parts[static_cast<size_t>(part)];
    const std::vector<Pt> pins = pinPositions(chip);
    for (size_t k = 0; k < chip.comp.nodes.size() && k < pins.size(); ++k)
        if (chip.comp.nodes[k] == "gnd") a.ed.place(Part::Type::Ground, "", pins[k], 0);
    if (!any) a.eng.setSecondsPerDiv(0.2);   // as fast as a real one: programs wait and blink by the second
    FrameDesk::follow(a);
    fitView(a.ui, a.ed, a.eng);
    return part;
}

std::string partsOf(const Sketch& s) {
    if (s.files.size() < 2) return s.name;
    std::string out = s.name + " with ";
    for (size_t k = 1; k < s.files.size(); ++k) out += (k == 1 ? "" : k + 1 == s.files.size() ? " and " : ", ") + s.files[k];
    return out;
}

}  // namespace

bool CodeDesk::openSketch(App& a, const std::string& path) {
    const Sketch s = readSketch(path);
    if (!s.error.empty()) {
        a.note(LogEntry::Kind::Error, "Program", s.error);
        return false;
    }
    CodeEditor& e = a.ui.code;
    int part = -1;
    if (!e.open) {
        part = chipFor(a.ed);
        if (part < 0) part = newUno(a);
        if (part < 0 || !open(a, part)) {
            a.note(LogEntry::Kind::Error, "Program", "There is no chip for " + s.name + ": place an Arduino first");
            return false;
        }
    }
    ++e.opened;   // to the front
    e.text.setText(s.text);
    e.text.go({ 0, 0 }, false);
    e.top = e.left = 0;
    e.file = s.name;
    check(a);
    const std::string of = partsOf(s);
    if (part < 0) say(e, of + " is in the editor: Upload runs it, Undo brings yours back");   // it was open: the person looks first
    else if (upload(a)) say(e, of + " runs in " + e.id + ". Undo and Upload bring the program before back");
    return true;
}

void CodeDesk::openFile(App& a) {
    const std::string path = FrameDesk::host(a).askSketch();
    if (!path.empty()) (void)openSketch(a, path);
}

void CodeDesk::saveFile(App& a) {
    CodeEditor& e = a.ui.code;
    const std::string path = FrameDesk::host(a).askSaveSketch((e.file.empty() ? "sketch" : e.file) + ".ino");
    if (path.empty()) return;
    const std::string text = e.text.text();
    std::ofstream out(fromUtf8(path), std::ios::binary | std::ios::trunc);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.close();
    if (!out.good()) return say(e, "Cannot save " + path, true);
    const std::string name = baseNameOf(path);
    e.file = name.substr(0, name.rfind('.'));
    say(e, "Saved as " + name + ". The circuit keeps its own copy");
}

}  // namespace ohm
