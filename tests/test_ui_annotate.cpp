// tests/test_ui_annotate.cpp - net labels and notes placed with the keys and the palette, their properties, and the
// Edit menu's renumbering, used the way a person does.
#include "../src/app/app.h"
#include "check.h"
using namespace ohm;
namespace {
struct Fake : Host {
    std::string text; bool editing = false;
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc&, const std::string& t) override { editing = true; text = t; }
    void hideEdit() override { editing = false; }
};
struct Person {
    Fake h; App a{h};
    Person() { a.resize(1600, 1000); }
    void click(float x, float y) { a.mouseMove(x, y, {}); a.mouseDown(MouseButton::Left, x, y, {}); a.mouseUp(MouseButton::Left, x, y, {}); }
    void clickGrid(int x, int y) { click(a.ui.sx(x), a.ui.sy(y)); }
    bool press(Act act, const std::string& key = "") {
        const UiLayout l = a.layout();
        for (const Button& b : l.buttons) if (b.act == act && (key.empty() || b.key == key)) { click((b.r.x0 + b.r.x1) / 2, (b.r.y0 + b.r.y1) / 2); return true; }
        return false;
    }
    const Part* part(const std::string& id) { for (const Part& p : a.ed.doc().parts) if (p.comp.id == id) return &p; return nullptr; }
};
}  // namespace

TEST(ui_labels_and_notes) {
    Person p; p.a.openExample("rc-charge");
    const Part* r1 = p.part("R1");
    const Pt pin = pinPositions(*r1)[1];
    p.a.key('A', {}, false);
    CHECK(p.a.ui.mode == Mode::Place && p.a.ui.placeType == Part::Type::Label);
    p.clickGrid(pin.x, pin.y);   // a label on R1's pin
    const Part* lbl = p.part("LBL1");
    CHECK(lbl != nullptr && lbl->comp.expr == "NET1");
    p.a.key(App::kEscape, {}, false);
    p.clickGrid(pin.x + 1, pin.y);   // select it: its properties
    CHECK(p.press(Act::Field, "net") && p.h.editing && p.h.text == "NET1");
    p.a.editDone("OUT");
    CHECK(p.part("LBL1")->comp.expr == "OUT" && p.a.eng.error().empty());
    CHECK(p.a.eng.netlist().pinNodes.at("R1")[1] == "OUT");   // the net is called by its label
    CHECK(p.press(Act::PlaceNote) && p.a.ui.placeType == Part::Type::Note);
    p.clickGrid(-10, -10);
    CHECK(p.part("NOTE1") != nullptr && p.part("NOTE1")->comp.expr == "Text");
    p.a.key(App::kEscape, {}, false);
    CHECK(p.a.ed.dirty());
    // renumber: the probe P1 and its analysis follow
    p.a.simulate(Analysis::Type::Noise); p.a.waitForJobs();
    p.a.command(Act::Renumber);
    CHECK(p.a.ui.message.find("Every part") == 0 || p.a.ui.message.find("Renumbered") == 0);
    CHECK(p.a.ed.doc().analyses[0].output.empty() || p.part(p.a.ed.doc().analyses[0].output) != nullptr || p.a.ed.doc().analyses[0].output.find('.') != std::string::npos);
}
