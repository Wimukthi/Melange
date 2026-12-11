// tests/test_ui_sheets.cpp - sheets and buses in the window: making one, going in and out, editing inside, undo, files.
#include "../src/app/app.h"
#include "../src/core/sch_file.h"
#include "check.h"
#include <cmath>
using namespace ohm;
namespace {
struct Fake : Host {
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc&, const std::string&) override {}
    void hideEdit() override {}
};
struct Person {
    Fake h; App a{h};
    explicit Person(const char* example = "") { a.resize(1600, 1000); if (*example) a.openExample(example); else a.newFile(); }
    void click(float x, float y, Mods m = {}) { a.mouseMove(x, y, m); a.mouseDown(MouseButton::Left, x, y, m); a.mouseUp(MouseButton::Left, x, y, m); }
    void clickGrid(double x, double y, Mods m = {}) { click(a.ui.sx(x), a.ui.sy(y), m); }
    void twice(Pt p) { const float x = a.ui.sx(p.x), y = a.ui.sy(p.y); click(x, y); a.doubleClick(x, y, {}); a.mouseUp(MouseButton::Left, x, y, {}); }
    void key(int k, Mods m = {}) { a.key(k, m, false); }
    int find(const std::string& id) { for (size_t i = 0; i < a.ed.doc().parts.size(); ++i) if (a.ed.doc().parts[i].comp.id == id) return static_cast<int>(i); return -1; }
    const Part& part(const std::string& id) { return a.ed.doc().parts.at(static_cast<size_t>(find(id))); }
    void pick(std::vector<std::string> ids) { a.ed.clearSelection(); for (const auto& id : ids) { const Vec at{ static_cast<double>(part(id).pos.x), static_cast<double>(part(id).pos.y) }; a.ed.selectBox(at, at, true); } }
    double node(const std::string& probe) { a.eng.simulate(2e-3); return a.eng.nodeVoltage(a.eng.netlist().probes.at(probe)); }
    bool press(Act act, const std::string& k = "") { for (const Button& b : a.layout().buttons) if (b.act == act && (k.empty() || b.key == k)) { click((b.r.x0 + b.r.x1) / 2, (b.r.y0 + b.r.y1) / 2); return true; } return false; }
};
const Mods ctrl{ true, false, false };
double probeAt(const Schematic& s, const std::string& p) { const Netlist n = buildNetlist(s); Analysis a; a.type = Analysis::Type::Tran; a.tstop = 1e-3; a.tstep = 1e-6; const Dataset d = run(n.circuit, a); const Signal* g = d.find("V(" + n.probes.at(p) + ")"); return g ? g->re.back() : 1e9; }
}  // namespace

TEST(ui_make_sheet_keeps_the_circuit) {   // every choice of parts of every example gives the same voltages
    for (const char* key : { "ce-amp", "bridge", "sallen-key", "inverting-amp", "buck" }) {
        Schematic s;
        for (const Example& e : examples()) if (e.key == key) s = e.schematic;
        std::string probe;
        for (const Part& q : s.parts) if (q.type == Part::Type::Probe && probe.empty()) probe = q.comp.id;
        const double want = probeAt(s, probe);
        for (size_t seed = 1; seed < 12; ++seed) {
            Editor e;
            e.load(s);
            for (size_t i = 0; i < s.parts.size(); ++i)
                if (s.parts[i].comp.id != probe && (i * 7 + seed * 5) % 11 < 5) e.click({ static_cast<double>(s.parts[i].pos.x), static_cast<double>(s.parts[i].pos.y) }, !e.selectedParts().empty());
            std::string error;
            if (!e.makeSheet(error)) { CHECK(!error.empty()); EQ(saveSchematic(e.whole()), saveSchematic(s)); continue; }
            const Schematic made = e.whole();
            CHECK(made.sheets.size() == 1);
            double got = 1e9;
            try { got = probeAt(made, probe); } catch (const CircuitError& x) { got = 1e9; EQ(std::string(x.what()), ""); }
            NEAR(got, want, 1e-3 * (1 + std::abs(want)));
            EQ(saveSchematic(loadSchematic(saveSchematic(made))), saveSchematic(made));
            e.undo();
            EQ(saveSchematic(e.whole()), saveSchematic(s));
            e.redo();
            EQ(saveSchematic(e.whole()), saveSchematic(made));
        }
    }
}

