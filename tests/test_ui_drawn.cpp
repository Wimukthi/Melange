// tests/test_ui_drawn.cpp - the component editor filled in from a drawing and for a logic chip: the menu entries, the list of
// sheets, examples, the program and the function table; the layout.
#include "../src/app/app.h"
#include "../src/app/component_geom.h"
#include "check.h"
using namespace ohm;
namespace {
struct Fake : Host {
    std::string saved, savedName, text; bool editing = false, many = false;
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc&, const std::string& t) override { text = t; editing = true; many = false; }
    void showText(const Rc&, const std::string& t) override { text = t; editing = many = true; }
    void hideEdit() override { editing = many = false; }
    std::string modelText(ModelFrom from, const std::string& name) override { return from == ModelFrom::Own && name == savedName ? saved : ""; }
    std::string saveComponent(const std::string& name, const std::string& t) override { savedName = name; saved = t; return {}; }
};
Part part(const char* type, const char* id, int x, int y, int rot = 0) { Part p; p.comp.type = type; p.comp.id = id; p.pos = { x, y }; p.rot = rot; if (*type == 'R') p.comp.set("value", 1000); if (*type == 'C') p.comp.set("value", 1e-6); return p; }
Part port(const char* name, int x, int y, int rot) { Part p; p.type = Part::Type::Label; p.comp.type = "port"; p.comp.expr = name; p.comp.id = std::string("L") + name; p.pos = { x, y }; p.rot = rot; return p; }
Schematic document() {   // two resistors in a row with a third behind; a sheet FILTER with ports, one EMPTY without
    Schematic s; s.title = "Test bench"; s.parts = { part("R", "R1", 10, 10), part("R", "R2", 14, 10), part("R", "R3", 18, 10), part("R", "R4", 6, 10) };
    Sheet f; f.name = "FILTER"; f.parts = { part("R", "R1", 10, 10), part("C", "C1", 12, 12, 1), port("IN", 8, 10, 2), port("OUT", 12, 10, 0), port("GND", 12, 14, 1) };
    Sheet e; e.name = "EMPTY"; e.parts = { part("R", "R1", 10, 10) }; s.sheets = { f, e };
    Part x = part("X", "X1", 30, 10); x.comp.model = "sheet"; x.comp.subckt = "FILTER"; x.comp.nodes = { "IN", "GND", "OUT" }; s.parts.push_back(x);
    return s;
}
struct Person {
    Fake h; App a{h};
    Person() { a.resize(1600, 1000); a.newFile(); }
    ComponentForm& f() { return a.ui.component; }
    void click(float x, float y) { a.mouseMove(x, y, {}); a.mouseDown(MouseButton::Left, x, y, {}); a.mouseUp(MouseButton::Left, x, y, {}); }
    bool form(const std::string& k) { for (const Button& b : componentGeom(a.ui).buttons) if (b.key == k) { click((b.r.x0 + b.r.x1) / 2, (b.r.y0 + b.r.y1) / 2); return true; } return false; }
    bool sheet(const std::string& label) { for (const Button& b : componentGeom(a.ui).buttons) if (b.key.rfind("sheet:", 0) == 0 && b.label.rfind(label, 0) == 0) return form(b.key); return false; }
    void write(const std::string& k, const std::string& t) { h.editing = false; CHECK_MSG(form(k) && h.editing, k); a.editDone(t, false); }
    void pick(const std::string& label) { const MenuGeom g = menuGeom(a.ui); for (size_t i = 0; i < a.ui.menu.items.size(); ++i) if (a.ui.menu.items[i].label.rfind(label, 0) == 0) { click((g.rows[i].x0 + g.rows[i].x1) / 2, (g.rows[i].y0 + g.rows[i].y1) / 2); return; } CHECK_MSG(false, "not in the list: " + label); }
    void menuOn(double x, double y) { const float px = a.ui.sx(x), py = a.ui.sy(y); a.mouseMove(px, py, {}); a.mouseDown(MouseButton::Right, px, py, {}); a.mouseUp(MouseButton::Right, px, py, {}); }
    int fits() { a.waitForJobs(); int n = 0; for (const FormCheck& c : f().checks) n += c.job.ok() && c.job.result().ok; return n; }
    void logic() { a.command(Act::NewComponent); for (const Button& b : componentGeom(a.ui).buttons) if (b.label == "Logic chip") { form(b.key); return; } CHECK(false); }
};
}  // namespace

