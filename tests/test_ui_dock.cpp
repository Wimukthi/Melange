// tests/test_ui_dock.cpp - the panels docked on the sides of the window the way a person moves them: each side's
// place, panels sharing a column, the drawing keeping its middle, the drop markers and where they put a panel, the
// header that starts a drag (the window takes it over), the splitters, Dock putting a panel back where it was, the
// palette in a window of its own, and Reset.
#include "../src/app/app.h"
#include "../src/app/theme.h"
#include "check.h"
using namespace ohm;
namespace {
struct Fake : Host {
    Surface dragged = Surface::Main; float gx = -1, gy = -1;
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc&, const std::string&) override {}
    void hideEdit() override {}
    void dragPanel(Surface p, float x, float y) override { dragged = p; gx = x; gy = y; }
};
struct Person {
    Fake h; App a{h};
    Person() { a.resize(1600, 1000); a.openExample("rc-charge"); }
    void drag(float x0, float y0, float x1, float y1) {
        a.mouseMove(x0, y0, {}); a.mouseDown(MouseButton::Left, x0, y0, {});
        a.mouseMove((x0 + x1) / 2, (y0 + y1) / 2, {}); a.mouseMove(x1, y1, {}); a.mouseUp(MouseButton::Left, x1, y1, {});
    }
    const Button* find(Act act, const std::string& k = "") { static UiLayout l; l = a.layout(); for (auto& b : l.buttons) if (b.act == act && (k.empty() || b.key == k)) return &b; return nullptr; }
    Vec middle() { const Rc c = a.layout().canvas; return a.ui.toGrid((c.x0 + c.x1) / 2, (c.y0 + c.y1) / 2); }
};
bool inside(const Rc& outer, const Rc& r) { return r.x0 >= outer.x0 - 0.01f && r.y0 >= outer.y0 - 0.01f && r.x1 <= outer.x1 + 0.01f && r.y1 <= outer.y1 + 0.01f; }
bool near(float a, float b) { return a > b - 0.5f && a < b + 0.5f; }
}  // namespace

TEST(dock_default_layout) {
    Person p;
    const UiLayout l = p.a.layout();
    CHECK(l.palette.x0 == 0 && near(l.palette.w(), 150) && l.palette.y0 == theme::kToolbarH);
    CHECK(near(l.props.x1, 1600) && near(l.props.w(), 240) && near(l.canvas.x0, 150) && near(l.canvas.x1, 1360));
    CHECK(near(l.scope.x0, 150) && near(l.scope.x1, 1360) && near(l.scope.y1, 1000 - theme::kStatusH) && l.scopeHead == 2 * theme::kScopeHeaderH + 2);   // the tabs, the controls
    for (const char* k : {"palette", "scope", "props"}) CHECK(p.find(Act::PanelGrip, k) != nullptr);
    for (const char* k : {"left", "right", "bottom"}) CHECK(p.find(Act::Splitter, k) != nullptr);
    CHECK(p.find(Act::Splitter, "top") == nullptr);
    CHECK(l.paletteList.y0 == l.palette.y0 + theme::kPanelHeadH);
}

