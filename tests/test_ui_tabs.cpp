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
    Surface placed = Surface::Main;
    float px = 0, py = 0;
    bool real = false;   // the mouse in the main window's coordinates, as a real window tells
    float mx = 0, my = 0;
    void placePanel(Surface p, float x, float y) override { placed = p, px = x, py = y; }
    bool mouseInMain(float& x, float& y) override { if (real) x = mx, y = my; return real; }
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
    /// A tab pressed and dragged to (x, y) in steps, and let go there; what the drag said it would do just before.
    Docks::TabDrag drag(float x0, float y0, float x, float y) {
        a.mouseMove(x0, y0, {}); a.mouseDown(MouseButton::Left, x0, y0, {});
        a.mouseMove(x0 + 12, y0 + 20, {});
        a.mouseMove((x0 + x) / 2, (y0 + y) / 2, {});
        a.mouseMove(x, y, {});
        const Docks::TabDrag d = a.ui.docks.drag;
        a.mouseUp(MouseButton::Left, x, y, {});
        return d;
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
    CHECK(d.tabs.side == Dock::Beside && !d.floating(Surface::Tabs));
    const DockGeom g = dockGeom(p.a.ui);   // beside the scope, in its strip: the drawing as it was
    CHECK(g.tabs.y0 == g.scope.y0 && g.tabs.y1 == g.scope.y1 && g.scope.x0 == before.scope.x0 && g.tabs.x1 == before.scope.x1);
    CHECK(g.tabs.x0 > g.scope.x1 && g.tabs.x0 - g.scope.x1 < 8 && same(g.canvas, before.canvas));
    NEAR(g.tabs.w() / before.scope.w(), 0.45, 0.01);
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
    CHECK(p.press(Act::TabResults, false, MouseButton::Right) && p.menu("Move Results to a panel of its own"));
    const Docks& d = p.a.ui.docks;
    CHECK(d.moved == tabBit(Tab::Results) && d.tab2 == Tab::Results && !d.swapped);
    CHECK(p.press(Act::TabMessages, false, MouseButton::Right) && p.menu("Move Messages to the second panel"));
    CHECK(d.moved == (tabBit(Tab::Results) | tabBit(Tab::Messages)) && d.tab2 == Tab::Messages);
    CHECK(p.press(Act::TabResults, true));                    // its tabs switch inside it
    CHECK(d.tab2 == Tab::Results && p.a.ui.tab == Tab::Scope && tabShown(p.a.ui, Tab::Results));
    CHECK(p.press(Act::TabResults, true, MouseButton::Right) && p.menu("Move Results back to the scope panel"));
    CHECK(d.moved == tabBit(Tab::Messages) && d.tab2 == Tab::Messages && p.a.ui.tab == Tab::Results && !d.swapped);
    CHECK(p.press(Act::TabMessages, true, MouseButton::Right) && p.menu("Move Messages back to the scope panel"));
    CHECK(d.moved == 0 && !d.present(Surface::Tabs) && p.a.ui.tab == Tab::Messages);
    p.a.ui.tab = Tab::Scope;
    p.press(Act::TabScope, false, MouseButton::Right);     // the scope has no such menu: it stays
    CHECK(!p.a.ui.menu.open || p.a.ui.menu.items.empty());
}

