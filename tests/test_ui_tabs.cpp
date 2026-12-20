// tests/test_ui_tabs.cpp - the second tabbed panel the way a person uses it: Results moved out of the scope panel so
// that both show; clicks, tabs and menus inside it; a tab dragged out and back; swapping that leaves no trace; the
// saved layout; Reset.
#include "../src/app/app.h"
#include "check.h"
using namespace ohm;
namespace {
struct Fake : Host {
    Surface dragged = Surface::Main;
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc&, const std::string&) override {}
    void hideEdit() override {}
    void dragPanel(Surface p, float, float) override { dragged = p; }
};
struct Person {
    Fake h; App a{h};
    Person() { a.resize(1600, 1000); a.openExample("crossover"); }
    void click(float x, float y, MouseButton b = MouseButton::Left) { a.mouseMove(x, y, {}); a.mouseDown(b, x, y, {}); a.mouseUp(b, x, y, {}); }
    /// The button in the main layout, or (second) in the second panel's.
    bool at(Act act, float& x, float& y, bool second = false) {
        const UiLayout l = second ? a.enterSecond() : a.layout();
        if (second) a.leaveSecond();
        for (const Button& b : l.buttons)
            if (b.act == act) { x = (b.r.x0 + b.r.x1) / 2; y = (b.r.y0 + b.r.y1) / 2; return true; }
        return false;
    }
    bool press(Act act, bool second = false, MouseButton mb = MouseButton::Left) { float x, y; if (!at(act, x, y, second)) return false; click(x, y, mb); return true; }
    bool menu(const std::string& label) {
        const MenuGeom g = menuGeom(a.ui);
        for (size_t i = 0; i < a.ui.menu.items.size() && i < g.rows.size(); ++i)
            if (a.ui.menu.items[i].label == label) { const Rc r = g.rows[i]; click((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2); return true; }
        return false;
    }
};
bool same(const Rc& a, const Rc& b) { return a.x0 == b.x0 && a.y0 == b.y0 && a.x1 == b.x1 && a.y1 == b.y1; }
}  // namespace

TEST(tabs_move_out_and_show_both) {
    Person p;
    CHECK(!p.a.ui.docks.present(Surface::Tabs));
    const DockGeom before = dockGeom(p.a.ui);
    p.a.moveTab(Tab::Results, true);
    const Docks& d = p.a.ui.docks;
    CHECK(d.moved == tabBit(Tab::Results) && d.tab2 == Tab::Results && p.a.ui.tab == Tab::Scope);
    CHECK(d.tabs.side == Dock::Right && !d.floating(Surface::Tabs));
    const DockGeom g = dockGeom(p.a.ui);
    CHECK(g.tabs.w() >= 440 && g.tabs.x1 == 1600 && g.canvas.x1 < before.canvas.x1);
    float x, y;
    CHECK(!p.at(Act::TabResults, x, y));                   // no longer in the scope panel's header ...
    CHECK(p.at(Act::TabResults, x, y, true) && g.tabs.has(x, y));   // ... but in the second panel's
    CHECK(p.at(Act::PickAnalysis, x, y, true) && g.tabs.has(x, y));
    CHECK(p.at(Act::Pause, x, y) && g.scope.has(x, y));    // the scope still in its own
    // Swapping in and out leaves everything as it was; the panels keep their places while swapped.
    const std::string layout = formatLayout(SavedLayout{{}, false, 0.35f, d, {}});
    const UiLayout l2 = p.a.enterSecond();
    CHECK(p.a.ui.docks.swapped && same(l2.scope, g.tabs) && same(dockGeom(p.a.ui).tabs, g.scope) && same(l2.canvas, g.canvas));
    p.a.leaveSecond();
    CHECK(!d.swapped);
    EQ(formatLayout(SavedLayout{{}, false, 0.35f, d, {}}), layout);
    // A click in the second panel picks an analysis there; after it nothing is swapped.
    CHECK(p.a.ed.doc().analyses.size() >= 2);
    float ax, ay;
    CHECK(p.at(Act::PickAnalysis, ax, ay, true));
    p.click(ax, ay + 26);   // the second row
    CHECK(p.a.ui.analysis == 1 && !d.swapped);
    // Running an analysis shows Results where it is: the scope panel keeps the scope.
    p.a.command(Act::RunAnalysis);
    CHECK(p.a.ui.tab == Tab::Scope && d.tab2 == Tab::Results && tabShown(p.a.ui, Tab::Results));
}

