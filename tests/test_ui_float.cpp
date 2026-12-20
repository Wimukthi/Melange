// tests/test_ui_float.cpp - detached panels used the way a person does: the scope and the properties undocked into
// windows of their own (their own coordinates, far right of the main window), buttons and the edit box there, the
// drawing taking the room, menus kept inside the panel's window, docking back; and the layout kept between runs.
#include "../src/app/app.h"
#include "../src/app/viewer.h"
#include "check.h"
using namespace ohm;
namespace {
struct Fake : Host {
    bool editing = false; Rc at;
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc& r, const std::string&) override { editing = true; at = r; }
    void hideEdit() override { editing = false; }
};
struct Person {
    Fake h; App a{h};
    Person() { a.resize(1600, 1000); }
    void click(float x, float y, MouseButton b = MouseButton::Left) { a.mouseMove(x, y, {}); a.mouseDown(b, x, y, {}); a.mouseUp(b, x, y, {}); }
    const Button* find(Act act, const std::string& k = "") { static UiLayout l; l = a.layout(); for (auto& b : l.buttons) if (b.act == act && (k.empty() || b.key == k)) return &b; return nullptr; }
    bool press(Act act, const std::string& k = "") { const Button* b = find(act, k); if (b == nullptr || !b->enabled) return false; click((b->r.x0 + b->r.x1) / 2, (b->r.y0 + b->r.y1) / 2); return true; }
    const Part* part(const std::string& id) { for (const Part& p : a.ed.doc().parts) if (p.comp.id == id) return &p; return nullptr; }
};
bool inside(const Rc& outer, const Rc& r) { return r.x0 >= outer.x0 && r.y0 >= outer.y0 && r.x1 <= outer.x1 && r.y1 <= outer.y1; }
}  // namespace

TEST(ui_scope_undocked) {
    Person p; p.a.openExample("rc-charge");
    const UiLayout before = p.a.layout();
    const Vec mid = p.a.ui.toGrid((before.canvas.x0 + before.canvas.x1) / 2, (before.canvas.y0 + before.canvas.y1) / 2);
    CHECK(p.press(Act::DetachScope) && p.a.ui.docks.floating(Surface::Scope));
    const UiLayout l = p.a.layout();
    const Rc win = surfaceRect(p.a.ui, Surface::Scope);
    CHECK(inside(win, l.scope) && l.scope.x0 == kScopeFloatX && l.canvas.y1 == l.status.y0 && l.canvas.h() > before.canvas.h());
    const Vec mid2 = p.a.ui.toGrid((l.canvas.x0 + l.canvas.x1) / 2, (l.canvas.y0 + l.canvas.y1) / 2);
    NEAR(mid2.x, mid.x, 1e-9); NEAR(mid2.y, mid.y, 1e-9);   // the drawing keeps its middle
    for (const Button& b : l.buttons) CHECK(b.act != Act::Splitter || b.key == "left" || b.key == "right");   // the scope's is gone
    const Button* pause = p.find(Act::Pause);
    CHECK(pause != nullptr && inside(win, pause->r) && surfaceAt(p.a.ui, pause->r.x0, pause->r.y0) == Surface::Scope);
    CHECK(p.press(Act::Pause) && p.a.ui.scopePaused);   // clicks in the panel's window work there
    p.a.resizeSurface(Surface::Scope, 1200, 500);
    CHECK(p.a.layout().scope.w() == 1200 && p.a.layout().scope.h() == 500);
    // the Results tab in the window: a right click on its plot opens a menu inside that window
    p.a.simulate(Analysis::Type::Tran); p.a.waitForJobs();
    CHECK(p.a.ui.tab == Tab::Results && viewerShown(p.a.ui.view));
    const ViewerGeom g = viewerGeom(p.a.ui.view, p.a.layout().plot);
    const Rc pane = g.panes[0];
    p.click(pane.x1 - 4, pane.y1 - 4, MouseButton::Right);
    CHECK(p.a.ui.menu.open && inside(surfaceRect(p.a.ui, Surface::Scope), menuGeom(p.a.ui).box));
    p.a.key(App::kEscape, {}, false);
    CHECK(p.press(Act::DetachScope) && !p.a.ui.docks.floating(Surface::Scope) && p.a.layout().scope.x0 < 2000);   // docked again
}

TEST(ui_props_undocked) {
    Person p; p.a.openExample("rc-charge");
    CHECK(p.press(Act::DetachProps) && p.a.ui.docks.floating(Surface::Props));
    const UiLayout l = p.a.layout();
    CHECK(l.props.x0 == kPropsFloatX && l.canvas.x1 == p.a.ui.w);   // the drawing takes the column
    const Part* r1 = p.part("R1");
    p.click(p.a.ui.sx(r1->pos.x), p.a.ui.sy(r1->pos.y));
    CHECK(p.a.ed.selectedParts().size() == 1);
    CHECK(p.press(Act::Field, "value") && p.h.editing && p.h.at.x0 >= kPropsFloatX);   // the edit box opens in that window
    p.a.editDone("2.2k");
    CHECK(p.part("R1")->comp.get("value") == 2200);
    p.click(p.a.ui.sx(r1->pos.x), p.a.ui.sy(r1->pos.y));
    CHECK(p.press(Act::Field, "value") && p.h.editing);
    CHECK(p.press(Act::DetachProps) && !p.a.ui.docks.floating(Surface::Props) && !p.h.editing);   // docking ends the typing
    CHECK(p.a.layout().props.x1 == p.a.ui.w);
}

TEST(saved_layout_text) {
    SavedLayout l;
    l.main = { 10, -20, 1600, 1000 }; l.maximized = true; l.scopeShare = 0.5f;
    l.docks.scope.side = Dock::Float; l.docks.scope.home = Dock::Left; l.places[1] = { 2000, 100, 900, 420 }; l.places[2] = { 30, 40, 280, 640 };
    l.docks.palette.side = l.docks.palette.home = Dock::Right; l.docks.palette.width = 180; l.docks.palette.order = 2;
    const std::string t = formatLayout(l);
    SavedLayout r;
    CHECK(parseLayout(t, r) && formatLayout(r) == t && r.docks.floating(Surface::Scope) && r.docks.scope.home == Dock::Left && !r.docks.floating(Surface::Props));
    CHECK(r.maximized && r.main.x == 10 && r.places[1].w == 900 && r.docks.palette.side == Dock::Right && r.docks.palette.width == 180 && r.docks.palette.order == 2);
    // version 1: the scope's window, the properties docked
    CHECK(parseLayout("Melange layout 1\nmain 1 2 800 600 0\nshare 0.4\nscope 1 50 60 700 300\nprops 0 0 0 0 0\n", r));
    CHECK(r.docks.floating(Surface::Scope) && r.docks.scope.home == Dock::Bottom && r.places[1].x == 50 && !r.docks.floating(Surface::Props) && r.scopeShare == 0.4f);
    CHECK(!parseLayout("Melange layout 2\npalette top left 150 0 0 0 0 0\n", r));   // the palette never goes on top
    CHECK(parseLayout(t + "later something 1 2 3\n", r));   // lines it does not know are skipped
    SavedLayout keep = r;
    CHECK(!parseLayout("not a layout\n", r) && !parseLayout("Melange layout 1\nshare 3\n", r) && !parseLayout("Melange layout 1\nmain 1 2 x\n", r));
    CHECK(formatLayout(r) == formatLayout(keep));   // a bad text leaves it as it was
}
