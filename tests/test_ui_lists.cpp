// tests/test_ui_lists.cpp - the lists under the boxes with an arrow: every choice of every part, probe and setting opens
// one, a click or the keyboard takes an option, and a long one scrolls.
#include "../src/app/app.h"
#include "../src/app/viewer.h"
#include "ai_person.h"
#include "check.h"

#include <algorithm>

using namespace ohm;

namespace {

struct Lists : aitest::Person {
    void click(float x, float y) { a.mouseMove(x, y, {}); a.mouseDown(MouseButton::Left, x, y, {}); a.mouseUp(MouseButton::Left, x, y, {}); }
    void click(const Rc& r) { click((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2); }
    Rc box(const std::string& key) {
        const std::vector<Button> in = sourcePart(a.ui, a.ed) >= 0 ? sourceGeom(a.ui, a.ed).buttons : a.layout().buttons;
        for (const Button& b : in) if (b.act == Act::Field && b.key == key) return b.r;
        return {};
    }
    std::string text(int part, const std::string& key) { for (const Field& f : a.ed.fields(part)) if (f.key == key) return f.text; return "-"; }
};

}  // namespace

TEST(lists_open_and_take_a_choice) {
    Lists p;
    const int v = p.a.ed.place(Part::Type::Component, "V", { 0, 0 }, 0);
    p.a.ed.selectPart(v);
    p.click(p.box("wave"));
    const ContextMenu& m = p.a.ui.menu;
    CHECK(m.open && m.items.size() == p.a.ed.fieldOptions(v, "wave").size() && m.items.size() >= 6);
    EQ(p.text(v, "wave"), m.items[static_cast<size_t>(m.hot)].label);   // nothing changed yet; the present one is ticked and lit
    CHECK(m.items[static_cast<size_t>(m.hot)].checked);
    const MenuGeom g = menuGeom(p.a.ui);
    CHECK(g.box.x0 >= valueBox(p.box("wave")).x0 - 60 && g.box.y0 >= p.box("wave").y0 + 20 && g.box.w() + 0.5f >= valueBox(p.box("wave")).w());
    for (size_t k = 0; k < m.items.size(); ++k) if (m.items[k].label == "Pulse") { p.click(g.rows[k]); break; }
    CHECK(!m.open);
    EQ(p.text(v, "wave"), "Pulse");
    p.a.ed.undo();
    CHECK(p.text(v, "wave") != "Pulse");   // one undo step
    // the keyboard, and a way out that changes nothing
    const std::string was = p.text(v, "wave");
    p.click(p.box("wave"));
    p.a.key(App::kDown, {}, false);
    p.a.key(App::kEscape, {}, false);
    CHECK(!m.open && p.text(v, "wave") == was);
    p.click(p.box("wave"));
    p.a.key(App::kDown, {}, false);
    const std::string next = m.items[static_cast<size_t>(m.hot)].label;
    p.a.key(App::kEnter, {}, false);
    CHECK(next != was && p.text(v, "wave") == next);
    p.click(p.box("wave"));
    p.click(700, 400);   // beside it: closes, nothing more
    CHECK(!m.open && p.text(v, "wave") == next && p.a.ed.selectedParts().size() == 1);
}

TEST(lists_of_every_choice) {   // what a list offers is taken as offered, for every kind of part
    Editor e;
    int seen = 0;
    for (const TypeInfo& ti : partTypes()) {
        e.load(Schematic{});
        const int i = e.place(Part::Type::Component, ti.name, { 0, 0 }, 0);
        if (i < 0) continue;
        for (const Field& f : e.fields(i)) {
            if (!f.choice) { CHECK_MSG(e.fieldOptions(i, f.key).empty(), ti.name + " " + f.key); continue; }
            const std::vector<std::string> options = e.fieldOptions(i, f.key);
            CHECK_MSG(options.size() >= 2 && std::find(options.begin(), options.end(), e.fieldOption(i, f.key)) != options.end(), ti.name + " " + f.key);
            for (const std::string& o : options) {
                std::string error;
                CHECK_MSG(e.setField(i, f.key, o, error) && e.fieldOption(i, f.key) == o, ti.name + " " + f.key + " " + o + ": " + error);
                ++seen;
            }
        }
    }
    CHECK(seen > 20);
    e.load(Schematic{});
    e.place(Part::Type::Component, "R", { 0, 0 }, 0);
    const int probe = e.place(Part::Type::Probe, "", { 5, 0 }, 0);
    e.setReal(true);
    for (const int i : { 0, probe })
        for (const Field& f : e.fields(i))
            for (const std::string& o : f.choice ? e.fieldOptions(i, f.key) : std::vector<std::string>{}) {
                std::string error;
                CHECK_MSG(e.setField(i, f.key, o, error) && e.fieldOption(i, f.key) == o, f.key + " " + o + ": " + error);
            }
    CHECK(e.fieldOptions(probe, "of").size() == 2 && e.fieldOptions(0, "kind").size() > 2);
}

TEST(lists_too_long_scroll) {
    Lists p;
    for (int k = 0; k < 60; ++k) p.a.ed.place(Part::Type::Component, "R", { 5 * (k % 10), 4 * (k / 10) }, 0);
    const int probe = p.a.ed.place(Part::Type::Probe, "", { 60, 0 }, 0);
    p.a.ed.selectPart(probe);
    p.click(p.box("of"));
    const ContextMenu& m = p.a.ui.menu;
    MenuGeom g = menuGeom(p.a.ui);
    CHECK(m.items.size() == 61 && g.below && !g.above && g.box.y1 <= p.a.ui.h && g.rows[0].h() > 0 && g.rows[60].h() <= 0);
    p.a.wheel(g.rows[1].x0 + 9, g.rows[1].y0 + 9, -100, {});
    g = menuGeom(p.a.ui);
    CHECK(m.open && g.above && !g.below && g.rows[60].h() > 0 && g.rows[60].y1 <= g.box.y1 && g.rows[0].h() <= 0);
    p.click(g.rows[60]);
    CHECK(!m.open && p.a.ed.doc().parts[static_cast<size_t>(probe)].comp.model == "R60");
    p.click(p.box("of"));   // opened again it shows the present one
    g = menuGeom(p.a.ui);
    CHECK(m.hot == 60 && g.rows[60].h() > 0);
    p.a.key(App::kDown, {}, false);   // wraps to the first, in view
    CHECK(m.hot == 0 && menuGeom(p.a.ui).rows[0].h() > 0);
}
