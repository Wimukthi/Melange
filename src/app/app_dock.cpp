// src/app/app_dock.cpp - the panels: docked on a side of the main window or in windows of their own.  A panel's
// header drags it (the window then moves the panel's window with the mouse and tells where the mouse is, so that the
// markers show), Undock and Dock toggle it, the splitters resize the sides.  Whatever moves, the drawing keeps its
// middle where it was.
#include "app_internal.h"
#include "theme.h"

#include <algorithm>

namespace ohm {

void App::resize(float w, float h) {
    if (!(w > 0) || !(h > 0)) return;  // a minimised window keeps its last size
    const Rc oldCanvas = sized_ ? layoutUi(ui, ed, eng).canvas : Rc{};
    ui.w = w;
    ui.h = h;
    ui.menu.open = false;
    if (!sized_) {
        sized_ = true;
        fitView(ui, ed, eng);
    } else {
        // The canvas keeps its middle.
        const Rc c = layoutUi(ui, ed, eng).canvas;
        const Vec mid{(static_cast<double>(oldCanvas.x0 + oldCanvas.x1) / 2 - ui.originX) / ui.zoom,
                      (static_cast<double>(oldCanvas.y0 + oldCanvas.y1) / 2 - ui.originY) / ui.zoom};
        ui.originX = static_cast<float>(static_cast<double>(c.x0 + c.x1) / 2 - mid.x * ui.zoom);
        ui.originY = static_cast<float>(static_cast<double>(c.y0 + c.y1) / 2 - mid.y * ui.zoom);
    }
    dirtyPicture_ = true;
}

void App::resizeSurface(Surface which, float w, float h) {
    if (!(w > 0) || !(h > 0) || which == Surface::Main) return;
    if (isDialog(which)) {
        ui.dialogs.of(which).w = w;
        ui.dialogs.of(which).h = h;
        if (ui.menu.open && surfaceAt(ui, ui.menu.x, ui.menu.y) == which) ui.menu.open = false;
        dirtyPicture_ = true;
        return;
    }
    PanelPlace& pl = ui.docks.of(which);
    pl.fw = w;
    pl.fh = h;
    ui.menu.open = false;
    dirtyPicture_ = true;
}

void App::dock(Surface p, Dock side) {
    if (!dockAllowed(p, side)) return;
    if (ui.editPart >= 0) editCancelled();
    ui.menu.open = false;
    const Rc before = layoutUi(ui, ed, eng).canvas;
    PanelPlace& pl = ui.docks.of(p);
    if (side != Dock::Float) {   // after the panels already on that side
        int last = -1;
        for (const Surface q : kPanels)
            if (q != p && ui.docks.of(q).side == side) last = std::max(last, ui.docks.of(q).order);
        pl.order = last + 1;
        pl.home = side;
    } else if (pl.side != Dock::Float) {   // its window as big as the panel was
        const Rc r = dockGeom(ui).of(p);
        pl.home = pl.side;
        pl.fw = std::max(r.w(), minWidth(p));
        pl.fh = std::max(r.h(), 200.0f);
    }
    pl.side = side;
    const Rc after = layoutUi(ui, ed, eng).canvas;
    ui.originX += static_cast<double>((after.x0 + after.x1) - (before.x0 + before.x1)) / 2;
    ui.originY += static_cast<double>((after.y0 + after.y1) - (before.y0 + before.y1)) / 2;
    dirtyPicture_ = true;
}

void App::detach(Surface which) {
    if (which == Surface::Main) return;
    const PanelPlace& pl = ui.docks.of(which);
    dock(which, pl.side == Dock::Float ? pl.home : Dock::Float);
}

void App::dockHover(Surface p, float x, float y) {
    if (p == Surface::Main) return;
    const Dock t = dockTargetAt(ui, p, x, y);
    if (ui.dockDrag != p || ui.dockTarget != t) dirtyPicture_ = true;
    ui.dockDrag = p;
    ui.dockTarget = t;
}

void App::dockDrop() {
    const Surface p = ui.dockDrag;
    const Dock t = ui.dockTarget;
    ui.dockDrag = Surface::Main;
    ui.dockTarget = Dock::Float;
    dirtyPicture_ = true;
    if (p != Surface::Main && t != Dock::Float) dock(p, t);
}

/// A splitter followed the mouse to (x, y): the panels of its side take the new size.
void App::splitTo(float x, float y) {
    const float w = std::max(ui.w, 480.0f), h = std::max(ui.h, 360.0f);
    const float midH = h - theme::kStatusH - theme::kToolbarH;
    const Dock d = ui.splitDrag;
    if (d == Dock::Top || d == Dock::Bottom) {
        const float share = d == Dock::Bottom ? (h - theme::kStatusH - y) / midH : (y - theme::kToolbarH) / midH;
        ui.scopeShare = std::clamp(share, 0.15f, 0.7f);
    } else if (d == Dock::Beside) {   // the second panel's part of the scope's strip
        const DockGeom g = dockGeom(ui);
        const Rc r{std::min(g.scope.x0, g.tabs.x0), 0, std::max(g.scope.x1, g.tabs.x1), 0};
        if (r.w() > 0) ui.docks.besideShare = std::clamp((r.x1 - x) / r.w(), 0.2f, 0.8f);
    } else if (d == Dock::Left || d == Dock::Right) {
        const DockGeom g = dockGeom(ui);
        const float other = d == Dock::Left ? w - g.canvas.x1 : g.canvas.x0;   // the other column stays
        const float width = d == Dock::Left ? x : w - x;
        for (const Surface p : kPanels) {
            PanelPlace& pl = ui.docks.of(p);
            if (pl.side == d) pl.width = std::clamp(width, minWidth(p), std::max(minWidth(p), w - other - 200));
        }
    }
    dirtyPicture_ = true;
}

/// The header of a panel was pressed at (downX_, downY_) and the mouse has travelled: the window takes the drag over.
void App::gripTravelled() {
    if (second_.grip != Tab::Scope) {   // a tab: to the other panel (app_second.cpp)
        tabTravelled();
        return;
    }
    const UiLayout l = layoutUi(ui, ed, eng);
    for (const Button& b : l.buttons) {
        if (b.act != Act::PanelGrip || !b.r.has(downX_, downY_)) continue;
        Surface p = Surface::Main;
        for (const Surface q : kPanels)
            if (b.key == panelName(q)) p = q;
        if (p == Surface::Main) break;
        const Rc r = dockGeom(ui).of(p);
        drag_ = DragKind::None;
        dragLater(realPanel(ui, p), downX_ - r.x0, downY_ - r.y0);   // the second panel's, when it plays the scope's
        return;
    }
    drag_ = DragKind::None;
}

void App::panelCommand(Act a) {
    if (a != Act::ResetPanels) {
        detach(a == Act::DetachScope ? Surface::Scope : a == Act::DetachProps ? Surface::Props : Surface::Palette);
        return;
    }
    ui.docks.moved = 0;   // every tab back in the scope panel
    for (const Surface p : kPanels) dock(p, Docks{}.of(p).side);
    const Docks fresh;
    for (const Surface p : kPanels) {
        ui.docks.of(p).width = fresh.of(p).width;
        ui.docks.of(p).order = fresh.of(p).order;
    }
    ui.scopeShare = 0.35f;
    dirtyPicture_ = true;
}

void FrameDesk::arrange(App& a, const Docks& docks, float share) {
    if (a.ui.editPart >= 0) a.editCancelled();
    UiState& u = a.ui;
    u.menu.open = false;
    const Docks before = u.docks;
    u.docks = docks;
    u.docks.swapped = false;
    u.docks.drag = {};
    for (const Surface p : kPanels) {
        u.docks.of(p).fw = before.of(p).fw;
        u.docks.of(p).fh = before.of(p).fh;
    }
    u.scopeShare = share;
    if ((docks.moved & tabBit(u.tab)) != 0) u.tab = Tab::Scope;   // it is in the second panel now
    fitView(u, a.ed, a.eng);
    a.dirtyPicture_ = true;
}

void FrameDesk::tell(App& a, const std::string& text) { a.say(text, false); }

void FrameDesk::nameLayout(App& a) {
    const Rc c = layoutUi(a.ui, a.ed, a.eng).canvas;
    EditHelp h;
    h.title = "Save this layout";
    h.hint = "Give it a name. Melange keeps where every panel is, also those in windows of their own and on another monitor. Find it again under View > Layout. An own layout of the same name is replaced.";
    h.own = true;
    h.examples = {{"My layout", ""}, {"Drawing", "for drawing circuits"}, {"Measuring", "for looking at the scope"}};
    const float x = std::max(c.x0 + 6, (c.x0 + c.x1) / 2 - 240), y = c.y0 + 24;
    a.openEdit(kSettingEdit, "savelayout", {x, y, x + 20, y + 4}, "", h);
}

bool FrameDesk::layoutNamed(App& a, const std::string& name) {
    const std::string wrong = a.host_.saveLayout(name);
    a.say(wrong.empty() ? "Saved the layout " + name + ": it is under View > Layout" : wrong, !wrong.empty());
    return wrong.empty();
}

}  // namespace ohm