TEST(dock_sides) {
    Person p;
    const Vec mid = p.middle();
    p.a.dock(Surface::Scope, Dock::Left);   // shares the left column with the palette, below it
    UiLayout l = p.a.layout();
    CHECK(l.scope.x0 == 0 && near(l.palette.x1, l.scope.x1) && near(l.palette.y1, l.scope.y0) && l.palette.y0 < l.scope.y0);
    CHECK(near(l.canvas.x0, l.scope.x1) && near(l.canvas.y1, 1000 - theme::kStatusH) && l.scopeHead >= 3 * theme::kScopeHeaderH);   // narrow: more rows
    const Vec m2 = p.middle();
    NEAR(m2.x, mid.x, 1e-9); NEAR(m2.y, mid.y, 1e-9);   // the drawing keeps its middle
    for (const Button& b : l.buttons)   // the scope's own buttons stay inside it, none on top of another in its header
        if (b.act == Act::Pause || b.act == Act::PickAnalysis || b.act == Act::DetachScope || b.act == Act::Trigger) CHECK(inside(l.scope, b.r));
    const Button* pause = p.find(Act::Pause); const Button* trig = p.find(Act::Trigger);
    CHECK(pause != nullptr && trig != nullptr && (trig->r.y0 >= pause->r.y1 || trig->r.x0 >= pause->r.x1));
    p.a.dock(Surface::Scope, Dock::Top);
    l = p.a.layout();
    CHECK(l.scope.y0 == theme::kToolbarH && near(l.canvas.y0, l.scope.y1 + theme::kSplitterH / 2) && p.find(Act::Splitter, "top") != nullptr);
    p.a.dock(Surface::Palette, Dock::Right);   // after the properties in the right column
    l = p.a.layout();
    CHECK(near(l.palette.x1, 1600) && near(l.props.y1, l.palette.y0) && l.canvas.x0 == 0 && p.find(Act::Splitter, "left") == nullptr);
    p.a.dock(Surface::Palette, Dock::Top);   // the palette goes only left or right
    CHECK(p.a.ui.docks.palette.side == Dock::Right);
    p.a.ui.docks.props.width = 5000;   // the drawing always keeps some room
    CHECK(p.a.layout().canvas.w() >= 199);
}

TEST(dock_markers_and_drop) {
    Person p;
    p.a.dock(Surface::Props, Dock::Float);
    const std::vector<DockMarker> pm = dockMarkers(p.a.ui, Surface::Props);
    CHECK(pm.size() == 4);   // left and right, each in the cross and at the window's edge
    for (const DockMarker& m : pm) CHECK(m.side == Dock::Left || m.side == Dock::Right);
    CHECK(dockMarkers(p.a.ui, Surface::Scope).size() == 8);
    const DockMarker* left = nullptr;
    for (const DockMarker& m : pm) if (m.side == Dock::Left && m.r.x0 < 100) left = &m;
    CHECK(left != nullptr);
    p.a.dockHover(Surface::Props, 800, 120);   // nowhere: the markers show, no place
    CHECK(p.a.ui.dockDrag == Surface::Props && p.a.ui.dockTarget == Dock::Float);
    p.a.dockHover(Surface::Props, 1580, 200);   // the strip along an edge docks there too
    CHECK(p.a.ui.dockTarget == Dock::Right);
    p.a.dockHover(Surface::Props, 800, 960);   // not below: the properties go only left or right
    CHECK(p.a.ui.dockTarget == Dock::Float);
    p.a.dockHover(Surface::Props, 1580, 20);   // over the toolbar: nothing
    CHECK(p.a.ui.dockTarget == Dock::Float);
    const Rc preview = left->preview;
    p.a.dockHover(Surface::Props, (left->r.x0 + left->r.x1) / 2, (left->r.y0 + left->r.y1) / 2);
    CHECK(p.a.ui.dockTarget == Dock::Left);
    p.a.dockDrop();
    const UiLayout l = p.a.layout();
    CHECK(p.a.ui.docks.props.side == Dock::Left && p.a.ui.dockDrag == Surface::Main && near(l.props.x0, preview.x0) && near(l.props.y0, preview.y0) &&
          near(l.props.x1, preview.x1) && near(l.props.y1, preview.y1));
    p.a.dock(Surface::Scope, Dock::Float);
    p.a.dockHover(Surface::Scope, 800, 120);
    p.a.dockDrop();   // let go away from the markers: it stays in its window
    CHECK(p.a.ui.docks.floating(Surface::Scope) && p.a.ui.dockDrag == Surface::Main);
}

