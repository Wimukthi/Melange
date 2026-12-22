// src/app/app_component.cpp - the component editor at work: opened empty or on a part, its model pasted, read or typed,
// its pins named and moved, and the result saved as a library file and used.
#include "app_internal.h"
#include "component_geom.h"
#include "help_text.h"
#include "editor_internal.h"
#include "../core/answer.h"
#include "../core/spice.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>

namespace ohm {

namespace {

std::string trimmed(std::string t) {
    while (!t.empty() && std::isspace(static_cast<unsigned char>(t.back()))) t.pop_back();
    while (!t.empty() && std::isspace(static_cast<unsigned char>(t.front()))) t.erase(t.begin());
    return t;
}

/// The .model line of a diode or transistor as it is set now.
std::string modelLineOf(const Component& part, const std::string& name) {
    Circuit c;
    Component one = part;
    const TypeInfo* ti = findType(one.type);
    if (ti == nullptr) return {};
    one.id = ti->idPrefix + "1";
    one.model = name;
    one.nodes.clear();
    for (size_t k = 0; k < ti->pins.size(); ++k) one.nodes.push_back(k + 1 == ti->pins.size() ? "0" : "n" + std::to_string(k));
    c.components = { one };
    std::istringstream in(writeSpice(c, {}, "part"));
    std::string out;
    bool inModel = false;
    for (std::string line; std::getline(in, line);) {
        inModel = line.rfind(".model", 0) == 0 || (inModel && !line.empty() && line[0] == '+');
        if (inModel) out += line + "\n";
    }
    return out;
}

/// A free name for one's own version: "TL072_mine", then "TL072_mine2".
std::string mineOf(const std::string& name, const Library& lib) {
    std::string clean;
    for (const char c : name) clean += std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '+' ? c : '_';
    for (int n = 1;; ++n) {
        const std::string s = clean + "_mine" + (n == 1 ? "" : std::to_string(n));
        if (lib.subckt(s) == nullptr && lib.model(s) == nullptr) return s;
    }
}

EditHelp helpFor(const std::string& key, const ComponentDraft& d) {
    EditHelp h;
    if (key == "name") {
        h.title = "Name";
        h.hint = "What Find part and the drawing call it, usually the part number. Letters, digits, _ + and -.";
        h.examples = { { "OPA1656", "an op-amp's part number" }, { "Relay_12V", "words joined with _" } };
    } else if (key == "note") {
        h.title = "What it is, in a line";
        h.hint = "Shown beside the name in Find part, where its words are searched too.";
        h.examples = { { "Audio op-amp, 53 MHz, 24 V/us", "what it is and its main figures" } };
    } else if (key.rfind("label:", 0) == 0) {
        const size_t k = static_cast<size_t>(std::atoi(key.c_str() + 6));
        h.title = "The name of pin " + (k < d.pins.size() ? d.pins[k] : "");
        h.hint = "As the datasheet calls it. It is only what the symbol shows; the model keeps its own name.";
        h.examples = { { "IN+", "an input" }, { "V+", "the positive supply" } };
    } else {
        h.title = "Pin number";
        h.hint = "The number of this pin on the package, from the datasheet's pin drawing. It may stay empty.";
        h.examples = { { "3", "" }, { "1,5", "" } };
        h.examples.pop_back();
    }
    return h;
}

}  // namespace

void FrameDesk::newComponent(App& a, const std::string& name) {
    a.closeDialogs();
    a.captureLost();
    a.ui.menu.open = false;
    a.ui.mode = Mode::Select;
    ComponentForm& f = a.ui.component;
    if (!f.part.empty()) f = ComponentForm{};   // what was begun on a part belongs to that part
    f.open = true;
    if (f.d.text.empty() && !f.values) readComponent(f.d);
    if (!name.empty() && componentNameError(name).empty()) f.d.name = name;
    formSays(a);
    a.dirtyPicture_ = true;
}

void FrameDesk::formSays(App& a) {
    ComponentForm& f = a.ui.component;
    f.says.clear();
    if (f.d.name.empty()) return;
    if (!a.host_.modelText(Host::ModelFrom::Own, f.d.name).empty()) f.says = "You have a component " + f.d.name + " already: saving replaces it";
    else if (a.ed.library().subckt(f.d.name) != nullptr || a.ed.library().model(f.d.name) != nullptr)
        f.says = "There is a part " + f.d.name + " in the library already: yours will be used instead of it";
}

void FrameDesk::editComponent(App& a, int part) {
    if (part < 0 || part >= static_cast<int>(a.ed.doc().parts.size())) return;
    const Component c = a.ed.doc().parts[static_cast<size_t>(part)].comp;
    if (!ed::hasModel(c)) return;
    ComponentDraft d;
    const std::string name = c.type == "X" ? c.subckt : c.model;
    if (!name.empty()) d.text = a.host_.modelText(Host::ModelFrom::Own, name);
    if (!d.text.empty()) {
        d.name = name;
    } else {
        const std::string& note = a.ed.library().note(name);
        if (!note.empty()) d.text = "* " + note + "\n";
        if (c.type == "X") {
            for (const Subcircuit& s : a.ed.doc().subckts)
                if (s.name == a.ed.library().subckt(name)->name) d.text += s.text;
        } else {
            d.text += modelLineOf(c, name.empty() ? "D1" : name);
        }
        d.name = mineOf(name.empty() ? c.type : name, a.ed.library());
    }
    a.ui.component = ComponentForm{};
    a.ui.component.d = std::move(d);
    a.ui.component.values = false;
    readComponent(a.ui.component.d);
    recognizeValues(a.ui.component);
    checkValues(a.ui.component, &a.jobs_);
    newComponent(a, "");
    a.ui.component.part = c.id;
}

/// Another text: what was made for the last one goes, but a name typed before any model stays.
void FrameDesk::formText(App& a, const std::string& text, bool fresh) {
    ComponentForm& f = a.ui.component;
    const bool first = f.d.text.empty();
    f.d.text = tidySpiceText(text);
    if (f.d.text.size() > 1000000) f.d.text.resize(1000000);
    if (fresh) {
        f.d.chosen = 0;
        f.d.note.clear();
        if (!first) f.d.name.clear();
        f.d.pins.clear();
        f.textTop = f.top = 0;
    }
    if (fresh) {
        f.values = f.drawing = f.answered = f.ask = false;
        f.problems.clear();
        f.told.clear();
        f.picked = -1;
        f.hand.clear();
        f.d.kind.clear();
        f.d.given.clear();
    }
    readComponent(f.d);
    if (fresh) recognizeValues(f);
    checkValues(f, &a.jobs_);
    formSays(a);
    a.dirtyPicture_ = true;
}

void FrameDesk::formEdit(App& a, const std::string& key) {
    const ComponentGeom g = componentGeom(a.ui);
    const ComponentDraft& d = a.ui.component.d;
    if (key == "part") {   // its name, on the page for an AI chat
        for (const Button& b : g.buttons)
            if (b.key == key) a.openEdit(kSettingEdit, "comp:part", b.r, d.name, helpFor("name", d)), a.ui.edit.input = b.r, a.host_.showEdit(b.r, d.name);
        return;
    }
    if (key == "text") {
        a.ui.editPart = kSettingEdit;
        a.ui.editKey = "comp:text";
        a.ui.edit = EditHelp{};
        a.ui.edit.anchor = a.ui.edit.input = g.text;
        a.host_.showText(g.text, d.text);
        a.dirtyPicture_ = true;
        return;
    }
    for (const Button& b : g.buttons) {
        if (b.kind != "box" || b.key != key) continue;
        if (formValueEdit(a, b) || aiEdit(a, b)) return;
        const size_t colon = key.find(':');
        const size_t k = colon == std::string::npos ? 0 : static_cast<size_t>(std::atoi(key.c_str() + colon + 1));
        const std::string now = key == "name" ? d.name : key == "note" ? d.note : key[0] == 'l' ? d.drawing.pins[k].label : d.drawing.pins[k].number;
        a.openEdit(kSettingEdit, "comp:" + key, b.r, now, helpFor(key, d));
        a.ui.edit.input = colon == std::string::npos ? valueBox(b.r) : b.r;
        if (colon == std::string::npos) a.ui.edit.input.x0 = b.r.x0 + 84;
        a.host_.showEdit(a.ui.edit.input, now);
        return;
    }
}

void FrameDesk::formTyped(App& a, const std::string& key, const std::string& raw) {
    ComponentDraft& d = a.ui.component.d;
    a.dirtyPicture_ = true;
    if (key == "text") {
        formText(a, raw, d.text.empty());
        return;
    }
    const std::string text = trimmed(raw);
    if (aiTyped(a, key, text)) return;
    const size_t colon = key.find(':');
    if (key == "name" || key == "part") {
        if (const std::string wrong = componentNameError(text); !wrong.empty()) return a.say(wrong, true);
        d.name = text;
        if (a.ui.component.values && !d.kind.empty()) makeFromValues(a.ui.component);
        formSays(a);
    } else if (key == "note") {
        d.note = text.substr(0, 120);
    } else if (key.rfind("value:", 0) == 0 || key.rfind("page:", 0) == 0) {
        formValue(a, key, text);
    } else if (colon != std::string::npos) {
        const size_t k = static_cast<size_t>(std::atoi(key.c_str() + colon + 1));
        if (k >= d.drawing.pins.size()) return;
        if (const std::string wrong = pinTextError(text); !wrong.empty()) return a.say(wrong, true);
        if (key[0] == 'l') d.drawing.pins[k].label = text.empty() ? d.pins[k] : text;
        else d.drawing.pins[k].number = text;
    }
}

void FrameDesk::formDo(App& a, const std::string& key) {
    ComponentForm& f = a.ui.component;
    ComponentDraft& d = f.d;
    a.ui.message.clear();
    a.ui.messageIsError = false;
    const auto take = [&](Host::ModelFrom from, const char* none) {
        const std::string text = a.host_.modelText(from, "");
        if (looksLikeAnswer(text) || (a.ui.component.ask && from == Host::ModelFrom::Clipboard)) {
            formAnswer(a, text);
        } else if (text.empty()) {
            if (none != nullptr) a.say(none, true);
        } else {
            formText(a, text, true);
        }
    };
    if (formAsk(a, key) || formAi(a, key) || formKind(a, key) || formDrawing(a, key)) return;
    if (key == "paste") take(Host::ModelFrom::Clipboard, "There is no text to paste: copy the model first");
    else if (key == "file") take(Host::ModelFrom::File, nullptr);
    else if (key == "example") take(Host::ModelFrom::Example, "The example is missing: lib\\New component.txt beside Melange.exe");
    else if (key == "before" || key == "after" || key.rfind("pick:", 0) == 0) {
        d.chosen = key == "before" ? d.chosen - 1 : key == "after" ? d.chosen + 1 : std::atoi(key.c_str() + 5);
        d.name.clear();
        d.note.clear();
        d.pins.clear();
        f.top = 0;
        readComponent(d);
        formSays(a);
    } else if (key == "which") {
        a.ui.menu = ContextMenu{};
        for (const Button& b : componentGeom(a.ui).buttons)
            if (b.key == "which") a.ui.menu.x = b.r.x0, a.ui.menu.y = b.r.y1;
        const int from = std::max(0, d.chosen - 10);
        for (int k = from; k < std::min(from + 22, static_cast<int>(d.choices.size())); ++k) {
            MenuItem it;
            it.label = d.choices[static_cast<size_t>(k)];
            it.cmd = "form:pick:" + std::to_string(k);
            it.checked = k == d.chosen;
            a.ui.menu.items.push_back(it);
        }
        a.ui.menu.hot = -1;
        a.ui.menu.open = true;
    } else if (key == "box") {
        if (d.drawing.shape == ChipDrawing::Shape::Amp) d.drawing.shape = ChipDrawing::Shape::Box;
    } else if (key == "amp") {
        ChipDrawing t = d.drawing;
        if (const std::string wrong = ampDrawing(d.pins, t); !wrong.empty()) a.say(wrong, true);
        else d.drawing = t;
    } else if (key == "arrange") {
        std::vector<std::string> names;
        for (const PinSpot& p : d.drawing.pins) names.push_back(p.label);
        ChipDrawing t = guessDrawing(names);
        for (size_t k = 0; k < names.size(); ++k) t.pins[k].number = d.drawing.pins[k].number;
        d.drawing = t;
    } else if (key.rfind("side:", 0) == 0) {
        const size_t k = static_cast<size_t>(std::atoi(key.c_str() + 5));
        if (k >= d.drawing.pins.size()) return;
        const PinSpot p = d.drawing.pins[k];
        if (d.drawing.shape == ChipDrawing::Shape::Amp && p.side == 'L' && p.slot == 0) {
            movePin(d.drawing, k, 'L', 1);
        } else {
            const std::string order = d.pins.size() == 3 && d.drawing.shape == ChipDrawing::Shape::Amp ? "LR" : "LTRB";
            movePin(d.drawing, k, order[(order.find(p.side) + 1) % order.size()], d.drawing.shape == ChipDrawing::Shape::Amp ? 0 : 99);
        }
    } else if (key == "clear") {
        const bool values = f.values, drawing = f.drawing, ask = f.ask;
        const std::vector<FormSheet> sheets = f.sheets;
        f = ComponentForm{};
        f.open = true;
        f.values = values;
        f.drawing = drawing;
        f.ask = ask;
        f.sheets = sheets;
        if (!values) readComponent(d);
    } else if (key == "close") {
        a.closeDialogs();
    } else if (key == "save") {
        formSave(a);
    }
}

void FrameDesk::formSave(App& a) {
    ComponentForm& f = a.ui.component;
    if (f.values && f.d.kind.empty()) return a.say(f.ask ? "There is no answer yet" : "Choose first what it is", true);
    if (f.drawing && f.d.text.empty()) return a.say("Choose first the drawing it is made from", true);
    if (!f.d.ready()) return a.say(f.d.error, true);
    if (const std::string wrong = componentNameError(f.d.name); !wrong.empty()) return a.say(wrong, true);
    const std::string name = f.d.name, type = f.d.type, part = f.part, text = savedText(f);
    const Library check = readLibrary(text);   // as it will be read at the next start
    if (check.subckt(name) == nullptr && check.model(name) == nullptr) return a.say(check.warnings.empty() ? "Melange cannot read what it would save" : check.warnings.back(), true);
    if (const std::string wrong = a.host_.saveComponent(name, text); !wrong.empty()) return a.say(wrong, true);
    const int pins = static_cast<int>(f.d.pins.size());
    a.closeDialogs();
    f = ComponentForm{};
    const int renewed = a.ed.renewComponent(name);
    if (!part.empty()) {
        for (size_t k = 0; k < a.ed.doc().parts.size(); ++k)
            if (a.ed.doc().parts[k].comp.id == part) {
                std::string error;
                if (!a.ed.setField(static_cast<int>(k), "model", name, error)) return a.sync(), a.say(error, true);
                a.ed.selectPart(static_cast<int>(k));
                break;
            }
        a.sync();
        tell(a, "Saved " + name + "; " + part + " uses it now");
        return;
    }
    if (renewed > 0) a.sync();
    enterPlace(a, Part::Type::Component, type);
    a.ui.placeModel = name;
    if (type == "X") a.ui.placePins = pins;
    tell(a, "Saved " + name + ". Click in the drawing to place it; from now on Find part (Ctrl+F) finds it.");
}

bool FrameDesk::formPress(App& a, MouseButton b, float x, float y) {
    if (!a.ui.component.open) return false;
    a.dirtyPicture_ = true;
    const ComponentGeom g = componentGeom(a.ui);
    std::string at;
    for (const Button& bt : g.buttons)
        if (bt.r.has(x, y)) at = bt.key;
    if (g.text.has(x, y)) at = "text";
    if (a.ui.editPart >= 0 && a.ui.editKey == "comp:" + at) return true;   // the edit box has it
    if (a.ui.editPart >= 0) a.editCancelled();
    if (b != MouseButton::Left) return true;
    if (at == "text") {
        formEdit(a, at);
        return true;
    }
    for (const Button& bt : g.buttons)
        if (bt.key == at && !at.empty()) {
            if (bt.kind == "box") formEdit(a, at);
            else if (bt.enabled) formDo(a, at);
            else if (!bt.tip.empty()) at == "save" ? formSave(a) : a.say(bt.tip, true);
            return true;
        }
    if (const int pin = componentPinAt(a.ui, g, x, y); pin >= 0) {
        ComponentForm& f = a.ui.component;
        f.drag = pin;
        f.scale = g.scale, f.cx = g.cx, f.cy = g.cy;
        a.ui.settings.drag = kPinDrag;
    }
    return true;   // a click beside the window does nothing: what is typed must not go by a slip
}

bool FrameDesk::formMove(App& a, float x, float y, bool done) {
    ComponentForm& f = a.ui.component;
    if (f.drag < 0) return false;
    a.dirtyPicture_ = true;
    if (done) {
        f.drag = -1;
        a.ui.settings.drag = 0;
        return true;
    }
    const PinSpot& p = f.d.drawing.pins[static_cast<size_t>(f.drag)];
    const auto [side, slot] = componentPlaceAt(a.ui, x, y);
    if (side != p.side || slot != p.slot) movePin(f.d.drawing, static_cast<size_t>(f.drag), side, slot);
    return true;
}

bool FrameDesk::formWheel(App& a, float x, float y, int steps) {
    ComponentForm& f = a.ui.component;
    if (!f.open) return false;
    if (a.ui.editPart >= 0) return true;
    const ComponentGeom g = componentGeom(a.ui);
    if (g.text.has(x, y)) f.textTop = std::clamp(f.textTop - 3 * steps, 0, std::max(0, static_cast<int>(std::count(f.d.text.begin(), f.d.text.end(), '\n')) - 3));
    else if (f.ask && x < g.preview.x0) return true;
    else if (f.values && x < g.preview.x0) f.valueTop = std::clamp(g.valueTop - steps, 0, g.valueLast);
    else if (f.drawing && x < g.preview.x0) f.textTop = std::clamp(f.textTop - steps, 0, std::max(0, static_cast<int>(f.sheets.size()) - 2));
    else f.top = std::clamp(g.top - steps, 0, std::max(0, static_cast<int>(f.d.pins.size()) - g.capacity));
    a.dirtyPicture_ = true;
    return true;
}

}  // namespace ohm
