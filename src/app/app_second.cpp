// src/app/app_second.cpp - the second tabbed panel (ui_parts.h Surface::Tabs, Docks::moved): Bode, Results or Messages
// moved out of the scope panel, so that two show at once (the scope beside the Results, say).  It docks left or right
// or floats, as the other panels do.  Nothing of a tab knows of it: while the second panel is drawn or has the mouse it
// plays the scope panel (swapPanels: the two change their tabs, their active tab and their places), so the scope
// panel's layout, drawing and mouse handling serve it as they are.  SecondGuard does that for one mouse event: when
// the event is over the second panel, or the drag or menu it belongs to began there.  What changes the panels (a tab
// moved, a panel torn off) waits until the swap is over.  A tab moves by the icon after it (beside the scope, or back),
// from its right-click menu, or dragged: it follows the mouse (Docks::drag) over markers for the sides and beside the
// scope, and letting go puts it there, back in its panel, into the second panel, or in a window of its own.  The Scope
// tab stays.
#include "app_internal.h"

namespace ohm {

namespace {

MenuItem item(const std::string& label, const std::string& cmd) {
    MenuItem it;
    it.label = label;
    it.cmd = cmd;
    return it;
}

const char* tabName(Tab t) { return t == Tab::Bode ? "Bode" : t == Tab::Results ? "Results" : t == Tab::Messages ? "Messages" : "Scope"; }

}  // namespace

SecondGuard::SecondGuard(App& a, float x, float y) : a_(a) {
    UiState& u = a.ui;
    if (u.docks.swapped || !u.docks.present(Surface::Tabs) || u.docks.drag.tab != Tab::Scope) return;
    if (u.menu.open) on_ = a.second_.menu;
    else if (a.drag_ != App::DragKind::None) on_ = a.second_.drag;
    else on_ = dockGeom(u).tabs.has(x, y);
    if (on_) swapPanels(u);
}

SecondGuard::~SecondGuard() {
    if (on_ && a_.ui.docks.swapped) swapPanels(a_.ui);
    if (a_.drag_ != App::DragKind::None) a_.second_.drag = on_;
    if (a_.ui.menu.open) a_.second_.menu = on_;
    SecondBook& b = a_.second_;
    if (b.later != Tab::Scope) {
        const Tab t = b.later;
        b.later = Tab::Scope;
        a_.moveTab(t, b.out);
    }
    if (b.tear != Surface::Main) {
        const Surface p = b.tear;
        b.tear = Surface::Main;
        a_.host_.dragPanel(p, b.tx, b.ty);
    }
}

void SecondGuard::grip(App& a, Act act) {   // a tab that may move: dragged, it goes to the other panel
    const Tab t = act == Act::TabBode ? Tab::Bode : act == Act::TabResults ? Tab::Results : act == Act::TabMessages ? Tab::Messages : Tab::Scope;
    if (t == Tab::Scope || a.dragButton_ != MouseButton::Left) return;
    a.drag_ = App::DragKind::Grip;
    a.second_.grip = t;
}

UiLayout App::enterSecond() {
    if (!ui.docks.swapped && ui.docks.present(Surface::Tabs)) swapPanels(ui);
    return layoutUi(ui, ed, eng);
}

void App::leaveSecond() {
    if (ui.docks.swapped) swapPanels(ui);
}

void App::dragLater(Surface p, float gx, float gy) {
    if (!ui.docks.swapped) {
        host_.dragPanel(p, gx, gy);
        return;
    }
    second_.tear = p;
    second_.tx = gx;
    second_.ty = gy;
}

void App::tabTravelled() {   // the drag goes on, unswapped (SecondGuard), with the tab under the mouse
    Docks::TabDrag& d = ui.docks.drag;
    d = {};
    d.tab = second_.grip;
    second_.grip = Tab::Scope;
    d.fromSecond = ui.docks.swapped;
    dirtyPicture_ = true;
}

void SecondGuard::tabMove(App& a, float x, float y) {
    UiState& u = a.ui;
    Docks::TabDrag& d = u.docks.drag;
    if (d.tab == Tab::Scope) return;
    a.host_.mouseInMain(x, y);   // from a panel's own window too
    d.x = x;
    d.y = y;
    using To = Docks::TabDrag::To;
    Docks with = u.docks;   // the markers as if the second panel were there already
    with.moved |= tabBit(d.tab);
    const DockGeom g = dockGeom(u);
    const Dock side = dockTargetAt(u, Surface::Tabs, x, y, &with);
    d.to = To::None;
    d.preview = {};
    if (side != Dock::Float) {
        d.to = To::Side;
        d.side = side;
        for (const DockMarker& m : dockMarkers(u, Surface::Tabs, &with))
            if (m.side == side) d.preview = m.preview;
    } else if (g.scope.has(x, y)) {   // the scope panel: back into it, or (where it came from) no change
        if (d.fromSecond) d.to = To::Back, d.preview = g.scope;
    } else if (u.docks.present(Surface::Tabs) && g.tabs.has(x, y)) {
        if (!d.fromSecond) d.to = To::Join, d.preview = g.tabs;
    } else {
        const PanelPlace& pl = u.docks.tabs;
        d.to = To::Window;
        d.preview = {x - 40, y - 12, x - 40 + pl.fw, y - 12 + pl.fh};
    }
    a.dirtyPicture_ = true;
}

bool SecondGuard::tabDrop(App& a, float x, float y) {
    UiState& u = a.ui;
    if (u.docks.drag.tab == Tab::Scope) return false;
    tabMove(a, x, y);
    const Docks::TabDrag d = u.docks.drag;
    u.docks.drag = {};
    a.drag_ = App::DragKind::None;
    a.dirtyPicture_ = true;
    using To = Docks::TabDrag::To;
    const Tab t = d.tab;
    const bool there = (u.docks.moved & tabBit(t)) != 0;
    switch (d.to) {
        case To::Back: a.moveTab(t, false); break;
        case To::Join: a.moveTab(t, true); break;
        case To::Side:
            if (u.docks.moved == 0) u.docks.tabs.side = d.side;   // a new panel: straight there
            if (!there) a.moveTab(t, true);
            u.docks.tab2 = t;
            if (u.docks.tabs.side != d.side) a.dock(Surface::Tabs, d.side);
            break;
        case To::Window:
            if (u.docks.moved == 0) u.docks.tabs.side = Dock::Float;
            if (!there) a.moveTab(t, true);
            u.docks.tab2 = t;
            a.host_.placePanel(Surface::Tabs, d.x - 40, d.y - 12);
            if (!u.docks.floating(Surface::Tabs)) a.dock(Surface::Tabs, Dock::Float);
            break;
        default: break;
    }
    return true;
}

void App::moveTab(Tab t, bool out) {
    if (t == Tab::Scope) return;
    if (ui.docks.swapped) {   // once the second panel no longer plays the scope panel
        second_.later = t;
        second_.out = out;
        return;
    }
    Docks& d = ui.docks;
    const unsigned bit = tabBit(t);
    if (out == ((d.moved & bit) != 0)) return;
    ui.menu.open = false;
    if (out) {
        const bool fresh = d.moved == 0;
        const Dock where = d.tabs.side;   // a new panel goes where the last one was
        if (fresh && where != Dock::Float) d.tabs.side = Dock::Float;
        d.moved |= bit;
        d.tab2 = t;
        if (ui.tab == t) ui.tab = Tab::Scope;
        if (fresh && where != Dock::Float) dock(Surface::Tabs, where);
    } else {
        const Rc before = layoutUi(ui, ed, eng).canvas;
        d.moved &= ~bit;
        ui.tab = t;
        for (const Tab u : {Tab::Bode, Tab::Results, Tab::Messages})
            if (d.tab2 == t && (d.moved & tabBit(u)) != 0) d.tab2 = u;
        const Rc after = layoutUi(ui, ed, eng).canvas;   // the panel gone: the drawing keeps its middle
        ui.originX += static_cast<double>((after.x0 + after.x1) - (before.x0 + before.x1)) / 2;
        ui.originY += static_cast<double>((after.y0 + after.y1) - (before.y0 + before.y1)) / 2;
    }
    if (tabShown(ui, Tab::Bode)) startBode();
    dirtyPicture_ = true;
}

void App::showTab(Tab t) {   // symmetric: while swapped, the bits and the two active tabs are the other way round too
    if ((ui.docks.moved & tabBit(t)) != 0) ui.docks.tab2 = t;
    else ui.tab = t;
    if (t == Tab::Bode) startBode();
    dirtyPicture_ = true;
}

void App::tabMenu(Tab t, float x, float y) {
    if (t == Tab::Scope) return;
    ui.menu = ContextMenu{};
    ui.menu.x = x;
    ui.menu.y = y;
    const std::string n = std::to_string(static_cast<int>(t)), name = tabName(t);
    if (ui.docks.swapped) ui.menu.items.push_back(item("Move " + name + " back to the scope panel", "tab:back|" + n));
    else ui.menu.items.push_back(item("Move " + name + (ui.docks.moved != 0 ? " to the second panel" : " to a panel of its own"), "tab:out|" + n));
    ui.menu.open = true;
    ui.menu.hot = -1;
    dirtyPicture_ = true;
}

}  // namespace ohm
