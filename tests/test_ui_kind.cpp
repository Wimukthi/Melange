// tests/test_ui_kind.cpp - the component editor filled in from a datasheet: kind, values, pages, choices; the model made
// and measured; saved, opened again, changed by hand; what cannot be is said and nothing typed is lost.
#include "../src/app/app.h"
#include "../src/app/component_geom.h"
#include "check.h"
#include <cctype>
using namespace ohm;
namespace {
struct Fake : Host {
    std::string clip, saved, savedName, text; bool editing = false;
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc&, const std::string& t) override { text = t; editing = true; }
    void showText(const Rc&, const std::string& t) override { text = t; editing = true; }
    void hideEdit() override { editing = false; }
    std::string modelText(ModelFrom from, const std::string& name) override { return from == ModelFrom::Own ? (name == savedName ? saved : "") : from == ModelFrom::Clipboard ? clip : ""; }
    std::string saveComponent(const std::string& name, const std::string& t) override { savedName = name; saved = t; return {}; }
};
struct Person {
    Fake h; App a{h};
    Person() { a.resize(1600, 1000); a.newFile(); a.command(Act::NewComponent); }
    ComponentForm& f() { return a.ui.component; }
    void click(float x, float y) { a.mouseMove(x, y, {}); a.mouseDown(MouseButton::Left, x, y, {}); a.mouseUp(MouseButton::Left, x, y, {}); }
    bool form(const std::string& k) { for (const Button& b : componentGeom(a.ui).buttons) if (b.key == k) { click((b.r.x0 + b.r.x1) / 2, (b.r.y0 + b.r.y1) / 2); return true; } return false; }
    void write(const std::string& k, const std::string& t) { h.editing = false; CHECK_MSG(form(k) && h.editing, k); a.editDone(t, false); }
    void pick(const std::string& label) { const MenuGeom g = menuGeom(a.ui); for (size_t i = 0; i < a.ui.menu.items.size(); ++i) if (a.ui.menu.items[i].label == label) { click((g.rows[i].x0 + g.rows[i].x1) / 2, (g.rows[i].y0 + g.rows[i].y1) / 2); return; } CHECK_MSG(false, "not in the list: " + label); }
    void kind(const std::string& name) { for (const Button& b : componentGeom(a.ui).buttons) if (b.key.rfind("kind:", 0) == 0 && b.label == name) { form(b.key); return; } CHECK_MSG(false, "no button " + name); }
    int fits() { a.waitForJobs(); int n = 0; for (const FormCheck& c : f().checks) n += c.job.ok() && c.job.result().ok; return n; }
};
}  // namespace

