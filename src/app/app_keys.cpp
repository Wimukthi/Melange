// src/app/app_keys.cpp - the keyboard: letters as in the palette, the Ctrl shortcuts, the
// arrow keys, space, Delete, Escape, F5 and the zoom keys.
#include "app_internal.h"
#include "dialogs.h"

#include <algorithm>
#include <climits>

namespace ohm {

namespace {

/// The type name a placing letter stands for.
const char* typeOfLetter(int k) {
    switch (k) {
        case 'R': return "R";
        case 'C': return "C";
        case 'L': return "L";
        case 'V': return "V";
        case 'I': return "I";
        case 'D': return "D";
        case 'N': return "NPN";
        case 'P': return "PNP";
        case 'M': return "NMOS";
        case 'K': return "PMOS";
        case 'J': return "NJFET";
        case 'E': return "E";
        case 'H': return "H";
        case 'X': return "K";
        case 'B': return "B";
        case 'O': return "OpAmp";
        case 'S': return "Switch";
        case 'U': return "X";
        default: return "R";
    }
}

}  // namespace

bool App::key(int k, Mods m, bool repeat) {
    // While the edit box is open the keys belong to it; only Escape reaches the App.
    if (ui.editPart >= 0) {
        if (k == kEscape) {
            editCancelled();
            return true;
        }
        return false;
    }
    if (dialogOpen(ui, ed, ui.dialogs.active)) return dialogKey(ui.dialogs.active, k, m);
    if (!ui.menu.open && FrameDesk::assistKey(*this, k, m)) return true;
    // Letters do nothing while a drag is in progress; Escape cancels the drag.
    if (drag_ != DragKind::None && drag_ != DragKind::Maybe) {
        if (k == kEscape) {
            captureLost();
            return true;
        }
        return false;
    }
    if (ui.menu.open) {
        if (FrameDesk::menuKey(*this, k)) return true;
        ui.menu.open = false;   // any other key closes the menu and does what it always does
    }
    if (k == kMenu) {   // the menu key or Shift+F10: at the mouse, else at the selection, else the middle of the sheet
        const UiLayout l = layoutUi(ui, ed, eng);
        float x = (l.canvas.x0 + l.canvas.x1) / 2, y = (l.canvas.y0 + l.canvas.y1) / 2;
        if ((l.canvas.has(ui.mouseX, ui.mouseY) || l.plot.has(ui.mouseX, ui.mouseY))) {
            x = ui.mouseX;
            y = ui.mouseY;
        } else if (!ed.selectedParts().empty()) {
            const Pt p = ed.doc().parts[static_cast<size_t>(ed.selectedParts()[0])].pos;
            x = ui.sx(p.x);
            y = ui.sy(p.y);
        }
        openMenu(x, y);
        ui.menu.hot = menuStep(ui.menu, -1, 1);
        return true;
    }
    if (k == kEscape && ui.view.probing) {   // the viewer's probe mode ends first
        ui.view.probing = false;
        dirtyPicture_ = true;
        return true;
    }
    if (k == kEscape) {
        // First a wire run ends, then the mode is left; Place returns to Select.
        if (ui.mode == Mode::Wire) {
            if (ui.wireStarted) {
                ui.wireStarted = false;
                dirtyPicture_ = true;
                return true;
            }
            ui.mode = Mode::Select;
            dirtyPicture_ = true;
            return true;
        }
        if (ui.mode == Mode::Place) {
            ui.mode = Mode::Select;
            dirtyPicture_ = true;
            return true;
        }
        if (ed.selectedParts().empty() && ed.selectedWires().empty() && ui.topic.empty()) return false;
        if (ui.topic.rfind("ai:", 0) != 0 || (ed.selectedParts().empty() && ed.selectedWires().empty())) ui.topic.clear();   // an AI page stays while one works on the sheet (app_input.cpp too)
        ed.clearSelection();
        dirtyPicture_ = true;
        return true;
    }
    // Space: held down it pans; pressed and released without a drag it pauses the scope.
    // Auto-repeat must not toggle anything.
    if (k == kSpace) {
        if (repeat) return true;
        spaceDown_ = true;
        spacePanned_ = false;
        return true;
    }
    if (k == kEnter) {   // into the selected block
        if (ed.selectedParts().size() != 1 || !isBlock(ed.doc().parts[static_cast<size_t>(ed.selectedParts()[0])])) return false;
        std::vector<std::string> ids = ed.path();
        ids.push_back(ed.doc().parts[static_cast<size_t>(ed.selectedParts()[0])].comp.id);
        goSheet(ids);
        return true;
    }
    if (k == kBackspace) {   // and out of it
        std::vector<std::string> ids = ed.path();
        if (ids.empty()) return false;
        ids.pop_back();
        goSheet(ids);
        return true;
    }
    // The arrow keys move the selection by one grid unit, one undo step each.
    if (k == kLeft || k == kRight || k == kUp || k == kDown) {
        if (ed.selectedParts().empty() && ed.selectedWires().empty()) return false;
        const int dx = k == kRight ? 1 : k == kLeft ? -1 : 0;
        const int dy = k == kDown ? 1 : k == kUp ? -1 : 0;
        ed.beginMove();
        ed.moveBy(dx, dy);
        ed.endMove();
        sync();
        return true;
    }
    if (k == kDelete) {
        if (ed.selectedParts().empty() && ed.selectedWires().empty()) return false;
        ed.deleteSelection();
        sync();
        return true;
    }
    if (k == kF5) {   // the Results tab runs the chosen analysis again, anywhere else the live simulation restarts
        command(tabShown(ui, Tab::Results) && ui.analysis >= 0 ? Act::RunAnalysis : Act::Restart);
        return true;
    }
    if (!m.ctrl && (k == kComma || k == kDot)) return FrameDesk::pageCommand(*this, k == kDot ? "page:speed|1" : "page:speed|-1");
    if (k == kPlus || k == kMinus) {
        // Zoom about the middle of the canvas.
        const Rc c = layoutUi(ui, ed, eng).canvas;
        const Vec mid{(static_cast<double>(c.x0 + c.x1) / 2 - ui.originX) / ui.zoom,
                      (static_cast<double>(c.y0 + c.y1) / 2 - ui.originY) / ui.zoom};
        const double z = std::clamp(ui.zoom * (k == kPlus ? 1.15 : 1.0 / 1.15), 4.0, 80.0);
        if (z != ui.zoom) {
            ui.originX = static_cast<float>(static_cast<double>(c.x0 + c.x1) / 2 - mid.x * z);
            ui.originY = static_cast<float>(static_cast<double>(c.y0 + c.y1) / 2 - mid.y * z);
            ui.zoom = z;
            dirtyPicture_ = true;
        }
        return true;
    }
    if (m.ctrl) {
        switch (k) {
            case 'F':
                openFinder(-1);
                return true;
            case 'E':
                openGallery("*");
                return true;
            case 'L':
                FrameDesk::openExplorer(*this, "");
                return true;
            case 'A':
                ed.selectAll();
                dirtyPicture_ = true;
                return true;
            case 'C':
                if (ed.selectedParts().empty() && ed.selectedWires().empty()) return true;
                ed.copy();
                {
                    int x0 = INT_MAX, y0 = INT_MAX, x1 = INT_MIN, y1 = INT_MIN;
                    const auto add = [&](Pt p) { x0 = std::min(x0, p.x); y0 = std::min(y0, p.y); x1 = std::max(x1, p.x); y1 = std::max(y1, p.y); };
                    for (const int i : ed.selectedParts()) add(ed.doc().parts[static_cast<size_t>(i)].pos);
                    for (const int i : ed.selectedWires()) { add(ed.doc().wires[static_cast<size_t>(i)].a); add(ed.doc().wires[static_cast<size_t>(i)].b); }
                    clipCentre_ = {(x0 + x1) / 2, (y0 + y1) / 2};
                }
                return true;
            case 'V': {
                // At the mouse, or a little beside the original when the mouse is elsewhere.  paste() takes an offset.
                Pt off{2, 2};
                if (layoutUi(ui, ed, eng).canvas.has(ui.mouseX, ui.mouseY)) {
                    const Pt at = snapPt(ui.toGrid(ui.mouseX, ui.mouseY));
                    off = {at.x - clipCentre_.x, at.y - clipCentre_.y};
                }
                ed.paste(off);
                sync();
                return true;
            }
            case 'D':
                ed.duplicate();
                sync();
                return true;
            case 'Z':
                if (ed.canUndo()) {
                    ed.undo();
                    sync();
                }
                return true;
            case 'Y':
                if (ed.canRedo()) {
                    ed.redo();
                    sync();
                }
                return true;
            case 'S':
                if (m.shift) saveAs();
                else save();
                return true;
            case 'O':
                openFile();
                return true;
            case 'N':
                newFile();
                return true;
            case 'P':
                if (!repeat) printPicture(false);
                return true;
            case 'M':   // mirror
                if (ui.mode == Mode::Place) {
                    if (ui.placeType == Part::Type::Component) ui.placeRot = ((ui.placeRot & 4) ^ 4) | ((4 - (ui.placeRot & 3)) & 3);
                    dirtyPicture_ = true;
                } else if (ui.mode == Mode::Select) {
                    ed.mirrorSelection();
                    sync();
                }
                return true;
            case 'R':
                if (ui.mode == Mode::Place) {
                    ui.placeRot = (ui.placeRot & 4) | ((ui.placeRot + 1) & 3);  // turn the ghost
                    dirtyPicture_ = true;
                } else if (ui.mode == Mode::Wire) {
                    ui.wireHorizontalFirst = !ui.wireHorizontalFirst;  // the other corner
                    dirtyPicture_ = true;
                } else {
                    ed.rotateSelection();
                    sync();
                }
                return true;
            default:
                return false;
        }
    }
    // Letters without ctrl, as in the palette.
    switch (k) {
        case 'R':
        case 'C':
        case 'L':
        case 'V':
        case 'I':
        case 'D':
        case 'N':
        case 'P':
        case 'M':
        case 'K':
        case 'J':
        case 'E':
        case 'H':
        case 'X':
        case 'B':
        case 'O':
        case 'S':
        case 'U':
            enterPlace(*this, Part::Type::Component, typeOfLetter(k));
            dirtyPicture_ = true;
            return true;
        case 'G':
            enterPlace(*this, Part::Type::Ground, ui.placeKind);
            dirtyPicture_ = true;
            return true;
        case 'T':
            enterPlace(*this, Part::Type::Probe, ui.placeKind);
            dirtyPicture_ = true;
            return true;
        case 'A':
        case 'Q':
            command(k == 'A' ? Act::PlaceLabel : Act::PlaceNote);
            return true;
        case 'W':
        case 'Y':
            command(k == 'W' ? Act::Wire : Act::WireBus);
            return true;
        case 'Z':
            command(Act::PlacePort);
            return true;
        case 'F':
            command(Act::Fit);
            return true;
        default:
            return false;
    }
}

void App::keyUp(int k) {
    // The space bar pauses on release, only when no space-drag happened in between.
    if (k == kSpace) {
        if (spaceDown_ && !spacePanned_ && drag_ == DragKind::None) command(Act::Pause);
        spaceDown_ = spacePanned_ = false;
    }
}

}  // namespace ohm