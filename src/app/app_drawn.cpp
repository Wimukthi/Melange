// src/app/app_drawn.cpp - the component editor filled in from a drawing: a sheet of the document, its main drawing, or
// the selected parts, whose connections to the rest become the pins.  The drawing itself stays as it is.
#include "app_internal.h"
#include "component_geom.h"
#include "editor_internal.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <set>

namespace ohm {

namespace {

FormSheet sheetOf(const Schematic& s, const std::string& name, const std::string& label) {
    FormSheet f;
    f.name = name;
    f.label = label;
    f.pins = drawnPorts(s, name);
    f.text = drawnComponent(s, name, "PART", f.error);
    if (!f.text.empty()) {   // a bus is several pins
        ComponentDraft d;
        d.text = f.text;
        readComponent(d);
        f.pins = static_cast<int>(d.pins.size());
    }
    return f;
}

/// "Low-pass filter" -> "Low-pass_filter".
std::string nameFrom(const std::string& text) {
    std::string s;
    for (const char c : text.substr(0, 32)) s += std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '+' ? c : '_';
    while (!s.empty() && s.back() == '_') s.pop_back();
    return componentNameError(s).empty() ? s : std::string();
}

}  // namespace

void drawnSheets(ComponentForm& f, const Schematic& whole) {
    std::erase_if(f.sheets, [](const FormSheet& q) { return q.name != "\n"; });
    for (const Sheet& s : whole.sheets) f.sheets.push_back(sheetOf(whole, s.name, "Sheet " + s.name));
    if (std::any_of(whole.parts.begin(), whole.parts.end(), [](const Part& p) { return p.type == Part::Type::Component; })) f.sheets.push_back(sheetOf(whole, "", "The main drawing"));
}

void useSheet(ComponentForm& f, int i, const std::string& title) {
    const FormSheet q = f.sheets[static_cast<size_t>(i)];
    const std::string typed = f.d.text.empty() ? f.d.name : "";   // before a drawing was chosen
    f.d = ComponentDraft{};
    f.d.text = tidySpiceText(q.text);
    readComponent(f.d);
    f.values = false;
    f.drawing = true;
    f.picked = i;
    f.top = 0;
    f.hand.clear();
    f.checks.clear();
    f.d.name = !typed.empty() ? typed : q.name.empty() ? nameFrom(title) : q.name == "\n" ? "" : nameFrom(q.name);
    f.d.note = q.name.empty() ? title : title.empty() || q.name == "\n" ? "" : q.name + " of " + title;
}

bool FrameDesk::formDrawing(App& a, const std::string& key) {
    ComponentForm& f = a.ui.component;
    if (key == "drawing") {
        if (!f.values && f.drawing) return true;
        if (f.values) formKind(a, "spice");
        f.drawing = true;
        f.picked = -1;
        f.textTop = 0;
        drawnSheets(f, a.ed.whole());
        return true;
    }
    if (key.rfind("sheet:", 0) != 0) return false;
    const size_t i = static_cast<size_t>(std::atoi(key.c_str() + 6));
    if (i >= f.sheets.size()) return true;
    useSheet(f, static_cast<int>(i), a.ed.whole().title);
    a.dirtyPicture_ = true;
    formSays(a);
    return true;
}

void FrameDesk::componentOfSelection(App& a) {
    const std::vector<int>& parts = a.ed.selectedParts();
    if (parts.empty()) return;
    const Part one = a.ed.doc().parts[static_cast<size_t>(parts[0])];
    ComponentForm fresh;
    fresh.values = false;
    fresh.drawing = true;
    const bool block = parts.size() == 1 && isBlock(one);
    if (!block) {   // as "Make a sheet of these" would do it, on a copy
        Editor copy;
        copy.setLibrary(a.ed.library());
        copy.load(a.ed.doc());
        copy.selectThese(parts, a.ed.selectedWires());
        FormSheet q;
        std::set<std::string> had;
        for (const std::string& s : copy.sheetNames()) had.insert(s);
        if (copy.makeSheet(q.error)) {
            for (const std::string& s : copy.sheetNames())
                if (had.count(s) == 0) q = sheetOf(copy.whole(), s, "");
            if (q.pins == 0 && q.text.empty()) q.error = "These parts are connected to nothing else, so there is nothing that could be a pin: put a port (key Z) on each wire that is to be one";
        }
        if (q.text.empty()) return a.say(q.error, true);
        q.name = "\n";
        q.label = "The parts you selected";
        fresh.sheets.push_back(q);
    }
    a.ui.component = fresh;
    ComponentForm& f = a.ui.component;
    drawnSheets(f, a.ed.whole());
    newComponent(a, "");
    for (size_t i = 0; i < f.sheets.size(); ++i)
        if (f.sheets[i].name == (block ? one.comp.subckt : "\n")) {
            if (f.sheets[i].text.empty()) return a.say(f.sheets[i].error, true);
            formDrawing(a, "sheet:" + std::to_string(i));
            return;
        }
}

}  // namespace ohm