TEST(tabs_menus_and_tabs_inside) {
    Person p;
    CHECK(p.press(Act::TabBode, false, MouseButton::Right) && p.menu("Move Bode to a panel of its own"));
    const Docks& d = p.a.ui.docks;
    CHECK(d.moved == tabBit(Tab::Bode) && d.tab2 == Tab::Bode && !d.swapped);
    CHECK(p.press(Act::TabMessages, false, MouseButton::Right) && p.menu("Move Messages to the second panel"));
    CHECK(d.moved == (tabBit(Tab::Bode) | tabBit(Tab::Messages)) && d.tab2 == Tab::Messages);
    CHECK(p.press(Act::TabBode, true));                    // its tabs switch inside it
    CHECK(d.tab2 == Tab::Bode && p.a.ui.tab == Tab::Scope && tabShown(p.a.ui, Tab::Bode));
    CHECK(p.press(Act::TabBode, true, MouseButton::Right) && p.menu("Move Bode back to the scope panel"));
    CHECK(d.moved == tabBit(Tab::Messages) && d.tab2 == Tab::Messages && p.a.ui.tab == Tab::Bode && !d.swapped);
    CHECK(p.press(Act::TabMessages, true, MouseButton::Right) && p.menu("Move Messages back to the scope panel"));
    CHECK(d.moved == 0 && !d.present(Surface::Tabs) && p.a.ui.tab == Tab::Messages);
    p.a.ui.tab = Tab::Scope;
    p.press(Act::TabScope, false, MouseButton::Right);     // the scope has no such menu: it stays
    CHECK(!p.a.ui.menu.open || p.a.ui.menu.items.empty());
}

TEST(tabs_drag_out_and_back) {
    Person p;
    float x, y;
    CHECK(p.at(Act::TabResults, x, y));
    p.a.mouseMove(x, y, {}); p.a.mouseDown(MouseButton::Left, x, y, {});
    p.a.mouseMove(x, y + 30, {}); p.a.mouseUp(MouseButton::Left, x, y + 30, {});
    const Docks& d = p.a.ui.docks;
    CHECK(d.moved == tabBit(Tab::Results) && p.h.dragged == Surface::Tabs && !d.swapped);   // a new panel: the window moves it
    // Dragging its header hands the second panel's drag (not the scope's) to the window.
    p.h.dragged = Surface::Main;
    const Rc t = dockGeom(p.a.ui).tabs;
    p.a.mouseMove(t.x0 + 30, t.y0 + 6, {}); p.a.mouseDown(MouseButton::Left, t.x0 + 30, t.y0 + 6, {});
    p.a.mouseMove(t.x0 + 80, t.y0 + 60, {}); p.a.mouseUp(MouseButton::Left, t.x0 + 80, t.y0 + 60, {});
    CHECK(p.h.dragged == Surface::Tabs && !d.swapped);
    // Floating, it has its window's coordinates; dragging its tab back to the scope panel ends it.
    p.a.dock(Surface::Tabs, Dock::Float);
    CHECK(d.floating(Surface::Tabs) && surfaceAt(p.a.ui, kTabsFloatX + 50, 50) == Surface::Tabs && dockGeom(p.a.ui).tabs.x0 == kTabsFloatX);
    CHECK(p.at(Act::TabResults, x, y, true) && x > kTabsFloatX);
    p.a.mouseMove(x, y, {}); p.a.mouseDown(MouseButton::Left, x, y, {});
    p.a.mouseMove(x, y + 30, {}); p.a.mouseUp(MouseButton::Left, x, y + 30, {});
    CHECK(d.moved == 0 && p.a.ui.tab == Tab::Results && !d.swapped && !d.floating(Surface::Tabs));
    // Made again, it goes where it was last: floating.
    p.a.moveTab(Tab::Bode, true);
    CHECK(d.floating(Surface::Tabs));
}

TEST(tabs_saved_and_reset) {
    Person p;
    p.a.moveTab(Tab::Results, true);
    p.a.moveTab(Tab::Messages, true);
    p.a.dock(Surface::Tabs, Dock::Left);
    SavedLayout s;
    s.docks = p.a.ui.docks;
    const std::string text = formatLayout(s);
    CHECK(text.find("\nmoved 12 3\n") != std::string::npos && text.find("\ntabs left left ") != std::string::npos);
    SavedLayout back;
    CHECK(parseLayout(text, back));
    CHECK(back.docks.moved == 12 && back.docks.tab2 == Tab::Messages && back.docks.tabs.side == Dock::Left);
    SavedLayout bad;
    CHECK(!parseLayout("Melange layout 2\nmoved 1 0\n", bad));          // the Scope tab never moves
    CHECK(!parseLayout("Melange layout 2\nmoved 4 1\n", bad));          // the shown one must be one of them
    CHECK(!parseLayout("Melange layout 2\ntabs top top 400 0 0 0 0 0\n", bad));   // left, right or floating
    p.a.command(Act::ResetPanels);
    CHECK(p.a.ui.docks.moved == 0 && !p.a.ui.docks.present(Surface::Tabs));
}
