// src/app/app_input.cpp - the mouse: buttons, selection, moves, box selection, wires, placing,
// panning and zooming.  Every button is found through layout().buttons and acts on the press.  SecondGuard: the
// second tabbed panel plays the scope panel for the events that are its (app_second.cpp).
#include "app_internal.h"
#include "palette.h"
#include "theme.h"

#include <algorithm>
#include <cmath>

namespace ohm {

namespace {

/// Further apart than the travel threshold: a press that did not travel is a click, which moves nothing.
bool travelled(float x0, float y0, float x1, float y1) {
    const float dx = x1 - x0, dy = y1 - y0;
    return dx * dx + dy * dy > kTravelPx * kTravelPx;
}

}  // namespace

void App::wireTo(Vec g) {
    // The first click starts; every further click adds the wire and the next one starts there.
    // A click on a pin, on an existing wire or twice on the same point ends the run; the tool stays.
    const Pt p = snapPt(g);
    if (!ui.wireStarted) {
        ui.wireStarted = true;
        ui.wireStart = p;
    } else {
        const Hit h = ed.hit(g);  // before the wire is added, whose own end sits at this point
        const bool end = h.type == Hit::Type::Pin || h.type == Hit::Type::Wire || p == ui.wireStart;
        ed.addWire(ui.wireStart, p, ui.wireHorizontalFirst, ui.wireBus);
        ui.wireStart = p;
        sync();
        if (end) ui.wireStarted = false;
    }
    dirtyPicture_ = true;
}

void App::mouseDown(MouseButton b, float x, float y, Mods m) {
    SecondGuard second(*this, x, y);
    // One drag at a time; the same button again: its release got lost.
    if (drag_ != DragKind::None) {
        if (b != dragButton_) return;
        captureLost();
    }
    ui.mouseX = x;
    ui.mouseY = y;
    swallowDouble_ = false;
    ui.still = -1e9;   // no tip until the mouse moves again
    if (cardPress(b, x, y)) return;
    if (dialogOpen()) {
        dialogDown(b, x, y);
        return;
    }
    if (ui.menu.open && menuDown(b, x, y)) return;
    // While the edit box is open, a click elsewhere closes it and goes on as a click.
    if (ui.editPart >= 0) {
        bool inside = false;
        for (const Button& bt : layoutUi(ui, ed, eng).buttons)
            if (bt.act == Act::Field && bt.key == ui.editKey && bt.r.has(x, y)) {
                inside = true;
                break;
            }
        if (inside) {
            dirtyPicture_ = true;
            return;
        }
        editCancelled();
    }
    downX_ = x;
    downY_ = y;
    dragButton_ = b;
    lastMove_ = snapPt(ui.toGrid(x, y));
    drag_ = DragKind::Maybe;
    boxAdd_ = m.ctrl || m.shift;  // a box adds; a press that toggled must not be isolated on mouseUp

    // Every button acts on the press.  A disabled button does nothing.
    const UiLayout l = layoutUi(ui, ed, eng);
    for (const Button& bt : l.buttons) {
        if (!bt.r.has(x, y)) continue;
        if (bt.act == Act::Splitter) {
            drag_ = DragKind::Splitter;
            if (!dockOf(bt.key, ui.splitDrag)) ui.splitDrag = Dock::Bottom;
            return;
        }
        if (bt.act == Act::PanelGrip) {   // the panel moves once the mouse has travelled
            drag_ = b == MouseButton::Left ? DragKind::Grip : DragKind::None;
            return;
        }
        if (bt.enabled && b == MouseButton::Left) press(bt, x, y), SecondGuard::grip(*this, bt.act);
        return;
    }
    if (ui.tab == Tab::Results && l.plot.has(x, y) && viewDown(b, x, y, m)) return;
    if (scopeDown(b, x, y) || triggerDown(b, x, y) || cursorDown(b, x, y) || memoryDown(b, x, y)) return;
    if (b == MouseButton::Left && !m.space && l.canvas.has(x, y) && probeDown(x, y)) return;

    if (!l.canvas.has(x, y)) return;  // the scope and the status bar take no drawing clicks
    if (ui.topic.rfind("ai:", 0) != 0) ui.topic.clear();   // an AI page stays while one works on the sheet: its x and Esc close it
    const Vec g = ui.toGrid(x, y);

    if (b == MouseButton::Middle) return;  // the middle button pans once it has travelled
    if (b == MouseButton::Left && m.space) return;  // so does the left one with the space bar; it must not place or select anything

    if (b == MouseButton::Right) {
        // Select mode: select what is under the mouse; the release opens the menu.
        // In Wire and Place mode the right button turns the corner or the ghost.
        if (ui.mode == Mode::Select) {
            const Hit h = ed.hit(g);
            const std::vector<int>& sel = h.type == Hit::Type::Wire ? ed.selectedWires() : ed.selectedParts();
            if (h.type != Hit::Type::None && std::find(sel.begin(), sel.end(), h.index) == sel.end()) ed.click(g, false);
            dirtyPicture_ = true;
            return;   // drag_ stays Maybe: mouseUp opens the menu
        } else if (ui.mode == Mode::Wire) {
            ui.wireHorizontalFirst = !ui.wireHorizontalFirst;
            dirtyPicture_ = true;
        } else if (ui.mode == Mode::Place) {
            ui.placeRot = (ui.placeRot & 4) | ((ui.placeRot + 1) & 3);
            dirtyPicture_ = true;
        }
        drag_ = DragKind::None;
        return;
    }

    // The left button.
    switch (ui.mode) {
        case Mode::Wire: {
            wireTo(g);
            break;
        }
        case Mode::Place: {
            // Each click places one part; the mode stays and the new part is selected.
            if (ed.place(ui.placeType, ui.placeKind, snapPt(g), ui.placeRot, ui.placeModel) < 0)
                say(ui.placeModel.empty() ? "The library has no subcircuit" : "A sheet cannot hold itself", true);
            else if (ui.placeType == Part::Type::Component && ui.placeModel.rfind("sheet:", 0) != 0)
                notePlaced(ui.prefs, ui.placeKind);   // the palette's Recent group
            if (ui.placeModel == "sheet:" || ui.prefs.placeOnce != 0) ui.mode = Mode::Select;   // one new sheet at a time
            sync();
            dirtyPicture_ = true;
            break;
        }
        case Mode::Select: {
            const Hit h = ed.hit(g);
            if (h.type == Hit::Type::Part || h.type == Hit::Type::Pin) {
                const std::vector<int>& sel = ed.selectedParts();
                const bool inSel = std::find(sel.begin(), sel.end(), h.index) != sel.end();
                wasSelected_ = inSel;
                if ((m.ctrl || m.shift) && !inSel) ed.click(g, true);  // toggle it in
                else if (!inSel) ed.click(g, false);                   // select it
                // Already selected: a click selects only this part (on mouseUp), a drag moves them all.
                dirtyPicture_ = true;
            } else if (h.type == Hit::Type::Wire) {
                const std::vector<int>& sel = ed.selectedWires();
                const bool inSel = std::find(sel.begin(), sel.end(), h.index) != sel.end();
                wasSelected_ = inSel;
                if ((m.ctrl || m.shift) && !inSel) ed.click(g, true);
                else if (!inSel) ed.click(g, false);
                dirtyPicture_ = true;
            } else {
                wasSelected_ = false;
                // Empty canvas: a click clears the selection; a drag boxes.  Ctrl or Shift adds.
                if (!(m.ctrl || m.shift)) ed.clearSelection();
                dirtyPicture_ = true;
            }
            break;
        }
    }
}

void App::mouseMove(float x, float y, Mods m) {
    SecondGuard second(*this, x, y);
    if (x != ui.mouseX || y != ui.mouseY) ui.still = 0;
    ui.mouseX = x;
    ui.mouseY = y;
    if (ui.settings.drag != 0) {
        dragColour(x, y);
        return;
    }
    if (ui.finder.open)
        if (const int at = finderRowAt(ui, x, y); at >= 0) ui.finder.hot = at;
    if (ui.menu.open) {
        ui.menu.hot = menuItemAt(ui, x, y);
        dirtyPicture_ = true;
        if (drag_ == DragKind::None) return;
    }
    if (drag_ == DragKind::None) {
        dirtyPicture_ = true;  // the hover changes
        return;
    }
    if (drag_ >= DragKind::ViewMaybe) {
        viewMove(x, y);
        return;
    }
    if (scopeDragMove(x, y)) return;
    if (drag_ == DragKind::Splitter) {   // the splitter follows the mouse: the panels of its side resize
        splitTo(x, y);
        return;
    }
    if (drag_ == DragKind::Grip) {
        if (ui.docks.drag.tab != Tab::Scope) SecondGuard::tabMove(*this, x, y);
        else if (travelled(downX_, downY_, x, y)) gripTravelled();
        return;
    }
    if (drag_ == DragKind::Maybe && travelled(downX_, downY_, x, y)) {
        // The press has travelled: it becomes a pan, a box selection or a move.
        if (dragButton_ == MouseButton::Middle || (dragButton_ == MouseButton::Left && m.space)) {
            drag_ = DragKind::Pan;
            panX_ = ui.originX;
            panY_ = ui.originY;
            spacePanned_ = dragButton_ == MouseButton::Left && m.space;
            dirtyPicture_ = true;
            return;
        }
        if (dragButton_ != MouseButton::Left) return;  // a right drag does nothing
        const UiLayout l = layoutUi(ui, ed, eng);
        if (!l.canvas.has(downX_, downY_) || ui.mode != Mode::Select) return;
        const Hit h = ed.hit(ui.toGrid(downX_, downY_));
        if (h.type == Hit::Type::None) {
            drag_ = DragKind::Box;
            boxAdd_ = m.ctrl || m.shift;
            ui.boxing = true;
            ui.boxA = ui.boxB = ui.toGrid(downX_, downY_);
        } else {
            ed.beginMove();
            drag_ = DragKind::Move;
        }
        dirtyPicture_ = true;
    }
    if (drag_ == DragKind::Move) {
        const Pt now = snapPt(ui.toGrid(x, y));
        const int dx = now.x - lastMove_.x;
        const int dy = now.y - lastMove_.y;
        if (dx != 0 || dy != 0) {
            ed.moveBy(dx, dy);
            dirtyPicture_ = true;
        }
    } else if (drag_ == DragKind::Box) {
        ui.boxB = ui.toGrid(x, y);
        dirtyPicture_ = true;
    } else if (drag_ == DragKind::Pan) {
        ui.originX = static_cast<float>(panX_ + (x - downX_));
        ui.originY = static_cast<float>(panY_ + (y - downY_));
        dirtyPicture_ = true;
    }
}

void App::mouseUp(MouseButton b, float x, float y, Mods m) {
    SecondGuard second(*this, x, y);
    ui.mouseX = x;
    ui.mouseY = y;
    if (colourDragged()) return;
    if (menuPress_) {   // the menu item under the mouse
        menuPress_ = false;
        if (ui.menu.open) runMenu(menuItemAt(ui, x, y));
        return;
    }
    FrameDesk::released(*this, b, x, y);
    if (b != dragButton_ || drag_ == DragKind::None || SecondGuard::tabDrop(*this, x, y)) return;
    if (drag_ == DragKind::Probe) {
        probeUp(x, y);
        drag_ = DragKind::None;
        return;
    }
    if (drag_ >= DragKind::ViewMaybe) {
        viewUp(b, x, y);
        drag_ = DragKind::None;
        return;
    }
    if (scopeDragUp()) return;
    const UiLayout l = layoutUi(ui, ed, eng);
    if (drag_ == DragKind::Maybe && b == MouseButton::Right) {
        drag_ = DragKind::None;
        if (!travelled(downX_, downY_, x, y)) openMenu(x, y);
        return;
    }
    if (drag_ == DragKind::Maybe) {
        // A click: nothing travelled.  In Select mode a click on a part of a larger selection
        // selects only that part (empty canvas cleared on the press); a Ctrl or Shift press keeps what it toggled.
        const bool canvas = b == MouseButton::Left && !m.space && l.canvas.has(downX_, downY_);
        if (canvas && boxAdd_ && wasSelected_ && ui.mode == Mode::Select) {
            ed.click(ui.toGrid(downX_, downY_), true);
            dirtyPicture_ = true;
        }
        // Drawing a wire by dragging: the release is the second click.
        if (canvas && ui.mode == Mode::Wire && ui.wireStarted && l.canvas.has(x, y) &&
            snapPt(ui.toGrid(x, y)) != ui.wireStart && travelled(downX_, downY_, x, y))
            wireTo(ui.toGrid(x, y));
        if (!m.space && b == MouseButton::Left && !boxAdd_ && ui.mode == Mode::Select && l.canvas.has(downX_, downY_)) {
            const Vec g = ui.toGrid(downX_, downY_);
            const Hit h = ed.hit(g);
            if (h.type == Hit::Type::Part || h.type == Hit::Type::Pin) {
                const std::vector<int>& sel = ed.selectedParts();
                const bool inSel = std::find(sel.begin(), sel.end(), h.index) != sel.end();
                if (inSel && (sel.size() > 1 || !ed.selectedWires().empty())) ed.click(g, false);
                dirtyPicture_ = true;
            } else if (h.type == Hit::Type::Wire) {
                const std::vector<int>& sel = ed.selectedWires();
                const bool inSel = std::find(sel.begin(), sel.end(), h.index) != sel.end();
                if (inSel && sel.size() > 1) ed.click(g, false);
                dirtyPicture_ = true;
            }
        }
        drag_ = DragKind::None;
        return;
    }
    switch (drag_) {
        case DragKind::Move:
            ed.endMove();
            sync();  // the engine restarts only at the end of the move
            dirtyPicture_ = true;
            break;
        case DragKind::Box:
            ui.boxing = false;
            ed.selectBox(ui.boxA, ui.boxB, boxAdd_);
            dirtyPicture_ = true;
            break;
        default:
            break;
    }
    ui.splitDrag = Dock::Float;
    drag_ = DragKind::None;
}

void App::doubleClick(float x, float y, Mods m) {
    SecondGuard second(*this, x, y);
    ui.mouseX = x;
    ui.mouseY = y;
    if (swallowDouble_) {   // the first click of it chose a row of the part search
        swallowDouble_ = false;
        return;
    }
    if (cardPress(MouseButton::Left, x, y)) return;
    if (dialogOpen()) {
        mouseDown(MouseButton::Left, x, y, m);
        return;
    }
    // A double click toggles a switch, opens a source's or a model's dialog; elsewhere it is a second click.
    const UiLayout l = layoutUi(ui, ed, eng);
    bool button = false;
    for (const Button& bt : l.buttons) button = button || bt.r.has(x, y);
    if (!button && ui.tab == Tab::Results && l.plot.has(x, y) && viewDouble(x, y)) return;
    if (!button && (scopeDouble(x, y) || triggerDouble(x, y) || memoryDouble(x, y))) return;
    const Hit h = !button && ui.mode == Mode::Select && ui.editPart < 0 && l.canvas.has(x, y) ? ed.hit(ui.toGrid(x, y)) : Hit{};
    if ((h.type == Hit::Type::Part || h.type == Hit::Type::Pin) && h.index >= 0 &&
        h.index < static_cast<int>(ed.doc().parts.size())) {
        const Part& p = ed.doc().parts[static_cast<size_t>(h.index)];
        if (p.type == Part::Type::Component && p.comp.type == "Switch") {
            ed.toggleSwitch(h.index);
            sync();
            dirtyPicture_ = true;
            drag_ = DragKind::None;  // the mouseUp that follows does nothing
            return;
        }
        if (editPartAt(x, y)) return;   // a source's waveform editor, a transistor's models
    }
    mouseDown(MouseButton::Left, x, y, m);
}

void App::wheel(float x, float y, double notches, Mods m) {
    SecondGuard second(*this, x, y);
    ui.mouseX = x;
    ui.mouseY = y;
    if (dialogOpen()) {
        dialogWheel(x, y, notches);
        return;
    }
    if (ui.menu.open) {   // the wheel closes the menu and does nothing else
        ui.menu.open = false;
        dirtyPicture_ = true;
        return;
    }
    const UiLayout l = layoutUi(ui, ed, eng);
    if (l.canvas.has(x, y)) {
        // Zoom at the cursor: the grid point under it stays where it is.  1.15 per notch.
        const Vec g = ui.toGrid(x, y);
        const double z = std::clamp(ui.zoom * std::pow(ui.prefs.wheelZoom, notches), 4.0, 80.0);
        if (z != ui.zoom) {
            ui.originX = static_cast<float>(x - g.x * z);
            ui.originY = static_cast<float>(y - g.y * z);
            ui.zoom = z;
            dirtyPicture_ = true;
        }
        return;
    }
    if (drag_ != DragKind::None) return;  // nothing changes while a button is down
    if (l.palette.has(x, y)) {   // the palette scrolls, about a row a notch
        ui.paletteScroll = std::clamp(ui.paletteScroll - static_cast<float>(notches) * 44, 0.0f, std::max(0.0f, l.paletteTotal - l.paletteList.h()));
        dirtyPicture_ = true;
        return;
    }
    if (ui.tab == Tab::Results && viewWheel(x, y, notches, m)) return;
    if (ui.tab == Tab::Messages && l.scope.has(x, y)) {   // the rows scroll, three a notch
        const int n = static_cast<int>(messageList(ui).size());
        ui.logScroll = std::clamp(ui.logScroll - static_cast<int>(std::lround(notches * 3)), 0, std::max(n - 1, 0));
        dirtyPicture_ = true;
        return;
    }
    wheelRest_ += notches;
    const int steps = static_cast<int>(std::lround(wheelRest_));
    wheelRest_ -= steps;
    if (scopeWheel(x, y, steps) || memoryWheel(x, y, steps)) return;
    for (const Button& bt : l.buttons)
        if (bt.act == Act::Field && bt.r.has(x, y)) {
            // Over a property row the wheel steps the field.
            const PanelTarget t = panelTarget(ui, ed);
            if (steps != 0 && t.part >= 0) {
                ed.stepField(t.part, bt.key, steps);
                sync();
            } else if (steps != 0 && t.analysis >= 0) {
                ed.stepAnalysisField(t.analysis, bt.key, steps);
            }
            dirtyPicture_ = true;
            return;
        }
    if (l.scope.has(x, y) && ui.tab != Tab::Results) {
        // Over the scope the wheel changes the time base, one 1-2-5 step per notch.
        if (steps != 0) {
            eng.setSecondsPerDiv(stepTimeBase(eng.secondsPerDiv(), -steps));
            dirtyPicture_ = true;
        }
    }
}

void App::mouseLeave() {
    ui.mouseX = -1;
    ui.mouseY = -1;
    dirtyPicture_ = true;
}

void App::captureLost() {
    if (drag_ == DragKind::Move) ed.cancelMove();
    if (drag_ == DragKind::Box) ui.boxing = false;
    ui.chanDrag.clear();
    ui.trigDrag = 0;
    ui.view.boxing = false;
    ui.splitDrag = Dock::Float;
    ui.docks.drag = {};
    drag_ = DragKind::None;
    dirtyPicture_ = true;
}

}  // namespace ohm