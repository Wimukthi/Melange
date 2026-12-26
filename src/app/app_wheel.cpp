// src/app/app_wheel.cpp - the mouse wheel: over the sheet it zooms, over a panel it scrolls, over a value it steps it.
#include "app_internal.h"
#include "viewer.h"

#include <algorithm>
#include <cmath>

namespace ohm {

void App::wheel(float x, float y, double notches, Mods m) {
    SecondGuard second(*this, x, y);
    ui.mouseX = x;
    ui.mouseY = y;
    if (const Surface d = surfaceAt(ui, x, y); isDialog(d)) return dialogWheel(d, x, y, notches);
    if (ui.menu.open) {   // a long list scrolls; else, beside the menu, the wheel closes it and does nothing more
        wheelRest_ += notches;
        const int steps = static_cast<int>(std::lround(wheelRest_));
        wheelRest_ -= steps;
        if (steps != 0) FrameDesk::menuWheel(*this, x, y, steps);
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

}  // namespace ohm
