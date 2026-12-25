// src/app/app_finder.cpp - the two dialogs drawn over the window: the part search (Ctrl+F or /), which places what is
// chosen and is also the model picker of a semiconductor or a subcircuit, and the waveform editor of a source.  While
// one is open every click and key is its own; a click beside it or Escape closes it.
#include "app_internal.h"

#include "editor_internal.h"

#include <algorithm>
#include <cmath>

namespace ohm {

bool App::dialogOpen() const { return ui.finder.open || ui.gallery.open || ui.component.open || ui.settings.open || ui.aboutOpen || sourcePart(ui, ed) >= 0; }

void App::closeDialogs() {
    if (ui.editPart >= 0) editCancelled();
    ui.finder = Finder{};
    ui.gallery.open = ui.gallery.drag = false;
    ui.component.open = false;
    ui.component.drag = -1;
    ui.sourceOpen = false;
    ui.settings.open = false;
    ui.aboutOpen = false;
    ui.settings.drag = 0;
    ui.settings.back = false;
    dirtyPicture_ = true;
}

void App::openFinder(int part, const std::string& text) {
    if (part >= 0 && (part >= static_cast<int>(ed.doc().parts.size()) || !ed::hasModel(ed.doc().parts[static_cast<size_t>(part)].comp))) return;
    closeDialogs();
    captureLost();   // no drag goes on under it
    ui.menu.open = false;
    ui.mode = Mode::Select;
    ui.wireStarted = false;
    ui.finder.open = true;
    ui.finder.text = text;
    if (part >= 0) {
        ed.selectPart(part);
        ui.finder.part = ed.doc().parts[static_cast<size_t>(part)].comp.id;
    }
    findAgain();
}

/// The part whose model is being picked, -1 when the search places parts.
int App::finderPart() const {
    for (size_t k = 0; k < ed.doc().parts.size(); ++k)
        if (!ui.finder.part.empty() && ed.doc().parts[k].comp.id == ui.finder.part) return static_cast<int>(k);
    return -1;
}

void App::findAgain() {
    const int part = finderPart();
    const Component* c = part >= 0 ? &ed.doc().parts[static_cast<size_t>(part)].comp : nullptr;
    ui.finder.rows = finderRows(ed.library(), c, ui.finder.text, ed.sheetNames());
    FrameDesk::assistFind(*this);
    ui.finder.hot = ui.finder.rows.empty() ? -1 : 0;
    ui.finder.top = 0;
    FinderRow make;   // last, so alone when nothing matches
    make.type = kNewComponentRow;
    make.label = "New component\xE2\x80\xA6";
    make.detail = "Not in the list? Make it from its SPICE model";
    ui.finder.rows.push_back(make);
    ui.finder.hot = 0;
    if (c != nullptr && ui.finder.text.empty())   // the model it has now
        for (size_t k = 0; k < ui.finder.rows.size(); ++k)
            if (ui.finder.rows[k].type != kNewComponentRow && ui.finder.rows[k].model == (c->type == "X" ? c->subckt : c->model)) ui.finder.hot = static_cast<int>(k);
    showHot();
    dirtyPicture_ = true;
}

void App::showHot() {   // the highlighted row in view
    Finder& f = ui.finder;
    const int cap = finderGeom(ui).capacity;
    if (f.hot >= 0) f.top = std::clamp(f.top, std::max(0, f.hot - cap + 1), f.hot);
}

void App::finderTake(int index) {
    if (index < 0 || index >= static_cast<int>(ui.finder.rows.size())) return;
    const FinderRow r = ui.finder.rows[static_cast<size_t>(index)];
    const bool picks = !ui.finder.part.empty();
    const int part = finderPart();
    const std::string typed = ui.finder.text;
    closeDialogs();
    if (r.type == kBlockRow) return FrameDesk::assistTakeBlock(*this, r.model, typed);
    if (r.type == kNewComponentRow) {
        FrameDesk::newComponent(*this, typed);
        if (part >= 0) ui.component.part = ed.doc().parts[static_cast<size_t>(part)].comp.id;
        return;
    }
    if (picks) {
        std::string error;
        if (part < 0) return;
        if (ed.setField(part, "model", r.model.empty() ? "none" : r.model, error)) sync();
        else say(error, true);
        return;
    }
    enterPlace(*this, r.what, r.type);
    ui.placeModel = r.model;
    if (!r.model.empty()) ui.placePins = r.pins;
}

void App::character(unsigned c) {
    if (ui.editPart >= 0 || c < 32 || c == 127 || (c >= 0xD800 && c < 0xE000)) return;
    if (!ui.finder.open && !ui.gallery.open) {
        if (c == '/' && !dialogOpen() && !ui.menu.open && drag_ == DragKind::None) openFinder(-1);
        return;
    }
    std::string t = ui.gallery.open ? ui.gallery.text : ui.finder.text;
    if (t.size() > 60) return;
    if (c < 0x80) {
        t += static_cast<char>(c);
    } else if (c < 0x800) {
        t += static_cast<char>(0xC0 | (c >> 6));
        t += static_cast<char>(0x80 | (c & 0x3F));
    } else {
        t += static_cast<char>(0xE0 | ((c >> 12) & 0x0F));
        t += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        t += static_cast<char>(0x80 | (c & 0x3F));
    }
    dirtyPicture_ = true;
    if (ui.gallery.open) return FrameDesk::galleryText(*this, t);
    ui.finder.text = t;
    findAgain();
}

bool App::dialogKey(int k, Mods m) {
    Finder& f = ui.finder;
    dirtyPicture_ = true;
    if (ui.menu.open) {   // the list under one of its boxes
        (void)FrameDesk::menuKey(*this, k);
        return true;
    }
    if (ui.component.open && m.ctrl && k == 'V') {
        FrameDesk::formDo(*this, "paste");
        return true;
    }
    if (k == kEscape) {
        FrameDesk::settingsDone(*this);
        return true;
    }
    if (ui.gallery.open) {
        FrameDesk::galleryKey(*this, k, m);
        return true;
    }
    if (!f.open) {   // the waveform editor: Enter is Done, undo and redo work
        if (ui.component.open) return true;
        if (k == kEnter) closeDialogs();
        else if (ui.settings.open || ui.aboutOpen) return true;
        else if (m.ctrl && (k == 'Z' || k == 'Y')) command(k == 'Z' ? Act::Undo : Act::Redo);
        return true;
    }
    const int n = static_cast<int>(f.rows.size());
    if (k == kEnter) {
        finderTake(f.hot);
    } else if ((k == kDown || k == kUp) && n > 0) {
        f.hot = ((f.hot + (k == kDown ? 1 : -1)) % n + n) % n;
        showHot();
    } else if (k == kBackspace && !f.text.empty()) {
        while (!f.text.empty() && (static_cast<unsigned char>(f.text.back()) & 0xC0) == 0x80) f.text.pop_back();
        if (!f.text.empty()) f.text.pop_back();
        if (m.ctrl) f.text.clear();
        findAgain();
    } else if (m.ctrl && k == 'F') {
        f.text.clear();
        findAgain();
    }
    return true;
}

void App::dialogDown(MouseButton b, float x, float y) {
    dirtyPicture_ = true;
    if (ui.menu.open && menuDown(b, x, y)) return;
    if (FrameDesk::formPress(*this, b, x, y)) {
        swallowDouble_ = !ui.component.open;   // Save twice must not also place it
        return;
    }
    if (ui.settings.open || ui.aboutOpen) {
        settingsPress(b, x, y);
        swallowDouble_ = !ui.settings.open && !ui.aboutOpen;   // Done twice must not reach what is under it
        return;
    }
    if (ui.gallery.open) {
        FrameDesk::galleryPress(*this, b, x, y);
        swallowDouble_ = !ui.gallery.open;   // as for a row below
        return;
    }
    if (ui.finder.open) {
        if (!finderGeom(ui).box.has(x, y)) {
            closeDialogs();
        } else if (b == MouseButton::Left && finderRowAt(ui, x, y) >= 0) {
            finderTake(finderRowAt(ui, x, y));
            swallowDouble_ = true;   // a double click on a row must not also place the part under it
        }
        return;
    }
    const SourceGeom g = sourceGeom(ui, ed);
    if (!g.box.has(x, y)) {
        closeDialogs();
        return;
    }
    for (const Button& bt : g.buttons) {
        if (!bt.r.has(x, y)) continue;
        if (bt.act == Act::Field && ui.editPart >= 0 && ui.editKey == bt.key) return;   // the edit box has it
        if (ui.editPart >= 0) editCancelled();
        if (b != MouseButton::Left) return;
        if (bt.act == Act::CloseDialog) {
            closeDialogs();
        } else if (bt.act == Act::Field) {
            pressField(bt.key);
        } else if (bt.act == Act::PickWave) {
            std::string error;
            if (ed.setField(g.part, "wave", bt.key, error)) sync();
            else say(error, true);
        }
        return;
    }
    if (ui.editPart >= 0) editCancelled();
}

void App::dialogWheel(float x, float y, double notches) {
    wheelRest_ += notches;
    const int steps = static_cast<int>(std::lround(wheelRest_));
    wheelRest_ -= steps;
    if (steps == 0) return;
    dirtyPicture_ = true;
    if (ui.menu.open) return FrameDesk::menuWheel(*this, x, y, steps);
    if (FrameDesk::formWheel(*this, x, y, steps)) return;
    if (ui.gallery.open) return FrameDesk::galleryWheel(*this, x, y, steps);
    if (ui.settings.open || ui.aboutOpen) {
        settingsWheel(x, y, steps);
        return;
    }
    if (ui.finder.open) {
        const int n = static_cast<int>(ui.finder.rows.size()), cap = finderGeom(ui).capacity;
        ui.finder.top = std::clamp(ui.finder.top - steps, 0, std::max(0, n - cap));
        if (const int at = finderRowAt(ui, x, y); at >= 0) ui.finder.hot = at;
        return;
    }
    const SourceGeom g = sourceGeom(ui, ed);
    for (const Button& b : g.buttons)
        if (b.act == Act::Field && b.r.has(x, y)) {
            ed.stepField(g.part, b.key, steps);
            sync();
            return;
        }
}

bool App::editPartAt(float x, float y) {
    if (ui.view.probing && tabShown(ui, Tab::Results)) return false;
    const Hit h = ed.hit(ui.toGrid(x, y));
    if (h.type != Hit::Type::Part && h.type != Hit::Type::Pin) return false;
    const Part& p = ed.doc().parts[static_cast<size_t>(h.index)];
    if (p.type != Part::Type::Component) return false;
    if (isBlock(p)) {
        std::vector<std::string> ids = ed.path();
        ids.push_back(p.comp.id);
        goSheet(ids);
        return true;
    }
    if (p.comp.type == "V" || p.comp.type == "I") {
        ed.selectPart(h.index);
        openSource();
        return true;
    }
    if (!ed.programOf(h.index).empty()) return ed.selectPart(h.index), CodeDesk::open(*this, h.index);
    if (!ed::hasModel(p.comp)) return false;
    openFinder(h.index);
    return true;
}

void App::openSource() {
    closeDialogs();
    captureLost();
    ui.menu.open = false;
    ui.sourceOpen = true;
    if (sourcePart(ui, ed) < 0) ui.sourceOpen = false;
    else ui.mode = Mode::Select;
}

}  // namespace ohm