TEST(ui_kind_opamp_from_its_datasheet) {
    Person p;
    CHECK(p.f().open && p.f().values && p.f().d.kind.empty());
    p.form("save"); CHECK(p.f().open && p.a.ui.messageIsError);
    p.kind("Op-amp");
    EQ(p.f().d.kind, "Op-amp"); CHECK_MSG(p.f().d.ready() && p.f().d.drawing.shape == ChipDrawing::Shape::Amp && p.f().d.name.empty(), p.f().d.error);
    CHECK(p.fits() == 10 && p.f().checks.size() == 10);
    p.write("value:gbw", "53 MHz"); p.write("page:gbw", "5"); p.write("value:sr", "24"); p.write("value:vs", "36");
    CHECK(p.f().d.given["gbw"].text == "53" && p.f().d.given["gbw"].page == "5" && p.fits() == 10);
    p.write("value:gbw", "fast"); CHECK(p.a.ui.messageIsError && p.f().d.given["gbw"].text == "53");
    if (p.h.editing) p.a.editCancelled();
    p.form("save"); CHECK(p.f().open && p.a.ui.messageIsError);   // it needs a name
    p.write("name", "OPA1656"); p.form("save");
    CHECK(!p.f().open && p.h.savedName == "OPA1656" && p.h.saved.find("page 5") != std::string::npos && p.h.saved.find("* Op-amp, 53 MHz, 24 V") != std::string::npos);
    // The file shows its values again; changed by hand it shows its text, and the values are a click away.
    ComponentForm again; again.values = false; again.d.text = p.h.saved; readComponent(again.d); recognizeValues(again);
    CHECK(again.values && again.d.given.size() == 3 && again.d.name == "OPA1656" && again.d.note.empty()); EQ(savedText(again), p.h.saved);
    p.h.clip = p.h.saved; p.a.command(Act::NewComponent); p.a.key('V', { true, false, false }, false);
    CHECK(p.f().values && p.f().d.kind == "Op-amp" && p.fits() == 10);
    p.form("clear"); std::string t = p.h.saved; t.replace(t.find("Cip inp 0 2p"), 12, "Cip inp 0 9p"); p.h.clip = t; p.a.key('V', { true, false, false }, false);
    CHECK(!p.f().values && p.f().d.ready() && p.f().d.text.find("0 9p") != std::string::npos);
    p.form("values"); CHECK(p.f().values && p.f().d.given["gbw"].text == "53" && p.f().d.text.find("0 9p") == std::string::npos);
    p.form("spice"); CHECK(!p.f().values && p.f().d.text.find("0 9p") != std::string::npos);   // looked only: the text is back
}
TEST(ui_kind_choices_and_changes) {
    Person p;
    p.kind("Transistor"); EQ(p.f().d.type, "NPN");
    p.form("choice:type"); p.pick("PNP"); EQ(p.f().d.type, "PNP"); CHECK(savedText(p.f()).find("* PNP transistor, hFE 200") != std::string::npos); CHECK(p.fits() == static_cast<int>(p.f().checks.size()));
    p.form("kinds"); p.pick("Diode"); EQ(p.f().d.type, "D"); CHECK(p.f().d.given.empty());
    p.write("value:vfb", "0.3"); CHECK_MSG(!p.f().d.ready() && p.f().d.error.find("smaller current") != std::string::npos && p.f().checks.empty(), p.f().d.error);
    p.write("value:vfa", "0.22"); CHECK(p.f().d.ready() && p.fits() == static_cast<int>(p.f().checks.size()));
    p.write("value:vfa", ""); p.write("value:vfb", ""); CHECK(p.f().d.given.empty() && p.f().d.ready());
    p.write("page:vfb", "3"); CHECK(p.a.ui.messageIsError && p.f().d.given.empty());
    p.form("spice"); CHECK(!p.f().values && p.f().d.text.find(".model PART D(") != std::string::npos);
    p.form("clear"); CHECK(!p.f().values && p.f().d.text.empty()); p.form("values"); CHECK(p.f().values && p.f().d.kind.empty());
}
TEST(ui_kind_keeps_a_pasted_text) {
    Person p; p.h.clip = ".SUBCKT FOLLOW IN OUT\nR1 IN OUT 10\n.ENDS\n"; p.form("spice"); p.form("paste"); CHECK(p.f().d.ready());
    p.form("values"); p.kind("LED"); p.form("spice"); CHECK(p.f().d.type == "X" && p.f().d.text == p.h.clip);
}
TEST(ui_kind_tab_and_wheel) {
    Person p; p.a.resizeSurface(Surface::Component, 980, 460); p.kind("Op-amp");
    const int all = static_cast<int>(findKind("Op-amp")->values.size()); ComponentGeom g = componentGeom(p.a.ui); CHECK(g.valueCapacity < all);
    p.form("value:gbw"); for (int k = 1; k < all; ++k) p.a.editTab("", 1);
    EQ(p.a.ui.editKey, "comp:value:vs"); g = componentGeom(p.a.ui); CHECK(g.valueTop + g.valueCapacity == all);
    p.a.editCancelled(); p.a.wheel(g.values[0].first.x0 + 5, g.values[0].first.y0 + 5, 20, {}); CHECK(p.f().valueTop == 0);
}
TEST(ui_kind_layout) {
    Person p;
    for (int kind = -1; kind < static_cast<int>(componentKinds().size()); ++kind) {
        p.f() = ComponentForm{}; p.f().open = true;
        if (kind >= 0) { p.f().d.kind = componentKinds()[static_cast<size_t>(kind)].name; makeFromValues(p.f()); }
        for (const auto& [w, h] : { std::pair{ 1600.0f, 960.0f }, { 980.0f, 590.0f }, { 780.0f, 450.0f } }) {
            p.a.resizeSurface(Surface::Component, w, h); const ComponentGeom g = componentGeom(p.a.ui);
            CHECK(kind < 0 || (g.values.size() >= 3 && g.values.back().first.y1 <= g.help.y0));
            for (size_t i = 0; i < g.buttons.size(); ++i) {
                const Rc& r = g.buttons[i].r;
                CHECK_MSG(r.w() > 20 && r.h() > 16 && r.x0 >= g.box.x0 && r.x1 <= g.box.x1 && r.y0 >= g.box.y0 && r.y1 <= g.box.y1, g.buttons[i].key + " " + std::to_string(w));
                for (size_t j = i + 1; j < g.buttons.size(); ++j) { const Rc& q = g.buttons[j].r; CHECK_MSG(r.x1 <= q.x0 || q.x1 <= r.x0 || r.y1 <= q.y0 || q.y1 <= r.y0, g.buttons[i].key + " over " + g.buttons[j].key); }
            }
        }
    }
}