TEST(ui_drawn_from_a_sheet) {
    Person p; p.a.ed.load(document()); const size_t parts = p.a.ed.doc().parts.size();
    p.a.command(Act::NewComponent); CHECK(p.form("drawing") && p.f().drawing && !p.f().values && p.f().sheets.size() == 3);
    p.form("save"); CHECK(p.f().open && p.a.ui.messageIsError);
    CHECK(p.sheet("Sheet EMPTY")); CHECK(p.f().picked < 0 && p.a.ui.message.find("no ports") != std::string::npos);
    CHECK(p.sheet("Sheet FILTER")); CHECK_MSG(p.f().picked >= 0 && p.f().drawing && p.f().d.ready() && p.f().d.pins.size() == 3 && p.f().d.name == "FILTER", p.f().d.error);
    CHECK(p.f().d.note == "FILTER of Test bench" && p.f().d.drawing.pins[1].side == 'R');
    p.form("spice"); CHECK(!p.f().drawing && p.f().d.text.find(".subckt PART IN OUT GND") != std::string::npos);
    p.form("drawing"); CHECK(p.sheet("Sheet FILTER")); p.write("name", "LOWPASS1"); p.form("save");
    CHECK(!p.f().open && p.h.savedName == "LOWPASS1" && p.h.saved.find(".subckt LOWPASS1 IN OUT GND") != std::string::npos && p.h.saved.find("FILTER of Test bench") != std::string::npos);
    CHECK(p.a.ed.doc().parts.size() == parts && p.a.ui.placeModel == "LOWPASS1");
}
TEST(ui_drawn_from_the_menu) {
    Person p; p.a.ed.load(document()); p.a.ed.selectThese({ 0, 1 }, {});
    p.menuOn(10, 10); p.pick("Make a component of these");
    CHECK_MSG(p.f().open && p.f().picked == 0 && p.f().d.ready() && p.f().d.pins.size() == 2 && p.f().d.name.empty() && p.f().sheets.size() == 4, p.a.ui.message + p.f().d.error);
    CHECK(p.a.ed.doc().parts.size() == 5 && p.a.ed.doc().sheets.size() == 2 && !p.a.ed.dirty());   // the drawing is as it was
    p.form("close"); p.a.ed.selectPart(4); p.menuOn(30, 10); p.pick("Make a component of it"); CHECK(p.f().open && p.f().d.name == "FILTER" && p.f().d.ready());
    p.form("close"); Schematic lone; lone.parts = { part("R", "R1", 10, 10), part("R", "R2", 10, 20) }; p.a.ed.load(lone); p.a.ed.selectThese({ 0, 1 }, {}); p.menuOn(10, 10); p.pick("Make a component of these");
    CHECK_MSG(!p.f().open && p.a.ui.messageIsError && p.a.ui.message.find("connected to nothing") != std::string::npos, p.a.ui.message);
}
TEST(ui_logic_chip) {
    Person p; p.logic(); CHECK(p.f().d.ready() && p.f().checks.size() == 4 && p.fits() == 4 && p.f().d.pins.size() == 5);
    p.form("examples"); p.pick("D flip-flop"); CHECK_MSG(p.f().d.ready() && p.f().d.pins.size() == 7 && p.fits() == 4, p.f().d.error); CHECK(p.f().d.drawing.pins[0].label == "CLK");
    p.form("value:code"); CHECK(p.a.ui.edit.input.h() > 170 && p.a.ui.edit.input.y1 <= componentGeom(p.a.ui).help.y0); CHECK(p.h.many && p.h.text.find("rise(CLK)") != std::string::npos && p.a.ui.editKey == "comp:value:code");
    p.a.editDone("if (rise(CLK)) Q = !D\nif (!CLR) Q = 0\nQN = !Q", false); CHECK(p.f().d.ready() && p.fits() == 3);   // the table says no
    p.write("value:code", "Q = (D"); CHECK(!p.f().d.ready() && p.f().checks.empty() && p.f().d.given["code"].text == "Q = (D");   // kept, and said
    p.write("value:code", "Q = D ; QN = !Q"); CHECK(p.f().d.ready());
    p.write("value:table", "1 1 1 = 1 0\n1 0 1 = zero"); CHECK(!p.f().d.ready() && p.f().d.given["table"].text.find("zero") != std::string::npos);
    p.write("value:table", "1 1 1 = 1 0\n1 0 1 = 0 1"); CHECK(p.f().d.ready() && p.fits() == 4);
    p.write("value:in", "CLK, /D"); CHECK(p.a.ui.messageIsError && p.f().d.given["in"].text == "CLK D CLR"); if (p.h.editing) p.a.editCancelled();
    p.write("value:code", "# both; at once\nQ = D ; QN = !Q // done; ok"); CHECK_MSG(p.f().d.ready() && p.fits() == 4, p.f().d.error);
    p.write("value:tpd", "7"); p.write("page:tpd", "6"); p.write("name", "MY74"); p.form("save"); CHECK(!p.f().open && p.h.savedName == "MY74");
    ComponentForm again; again.values = false; again.d.text = p.h.saved; readComponent(again.d); recognizeValues(again);   // the file shows its values again
    CHECK(again.values && again.d.kind == "Logic chip" && again.d.given["table"].text == "1 1 1 = 1 0\n1 0 1 = 0 1" && again.d.given["tpd"].page == "6"); EQ(savedText(again), p.h.saved);
}
TEST(ui_logic_chip_tab_and_wheel) {
    Person p; p.a.resizeSurface(Surface::Component, 980, 500); p.logic(); const int all = static_cast<int>(findKind("Logic chip")->values.size());
    p.form("value:in"); p.a.editTab("A B", 1); EQ(p.a.ui.editKey, "comp:value:out"); p.a.editTab("Y", 1); EQ(p.a.ui.editKey, "comp:value:code"); CHECK(p.h.many);
    for (int k = 0; k < 8 && p.a.ui.editKey != "comp:value:vs"; ++k) p.a.editTab(p.h.text, 1);
    EQ(p.a.ui.editKey, "comp:value:vs"); ComponentGeom g = componentGeom(p.a.ui); CHECK(g.valueTop + g.valueCapacity == all);
    p.a.editCancelled(); p.a.wheel(g.values[0].first.x0 + 5, g.values[0].first.y0 + 5, 20, {}); CHECK(p.f().valueTop == 0);
    p.a.wheel(g.values[0].first.x0 + 5, g.values[0].first.y0 + 5, -30, {}); g = componentGeom(p.a.ui); CHECK(g.valueTop == g.valueLast && g.valueTop + g.valueCapacity == all);
}
TEST(ui_drawn_layout) {
    Person p;
    for (const int n : { 0, 1, 3, 20 }) {
        Schematic s; for (int k = 0; k < n; ++k) { Sheet f = document().sheets[0]; f.name = "SHEET" + std::to_string(k); s.sheets.push_back(f); }
        p.a.ed.load(s); p.a.command(Act::NewComponent); p.form("drawing"); CHECK(static_cast<int>(p.f().sheets.size()) == n);
        for (const auto& [w, h] : { std::pair{ 1600.0f, 960.0f }, { 980.0f, 590.0f }, { 780.0f, 450.0f } }) {
            p.a.resizeSurface(Surface::Component, w, h); const ComponentGeom g = componentGeom(p.a.ui); CHECK(g.help.y1 > g.help.y0 + 20);
            for (size_t i = 0; i < g.buttons.size(); ++i) {
                const Rc& r = g.buttons[i].r;
                CHECK_MSG(r.w() > 20 && r.h() > 16 && r.x0 >= g.box.x0 && r.x1 <= g.box.x1 && r.y0 >= g.box.y0 && r.y1 <= g.box.y1, g.buttons[i].key + " " + std::to_string(w));
                for (size_t j = i + 1; j < g.buttons.size(); ++j) { const Rc& q = g.buttons[j].r; CHECK_MSG(r.x1 <= q.x0 || q.x1 <= r.x0 || r.y1 <= q.y0 || q.y1 <= r.y0, g.buttons[i].key + " over " + g.buttons[j].key); }
            }
        }
        p.a.resizeSurface(Surface::Component, 1080, 680); p.f() = ComponentForm{};
    }
}
