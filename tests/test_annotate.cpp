// tests/test_annotate.cpp - net labels join nets by name and name them, notes take no part in the circuit, both
// survive the file, the editor's fields for them, and renumbering of part ids with everything that names them.
#include <cmath>
#include "../src/app/editor.h"
#include "../src/core/sch_analysis.h"
#include "check.h"
using namespace ohm;
namespace {
Part comp(const std::string& id, const std::string& type, Pt at, int rot = 0) {
    Part p; p.comp.id = id; p.comp.type = type; p.pos = at; p.rot = rot; return p;
}
Part mark(Part::Type t, const std::string& id, Pt at, const std::string& text = "") {
    Part p; p.type = t; p.comp.id = id; p.pos = at; p.comp.expr = text; return p;
}
/// V1 (2 V, vertical at 0,0) labelled IN; R1 from IN to OUT, R2 from OUT to ground, joined by labels only.
Schematic divider(bool groundLabel) {
    Schematic s;
    Part v = comp("V1", "V", { 0, 0 }, 1); v.comp.set("offset", 2); s.parts.push_back(v);   // pins (0,-2) (0,2)
    s.parts.push_back(mark(Part::Type::Ground, "GND1", { 0, 2 }));
    s.parts.push_back(mark(Part::Type::Label, "LBL1", { 0, -2 }, "IN"));
    Part r1 = comp("R1", "R", { 10, 0 }); r1.comp.set("value", 1000); s.parts.push_back(r1);   // pins (8,0) (12,0)
    s.parts.push_back(mark(Part::Type::Label, "LBL2", { 8, 0 }, "IN"));
    s.parts.push_back(mark(Part::Type::Label, "LBL3", { 12, 0 }, "OUT"));
    Part r2 = comp("R2", "R", { 20, 0 }); r2.comp.set("value", 3000); s.parts.push_back(r2);   // pins (18,0) (22,0)
    s.parts.push_back(mark(Part::Type::Label, "LBL4", { 18, 0 }, "OUT"));
    if (groundLabel) s.parts.push_back(mark(Part::Type::Label, "LBL5", { 22, 0 }, "0"));
    else s.parts.push_back(mark(Part::Type::Ground, "GND2", { 22, 0 }));
    s.parts.push_back(mark(Part::Type::Note, "NOTE1", { 5, 6 }, "a divider, 3/4 of the input"));
    return s;
}
std::vector<std::string> nodesOf(const Netlist& n, const std::string& id) { for (const Component& c : n.circuit.components) if (c.id == id) return c.nodes; return {}; }
}  // namespace

TEST(labels_join_and_name_nets) {
    for (bool groundLabel : { false, true }) {
        const Schematic s = divider(groundLabel);
        const Netlist n = buildNetlist(s);
        CHECK(n.circuit.components.size() == 3);   // the labels and the note are not components
        CHECK(nodesOf(n, "V1") == std::vector<std::string>({ "IN", "0" }));
        CHECK(nodesOf(n, "R1") == std::vector<std::string>({ "IN", "OUT" }));
        CHECK(nodesOf(n, "R2") == std::vector<std::string>({ "OUT", "0" }));
        CHECK(n.pinNodes.count("NOTE1") == 0 && n.pinNodes.at("LBL3") == std::vector<std::string>({ "OUT" }));
        Analysis op; op.type = Analysis::Type::OP;
        const Dataset d = runSchematic(s, op);
        CHECK(d.find("V(OUT)") != nullptr); if (const Signal* v = d.find("V(OUT)")) NEAR(v->re[0], 1.5, 1e-6);
    }
    CHECK(checkLabelName("OUT_1+").empty() && !checkLabelName("").empty() && !checkLabelName("R1.1").empty() && !checkLabelName("a b").empty());
}

TEST(labels_and_notes_in_the_file) {
    const Schematic s = divider(false);
    const std::string text = saveSchematic(s);
    CHECK(text.find("label LBL2 8 0 0 IN\n") != std::string::npos && text.find("note NOTE1 5 6 a\\sdivider,\\s3/4\\sof\\sthe\\sinput\n") != std::string::npos);
    EQ(saveSchematic(loadSchematic(text)), text);
    std::string bad = text; bad.replace(bad.find("label LBL2 8 0 0 IN"), 19, "label LBL2 8 0 0 I.N");
    THROWS(loadSchematic(bad));
}

