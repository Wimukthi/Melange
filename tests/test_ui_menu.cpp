// tests/test_ui_menu.cpp - context menus used the way a person does: a right click on a part, a wire, the empty sheet,
// a plot pane and a signal row; the mouse and the keys in the menu; the menu kept inside the window.
#include "../src/app/app.h"
#include "../src/app/viewer.h"
#include <cmath>
#include "check.h"
using namespace ohm;
namespace {
struct Fake : Host {
    bool editing = false; std::string text;
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc&, const std::string& t) override { editing = true; text = t; }
    void hideEdit() override { editing = false; }
};
struct Person {
    Fake h; App a{h};
    Person() { a.resize(1600, 1000); }
    void click(float x, float y, MouseButton b = MouseButton::Left) { a.mouseMove(x, y, {}); a.mouseDown(b, x, y, {}); a.mouseUp(b, x, y, {}); }
    void right(Pt g) { click(a.ui.sx(g.x), a.ui.sy(g.y), MouseButton::Right); }
    void rightAt(double x, double y) { click(a.ui.sx(x), a.ui.sy(y), MouseButton::Right); }
    const MenuItem* entry(const std::string& label) { for (const MenuItem& it : a.ui.menu.items) if (it.label == label) return &it; return nullptr; }
    bool choose(const std::string& label) {
        const MenuGeom g = menuGeom(a.ui);
        for (size_t i = 0; i < g.rows.size(); ++i)
            if (a.ui.menu.items[i].label == label) { const Rc r = g.rows[i]; click((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2); return true; }
        return false;
    }
    const Part* part(const std::string& id) { for (const Part& p : a.ed.doc().parts) if (p.comp.id == id) return &p; return nullptr; }
    const Button* button(Act act, const std::string& key = "") { static UiLayout l; l = a.layout(); for (auto& b : l.buttons) if (b.act == act && (key.empty() || b.key == key)) return &b; return nullptr; }
};
}  // namespace

TEST(ui_menu_on_parts_and_sheet) {
    Person p; p.a.openExample("rc-charge");
    const Pt r1 = p.part("R1")->pos;
    p.right(r1);   // selects R1, opens its menu
    CHECK(p.a.ui.menu.open && p.a.ed.selectedParts().size() == 1);
    CHECK(p.entry("Edit value") && p.entry("Rotate") && p.entry("Rotate")->shortcut == "Ctrl+R" && p.entry("Delete") && p.entry("Delete")->shortcut == "Del");
    CHECK(p.entry("Paste") == nullptr && p.entry("Plot its current") == nullptr);   // not on a part; no plot shown
    CHECK(p.choose("Edit value") && !p.a.ui.menu.open && p.h.editing && p.h.text == "1k");
    p.a.editCancelled();
    p.right(r1); CHECK(p.choose("Copy"));
    p.right(r1); CHECK(p.choose("Delete") && p.part("R1") == nullptr);
    // the empty sheet: paste where it was clicked, undo
    const Rc cv = p.a.layout().canvas;
    const Vec eg = p.a.ui.toGrid(cv.x0 + 40, cv.y0 + 40);
    const Pt e{ static_cast<int>(std::lround(eg.x)), static_cast<int>(std::lround(eg.y)) };
    p.right(e);
    CHECK(p.a.ui.menu.open && p.entry("Paste") && p.entry("Paste")->enabled && p.entry("Undo")->enabled && !p.entry("Redo")->enabled);
    CHECK(p.choose("Paste") && p.a.ed.selectedParts().size() == 1);
    const Part& pasted = p.a.ed.doc().parts[static_cast<size_t>(p.a.ed.selectedParts()[0])];
    CHECK(pasted.comp.type == "R" && pasted.pos == e);
    const Vec fg = p.a.ui.toGrid(cv.x0 + 40, cv.y1 - 40);
    const Pt f{ static_cast<int>(std::lround(fg.x)), static_cast<int>(std::lround(fg.y)) };   // empty too
    p.right(f); CHECK(p.choose("Undo") && p.part("R1") == nullptr);
    p.right(f); CHECK(p.choose("Undo") && p.part("R1") != nullptr);
    // placing from the menu
    p.right(f); CHECK(p.choose("Net label") && p.a.ui.mode == Mode::Place && p.a.ui.placeType == Part::Type::Label);
    // in Place mode the right button still turns the ghost, no menu
    p.right(f); CHECK(!p.a.ui.menu.open && p.a.ui.placeRot == 1);
    p.a.key(App::kEscape, {}, false);
    // a net label on a pin, from the menu
    const Pt pin = pinPositions(*p.part("R1"))[1];
    p.right(pin); CHECK(p.choose("Net label here"));
    bool labelled = false;
    for (const Part& q : p.a.ed.doc().parts) labelled = labelled || (q.type == Part::Type::Label && q.pos == pin);
    CHECK(labelled);
}