TEST(tabs_drag_out_and_back) {
    Person p;
    const Docks& d = p.a.ui.docks;
    float x, y;
    // Results dragged from the scope panel's header: a tab under the mouse, the markers with one beside the scope.
    CHECK(p.at(Act::TabResults, x, y));
    Docks with = d;
    with.moved |= tabBit(Tab::Results);
    Rc beside;
    for (const DockMarker& m : dockMarkers(p.a.ui, Surface::Tabs, &with)) if (m.side == Dock::Beside) beside = m.r;
    CHECK(beside.w() > 0);
    Docks::TabDrag t = p.drag(x, y, (beside.x0 + beside.x1) / 2, (beside.y0 + beside.y1) / 2);
    CHECK(t.tab == Tab::Results && !t.fromSecond && t.to == Docks::TabDrag::To::Side && t.side == Dock::Beside && t.preview.w() > 0);
    CHECK(d.moved == tabBit(Tab::Results) && d.tabs.side == Dock::Beside && d.drag.tab == Tab::Scope && !d.swapped);
    CHECK(p.h.dragged == Surface::Main && p.a.layout().buttons.size() > 0);   // no window: it all happened here
    // Messages dragged onto the second panel joins it; dragged from there onto the scope panel, it goes back.
    DockGeom g = dockGeom(p.a.ui);
    CHECK(p.at(Act::TabMessages, x, y));
    t = p.drag(x, y, g.tabs.x0 + 60, g.tabs.y1 - 40);
    CHECK(t.to == Docks::TabDrag::To::Join && d.moved == (tabBit(Tab::Results) | tabBit(Tab::Messages)) && d.tab2 == Tab::Messages);
    CHECK(p.at(Act::TabMessages, x, y, true) && g.tabs.has(x, y));
    t = p.drag(x, y, g.scope.x0 + 40, g.scope.y1 - 40);
    CHECK(t.fromSecond && t.to == Docks::TabDrag::To::Back && d.moved == tabBit(Tab::Results) && p.a.ui.tab == Tab::Messages && !d.swapped);
    // Let go over its own panel: nothing changes.
    CHECK(p.at(Act::TabResults, x, y, true));
    t = p.drag(x, y, g.tabs.x0 + 80, g.tabs.y1 - 30);
    CHECK(t.to == Docks::TabDrag::To::None && d.moved == tabBit(Tab::Results) && d.tabs.side == Dock::Beside);
    // To the right edge: the second panel docks there.
    CHECK(p.at(Act::TabResults, x, y, true));
    t = p.drag(x, y, 1592, 420);
    CHECK(t.to == Docks::TabDrag::To::Side && t.side == Dock::Right && d.tabs.side == Dock::Right && dockGeom(p.a.ui).tabs.x1 == 1600);
    // Over the drawing, away from the markers: a window of its own where the mouse let go.
    g = dockGeom(p.a.ui);
    CHECK(p.at(Act::TabResults, x, y, true));
    t = p.drag(x, y, g.canvas.x0 + 120, g.canvas.y0 + 80);
    CHECK(t.to == Docks::TabDrag::To::Window && d.floating(Surface::Tabs) && p.h.placed == Surface::Tabs && p.h.px == g.canvas.x0 + 80);
    // From its window (the real window tells where the mouse is in the main one) back onto the scope panel.
    CHECK(p.at(Act::TabResults, x, y, true) && x > kTabsFloatX);
    g = dockGeom(p.a.ui);
    p.h.real = true;
    p.h.mx = x - kTabsFloatX;   // still over its own window's spot at first
    p.h.my = y;
    p.a.mouseMove(x, y, {}); p.a.mouseDown(MouseButton::Left, x, y, {});
    p.a.mouseMove(x + 12, y + 20, {});
    p.h.mx = g.scope.x0 + 40;
    p.h.my = g.scope.y1 - 40;
    p.a.mouseMove(x + 300, y + 900, {});
    CHECK(d.drag.to == Docks::TabDrag::To::Back && d.drag.fromSecond);
    p.a.mouseUp(MouseButton::Left, x + 300, y + 900, {});
    CHECK(d.moved == 0 && p.a.ui.tab == Tab::Results && !d.swapped && !d.floating(Surface::Tabs) && d.drag.tab == Tab::Scope);
    p.h.real = false;
    // Made again, it goes where it was last: floating.  Its header still hands the window to the window.
    p.a.moveTab(Tab::Messages, true);
    CHECK(d.floating(Surface::Tabs));
    p.a.dock(Surface::Tabs, Dock::Right);
    const Rc r = dockGeom(p.a.ui).tabs;
    p.a.mouseMove(r.x0 + 30, r.y0 + 6, {}); p.a.mouseDown(MouseButton::Left, r.x0 + 30, r.y0 + 6, {});
    p.a.mouseMove(r.x0 + 80, r.y0 + 60, {}); p.a.mouseUp(MouseButton::Left, r.x0 + 80, r.y0 + 60, {});
    CHECK(p.h.dragged == Surface::Tabs && !d.swapped);
}

