// src/app/app_keys.cpp - the keyboard: letters as in the palette, the Ctrl shortcuts, the
// arrow keys, space, Delete, Escape, F5 and the zoom keys.
#include "app_internal.h"

#include <algorithm>

namespace ohm {

namespace {

/// The Kind a placing letter stands for.
Kind kindOfLetter(int k) {
    switch (k) {
        case 'R': return Kind::R;
        case 'C': return Kind::C;
        case 'L': return Kind::L;
        case 'V': return Kind::V;
        case 'I': return Kind::I;
        case 'D': return Kind::D;
        case 'N': return Kind::NPN;
        case 'P': return Kind::PNP;
        case 'M': return Kind::NMOS;
        case 'O': return Kind::OpAmp;
        case 'S': return Kind::Switch;
        default: return Kind::R;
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
    // Letters do nothing while a drag is in progress; Escape cancels the drag.
    if (drag_ != DragKind::None && drag_ != DragKind::Maybe) {
        if (k == kEscape) {
            captureLost();
            return true;
        }
        return false;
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
        return false;
    }
    // Space: held down it pans; pressed and released without a drag it pauses the scope.
    // Auto-repeat must not toggle anything.
    if (k == kSpace) {
        if (repeat) return true;
        spacePanned_ = false;
        return true;
    }
    if (k == kEnter) return false;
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
    if (k == kF5) {
        command(Act::Restart);
        return true;
    }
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
            case 'A':
                ed.selectAll();
                dirtyPicture_ = true;
                return true;
            case 'C':
                ed.copy();
                return true;
            case 'V': {
                Pt at{0, 0};
                const Rc c = layoutUi(ui, ed, eng).canvas;
                if (c.has(ui.mouseX, ui.mouseY)) at = snapPt(Vec{ui.mouseX, ui.mouseY});
                ed.paste(at);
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
                    seenStructure_ = seenValue_ = -1;  // undo restores a document; the engine follows
                    sync();
                }
                return true;
            case 'Y':
                if (ed.canRedo()) {
                    ed.redo();
                    seenStructure_ = seenValue_ = -1;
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
            case 'R':
                if (ui.mode == Mode::Place) {
                    ui.placeRot = (ui.placeRot + 1) & 3;  // turn the ghost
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
        case 'O':
        case 'S':
            enterPlace(*this, Part::Type::Component, kindOfLetter(k));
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
        case 'W':
            command(Act::Wire);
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
        if (!spacePanned_ && drag_ == DragKind::None) command(Act::Pause);
        spacePanned_ = false;
    }
}

}  // namespace ohm