TEST(dock_header_drag) {
    Person p;
    UiLayout l = p.a.layout();
    p.drag(l.palette.x0 + 40, l.palette.y0 + 10, l.palette.x0 + 70, l.palette.y0 + 40);
    CHECK(p.h.dragged == Surface::Palette && near(p.h.gx, 40) && near(p.h.gy, 10));
    p.h.dragged = Surface::Main;
    const Button* pause = p.find(Act::Pause);   // a button in a header is a button, not the place to pick it up
    CHECK(pause != nullptr);
    const Rc pr = pause->r;
    p.drag((pr.x0 + pr.x1) / 2, (pr.y0 + pr.y1) / 2, (pr.x0 + pr.x1) / 2 - 60, (pr.y0 + pr.y1) / 2 - 60);
    CHECK(p.h.dragged == Surface::Main && p.a.ui.scopePaused);
    l = p.a.layout();
    p.a.mouseMove(l.scope.x0 + 6, l.scope.y0 + 8, {});
    CHECK(p.a.cursor() == Cursor::Move);
    p.a.mouseDown(MouseButton::Left, l.scope.x0 + 6, l.scope.y0 + 8, {});   // a click without travel is nothing
    p.a.mouseUp(MouseButton::Left, l.scope.x0 + 6, l.scope.y0 + 8, {});
    CHECK(p.h.dragged == Surface::Main && !p.a.ui.docks.floating(Surface::Scope));
    p.drag(l.scope.x0 + 6, l.scope.y0 + 8, l.scope.x0 + 6, l.scope.y0 - 200);
    CHECK(p.h.dragged == Surface::Scope && near(p.h.gx, 6) && near(p.h.gy, 8));
}

TEST(dock_splitters) {
    Person p;
    p.a.mouseMove(151, 300, {});
    CHECK(p.a.cursor() == Cursor::SizeWE);
    p.drag(151, 300, 221, 300);
    CHECK(near(p.a.ui.docks.palette.width, 221) && near(p.a.layout().canvas.x0, 221));
    p.drag(1359, 300, 1259, 300);
    CHECK(near(p.a.ui.docks.props.width, 341) && near(p.a.layout().props.x0, 1259));
    const Button* b = p.find(Act::Splitter, "bottom");
    CHECK(b != nullptr);
    const float y = (b->r.y0 + b->r.y1) / 2;
    p.drag(700, y, 700, y - 100);
    CHECK(p.a.ui.scopeShare > 0.35f + 0.05f && p.a.cursor() == Cursor::SizeNS);   // still over it
    p.drag(151 + 70, 300, 30, 300);   // no narrower than the palette can be
    CHECK(near(p.a.ui.docks.palette.width, minWidth(Surface::Palette)));
}

TEST(dock_home_and_reset) {
    Person p;
    p.a.dock(Surface::Scope, Dock::Right);
    p.a.command(Act::DetachScope);
    CHECK(p.a.ui.docks.floating(Surface::Scope) && p.a.ui.docks.scope.home == Dock::Right);
    CHECK(p.a.ui.docks.scope.fw >= 440 && p.a.ui.docks.scope.fh > 400);   // its window as big as it was docked
    p.a.command(Act::DetachScope);   // Dock: back where it was
    CHECK(p.a.ui.docks.scope.side == Dock::Right);
    p.a.command(Act::DetachPalette);
    CHECK(p.a.ui.docks.floating(Surface::Palette));
    const UiLayout l = p.a.layout();
    CHECK(l.canvas.x0 == 0 && l.palette.x0 == kPaletteFloatX);
    const Button* res = nullptr;   // the palette's cells are in its window and work there
    for (const Button& b : l.buttons) if (b.act == Act::PlaceKind && b.kind == "R") res = &b;
    CHECK(res != nullptr && surfaceAt(p.a.ui, res->r.x0, res->r.y0) == Surface::Palette);
    const float cx = (res->r.x0 + res->r.x1) / 2, cy = (res->r.y0 + res->r.y1) / 2;
    p.a.mouseMove(cx, cy, {}); p.a.mouseDown(MouseButton::Left, cx, cy, {}); p.a.mouseUp(MouseButton::Left, cx, cy, {});
    CHECK(p.a.ui.mode == Mode::Place && p.a.ui.placeKind == "R");
    p.a.ui.scopeShare = 0.6f;
    p.a.command(Act::ResetPanels);
    const UiLayout r = p.a.layout();
    CHECK(p.a.ui.docks.palette.side == Dock::Left && p.a.ui.docks.scope.side == Dock::Bottom && p.a.ui.docks.props.side == Dock::Right);
    CHECK(near(r.palette.w(), 150) && near(r.props.w(), 240) && p.a.ui.scopeShare == 0.35f);
}