TEST(ui_sheet_in_and_out) {
    Person p("ce-amp");
    const double before = p.node("P1");
    (void) before;
    p.pick({ "R1", "R2", "Q1" });
    p.a.command(Act::MakeSheet);
    CHECK(p.a.eng.error().empty() && p.find("R1") < 0 && p.find("X1") >= 0);
    CHECK(p.a.ed.fields(p.find("X1")).size() == 2);
    p.pick({ "X1" }); p.key(App::kEnter);   // in
    EQ(p.a.ed.prefix(), "X1.");
    CHECK(p.find("R1") >= 0 && p.find("X1") < 0 && p.a.eng.error().empty());
    CHECK(p.a.eng.netlist().pinNodes.count("R1") == 1 && std::abs(p.a.eng.pinVoltage("R1", 0)) < 13);
    // A value changed inside goes to the running simulator; undo from outside comes back in.
    std::string error;
    const std::string r1 = p.a.ed.doc().parts[static_cast<size_t>(p.find("R1"))].comp.get("value") == 1000 ? "2k" : "1k";
    const double t = (p.a.eng.simulate(1e-3), p.a.eng.time());
    CHECK(p.a.ed.setField(p.find("R1"), "value", r1, error));
    p.a.command(Act::Select); p.a.ed.clearSelection();
    p.key(App::kBackspace);      // out
    CHECK(p.a.ed.prefix().empty() && p.find("X1") >= 0 && p.a.eng.time() >= t);
    p.key('Z', ctrl);
    EQ(p.a.ed.prefix(), "X1.");
    p.key('Y', ctrl);
    EQ(p.a.ed.prefix(), "X1.");
    CHECK(p.press(Act::GoSheet, "0") && p.a.ed.prefix().empty());
    // Enter and the menu's Open go in as well; a new document starts outside.
    p.pick({ "X1" }); p.key(App::kEnter); EQ(p.a.ed.prefix(), "X1.");
    CHECK(p.a.ed.dirty());
    p.a.newFile(); CHECK(p.a.ed.prefix().empty() && !p.a.ed.dirty() && p.a.ed.sheetNames().empty());
}

TEST(ui_sheet_from_nothing) {   // a new sheet, a port and a resistor to ground in it; placed twice
    Person p;
    p.key('V'); p.clickGrid(0, 0); p.key('G'); p.clickGrid(2, 0);
    p.a.command(Act::PlaceSheet); p.clickGrid(10, 10);
    CHECK(p.a.ui.mode == Mode::Select && p.find("X1") >= 0 && p.a.ed.sheetNames() == std::vector<std::string>{ "Sheet1" });
    p.twice({ 10, 10 });
    EQ(p.a.ed.prefix(), "X1.");
    p.key('Z'); p.clickGrid(0, 0); p.key('R'); p.clickGrid(2, 0); p.key('G'); p.clickGrid(4, 0); p.key(App::kEscape);
    CHECK(isPort(p.part("LBL1")) && p.part("LBL1").comp.expr == "IO1");
    std::string error;
    CHECK(p.a.ed.setField(p.find("LBL1"), "net", "in", error));
    p.key(App::kBackspace);
    CHECK(p.part("X1").comp.nodes == std::vector<std::string>{ "in" });
    CHECK(p.a.ed.setField(p.find("X1"), "sheet", "load", error) && p.part("X1").comp.subckt == "load");
    CHECK(!p.a.ed.setField(p.find("X1"), "sheet", "a b", error) && !p.a.ed.setField(p.find("X1"), "sheet", "", error));
    CHECK(p.a.ed.place(Part::Type::Component, "X", { -10, 10 }, 0, "sheet:load") >= 0);
    CHECK(buildNetlist(p.a.ed.whole()).circuit.components.size() == 3);
    p.pick({ "X2" }); p.key(App::kEnter); EQ(p.a.ed.prefix(), "X2.");
    CHECK(p.a.ed.instances() == std::vector<std::string>({ "X1.", "X2." }));
    CHECK(p.a.ed.place(Part::Type::Component, "X", { 30, 20 }, 0, "sheet:load") < 0);   // it would hold itself
    // Copied out of this document, a block brings its sheet along.
    p.key(App::kBackspace); p.pick({ "X2" }); p.key('C', ctrl); p.a.newFile(); p.key('V', ctrl);
    CHECK(p.a.ed.sheetNames() == std::vector<std::string>{ "load" } && p.find("X1") >= 0);
}

TEST(ui_bus) {
    Person p;
    p.key('Y'); CHECK(p.a.ui.mode == Mode::Wire && p.a.ui.wireBus);
    p.clickGrid(0, 0); p.clickGrid(10, 6); p.key(App::kEscape); p.key(App::kEscape);
    CHECK(p.a.ed.doc().wires.size() == 2 && p.a.ed.doc().wires[0].bus && p.a.ed.doc().wires[1].bus);
    p.key('W'); CHECK(!p.a.ui.wireBus); p.key(App::kEscape);
    p.a.ed.selectAll(); p.key('D', ctrl); p.key('R', ctrl);
    p.a.ed.beginMove(); p.a.ed.moveBy(3, 1); p.a.ed.endMove();
    for (const Wire& w : p.a.ed.doc().wires) CHECK(w.bus);
    CHECK(loadSchematic(saveSchematic(p.a.ed.whole())).wires[0].bus);
}