TEST(ui_menu_mouse_and_keys) {
    Person p; p.a.openExample("rc-charge");
    const Pt r1 = p.part("R1")->pos;
    p.right(r1);
    // a left press outside closes it and does nothing else: R1 stays selected
    p.click(5, p.a.ui.h - 5); CHECK(!p.a.ui.menu.open && p.a.ed.selectedParts().size() == 1);
    // the menu key: the first entry highlighted, the arrows skip separators, Enter does it, Escape closes
    p.a.mouseMove(p.a.ui.sx(r1.x), p.a.ui.sy(r1.y), {});
    p.a.key(App::kMenu, {}, false);
    CHECK(p.a.ui.menu.open && p.a.ui.menu.hot == 0 && p.a.ui.menu.items[0].label == "Edit value");
    p.a.key(App::kDown, {}, false); p.a.key(App::kDown, {}, false); p.a.key(App::kDown, {}, false);   // Rotate, Mirror, Copy
    CHECK(p.a.ui.menu.items[static_cast<size_t>(p.a.ui.menu.hot)].label == "Copy");
    p.a.key(App::kUp, {}, false); p.a.key(App::kUp, {}, false); p.a.key(App::kEnter, {}, false);
    CHECK(!p.a.ui.menu.open && p.part("R1")->rot == 1);
    p.a.key(App::kMenu, {}, false); p.a.key(App::kEscape, {}, false);
    CHECK(!p.a.ui.menu.open && p.a.ed.selectedParts().size() == 1);   // Escape closed only the menu
    // the hover follows the mouse; a disabled entry is never hot
    { const Rc cv = p.a.layout().canvas; p.click(cv.x0 + 40, cv.y0 + 40, MouseButton::Right); }
    const MenuGeom g = menuGeom(p.a.ui);
    for (size_t i = 0; i < g.rows.size(); ++i) {
        p.a.mouseMove((g.rows[i].x0 + g.rows[i].x1) / 2, (g.rows[i].y0 + g.rows[i].y1) / 2, {});
        const MenuItem& it = p.a.ui.menu.items[i];
        CHECK(p.a.ui.menu.hot == (it.enabled && !it.label.empty() ? static_cast<int>(i) : -1));
    }
    CHECK(p.choose("Redo") && p.a.ui.menu.open);   // disabled: does nothing, the menu stays
    // near the bottom right corner of the window the menu opens up and to the left, inside the window
    const ContextMenu was = p.a.ui.menu;
    p.a.ui.menu.x = p.a.ui.w - 5; p.a.ui.menu.y = p.a.ui.h - 5;
    const MenuGeom c = menuGeom(p.a.ui);
    CHECK(c.box.x1 <= p.a.ui.menu.x && c.box.y1 <= p.a.ui.menu.y && c.box.x0 >= 0 && c.box.y0 >= 0 && c.rows.size() == was.items.size());
    p.a.wheel(100, 100, 1, {}); CHECK(!p.a.ui.menu.open);   // the wheel closes it
}

TEST(ui_menu_in_the_viewer) {
    Person p; p.a.openExample("rc-charge"); p.a.simulate(Analysis::Type::Tran); p.a.waitForJobs();
    Viewer& v = p.a.ui.view;
    CHECK(viewerShown(v) && v.panes.size() == 1 && !v.panes[0].signals.empty());
    const std::string first = v.panes[0].signals[0];
    const ViewerGeom g = viewerGeom(v, p.a.layout().plot);
    const Rc r = g.panes[0];
    p.click((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, MouseButton::Right);
    CHECK(p.a.ui.menu.open && p.entry("Cursors") && !p.entry("Cursors")->checked && p.entry("Remove " + first) && p.entry("Remove this pane") && !p.entry("Remove this pane")->enabled);
    CHECK(p.choose("Cursors") && v.cursors);
    p.click((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, MouseButton::Right);
    CHECK(p.entry("Cursors")->checked);
    p.a.ui.menu.open = false;
    // a trace's box: show it in a new pane
    const Button* row = p.button(Act::Math, "trace|" + first);
    CHECK(row != nullptr);
    if (row != nullptr) {
        p.click((row->r.x0 + row->r.x1) / 2, (row->r.y0 + row->r.y1) / 2, MouseButton::Right);
        CHECK(p.a.ui.menu.open && p.choose("Show in a new pane") && v.panes.size() == 2 && v.panes[1].signals == std::vector<std::string>({ first }));
        const ViewerGeom g2 = viewerGeom(v, p.a.layout().plot);
        p.click((g2.panes[0].x0 + g2.panes[0].x1) / 2, (g2.panes[0].y0 + g2.panes[0].y1) / 2, MouseButton::Right);
        CHECK(p.choose("Remove " + first));
        bool gone = true; for (const auto& s : v.panes[0].signals) gone = gone && s != first;
        CHECK(gone);
    }
    // on the sheet with a plot shown: plot a voltage
    const Pt pin = pinPositions(*p.part("R1"))[1];
    p.right(pin); CHECK(p.entry("Plot this voltage") != nullptr && p.choose("Plot this voltage"));
    CHECK(p.a.ui.message.find("Added") == 0 || p.a.ui.message.find("is shown already") != std::string::npos);
}