TEST(tabs_split_icon_and_splitter) {   // one click: beside the scope; again (in the second panel): back
    Person p;
    const Docks& d = p.a.ui.docks;
    float x = 0, y = 0;
    bool found = false;
    for (const Button& b : p.a.layout().buttons)
        if (b.act == Act::Math && b.key == "split|" + std::to_string(static_cast<int>(Tab::Results))) x = (b.r.x0 + b.r.x1) / 2, y = (b.r.y0 + b.r.y1) / 2, found = true;
    CHECK(found);
    p.a.ui.menu.open = false;
    p.click(x, y);
    CHECK(d.moved == tabBit(Tab::Results) && d.tabs.side == Dock::Beside && d.tab2 == Tab::Results);
    // The splitter between them changes their shares.
    DockGeom g = dockGeom(p.a.ui);
    Rc split;
    for (const DockGeom::Split& sp : g.splits) if (sp.side == Dock::Beside) split = sp.r;
    CHECK(split.w() > 0 && split.x0 >= g.scope.x1 - 1 && split.x1 <= g.tabs.x0 + 1);
    const float sx = (split.x0 + split.x1) / 2, sy = (split.y0 + split.y1) / 2;
    p.a.mouseMove(sx, sy, {}); p.a.mouseDown(MouseButton::Left, sx, sy, {});
    p.a.mouseMove(sx - 100, sy, {}); p.a.mouseUp(MouseButton::Left, sx - 100, sy, {});
    g = dockGeom(p.a.ui);
    CHECK(d.besideShare > 0.5f && g.tabs.x0 < split.x0 - 90 && g.tabs.x0 > split.x0 - 110);
    // In the second panel, its icon puts it back.
    bool back = false;
    const UiLayout l2 = p.a.enterSecond();
    p.a.leaveSecond();
    for (const Button& b : l2.buttons)
        if (b.act == Act::Math && b.key == "split|" + std::to_string(static_cast<int>(Tab::Results))) x = (b.r.x0 + b.r.x1) / 2, y = (b.r.y0 + b.r.y1) / 2, back = true;
    CHECK(back && g.tabs.has(x, y));
    p.click(x, y);
    CHECK(d.moved == 0 && p.a.ui.tab == Tab::Results && !d.swapped);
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

TEST(tabs_viewer_tools_stay_inside) {   // Results beside the scope: the viewer's tools inside its panel, the rest in More
    Person p;
    p.a.moveTab(Tab::Results, true);
    p.a.command(Act::RunAnalysis);
    p.a.waitForJobs();
    for (const float w : {1600.0f, 1300.0f, 1100.0f}) {
        p.a.resize(w, 1000);
        const UiLayout l2 = p.a.enterSecond();
        p.a.leaveSecond();
        const Rc panel = dockGeom(p.a.ui).tabs;
        size_t inside = 0;
        const Button* more = nullptr;
        for (const Button& b : l2.buttons) {
            const bool tool = b.act == Act::ViewFit || b.act == Act::ViewCursors || b.act == Act::ViewLogX || b.act == Act::ViewLogY ||
                              b.act == Act::AddPane || b.act == Act::RemovePane || b.act == Act::ViewProbe || b.act == Act::AddMath ||
                              b.act == Act::ExportCsv || b.act == Act::ViewPart || (b.act == Act::Math && b.key.rfind("vmore:", 0) == 0);
            if (!tool) continue;
            CHECK(b.r.x0 >= panel.x0 && b.r.x1 <= panel.x1);
            if (b.act == Act::Math) more = &b; else ++inside;
        }
        CHECK(more != nullptr ? static_cast<size_t>(std::atoi(more->key.c_str() + 6)) == inside : inside >= 9);
    }
}