TEST(ed_labels_notes_fields) {
    Editor e;
    const int a = e.place(Part::Type::Label, "", { 0, 0 }, 2), b = e.place(Part::Type::Label, "", { 4, 0 }, 0), n = e.place(Part::Type::Note, "", { 0, 5 }, 1);
    CHECK(e.doc().parts[a].comp.expr == "NET1" && e.doc().parts[b].comp.expr == "NET2" && e.doc().parts[a].rot == 2 && e.doc().parts[n].rot == 0);
    CHECK(e.doc().parts[a].comp.id == "LBL1" && e.doc().parts[n].comp.id == "NOTE1");
    const std::vector<Field> lf = e.fields(a), nf = e.fields(n);
    CHECK(lf.size() == 2 && lf[1].key == "net" && lf[1].text == "NET1" && nf.size() == 1 && nf[0].key == "text" && nf[0].text == "Text");
    std::string err;
    CHECK(!e.setField(a, "net", "two words", err) && !err.empty());
    CHECK(e.setField(a, "net", "VCC", err) && e.doc().parts[a].comp.expr == "VCC");
    CHECK(e.setField(n, "text", "Gain 10, \xC2\xB1" "5 V", err) && e.doc().parts[n].comp.expr == "Gain 10, \xC2\xB1" "5 V");
    CHECK(!e.setField(n, "text", "", err));
    e.undo(); CHECK(e.doc().parts[n].comp.expr == "Text");
    e.click({ -0.5, 0 }, false); e.rotateSelection();   // a label turns its tag (2: left, 3: up); a note never turns
    CHECK(e.doc().parts[a].rot == 3);
    const Box box = partBox(e.doc().parts[a]); CHECK(box.y1 == 0 && box.y0 < -1 && box.x0 < 0 && box.x1 > 0);
    e.clearSelection(); e.click({ 0.5, 4.8 }, false); e.rotateSelection(); CHECK(e.doc().parts[n].rot == 0);
    // on a pin a new label points away from the part: a resistor's left pin, to the left
    const int r = e.place(Part::Type::Component, "R", { 10, 10 }, 0);
    const int l = e.place(Part::Type::Label, "", pinPositions(e.doc().parts[r])[0], 0);
    CHECK(e.doc().parts[l].rot == 2 && partBox(e.doc().parts[l]).x1 == 8);
}

TEST(ed_renumber) {
    Schematic s;
    s.parts = { comp("R2", "R", { 0, 0 }), comp("Rload", "R", { 5, 0 }), comp("R5", "R", { 10, 0 }), comp("R3", "R", { 0, 5 }), comp("V3", "V", { 20, 5 }),
                comp("R1", "R", { 30, 9 }), mark(Part::Type::Ground, "GND7", { 0, 9 }) };
    Part f = comp("F1", "F", { 40, 9 }); f.comp.refs = { "V3" }; s.parts.push_back(f);
    Analysis a; a.type = Analysis::Type::Noise; a.source = "V3"; a.output = "R5.1"; a.outputRef = "Rload.0"; s.analyses.push_back(a);
    Editor e; e.load(s);
    const int n = e.renumber();
    auto id = [&](size_t k) { return e.doc().parts[k].comp.id; };
    // reading order of the R parts: R2 (0,0), Rload kept, R5 (10,0), R3 (0,5), R1 (30,9)
    CHECK(id(0) == "R1" && id(1) == "Rload" && id(2) == "R2" && id(3) == "R3" && id(5) == "R4" && id(4) == "V1" && id(6) == "GND1");
    CHECK(n == 5 && e.doc().parts[7].comp.refs == std::vector<std::string>({ "V1" }));
    CHECK(e.doc().analyses[0].source == "V1" && e.doc().analyses[0].output == "R2.1" && e.doc().analyses[0].outputRef == "Rload.0");
    CHECK(e.renumber() == 0);   // in order now: nothing to do, no undo step
    e.undo(); CHECK(id(0) == "R2" && id(2) == "R5" && e.doc().analyses[0].source == "V3");
}
