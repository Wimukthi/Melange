// tests/test_app_library.cpp - the editor and the part library: the Model field of diodes, transistors and subcircuit
// parts, and placing a subcircuit.
#include "check.h"
#include "../src/app/editor.h"
#include "../src/app/engine.h"
#include "../src/core/library.h"

using namespace ohm;

namespace {

std::string fieldText(const Editor& ed, int part, const std::string& key) {
    for (const Field& f : ed.fields(part))
        if (f.key == key) return f.text;
    return "<none>";
}

}  // namespace

TEST(ed_model_field) {   // a library model sets the part's parameters; its own value afterwards drops the name
    Editor ed;
    const int d = ed.place(Part::Type::Component, "D", {0, 0}, 0);
    EQ(fieldText(ed, d, "model"), "none");
    std::string err;
    CHECK(ed.setField(d, "model", "1n4148", err));
    const Component& c = ed.doc().parts[static_cast<size_t>(d)].comp;
    EQ(c.model, "1N4148");
    NEAR(c.get("bv"), 100, 0);
    EQ(fieldText(ed, d, "model"), "1N4148");
    CHECK(!ed.setField(d, "model", "2N3904", err) && err.find("1N4148") != std::string::npos);   // a transistor model, not a diode's
    CHECK(!ed.setField(d, "model", "nosuch", err));
    ed.stepField(d, "model", 1);
    EQ(ed.doc().parts[static_cast<size_t>(d)].comp.model, "1N914");
    CHECK(ed.setField(d, "is", "1n", err));
    EQ(ed.doc().parts[static_cast<size_t>(d)].comp.model, "");
    NEAR(ed.doc().parts[static_cast<size_t>(d)].comp.get("bv"), 100, 0);   // the other values stay
    const int q = ed.place(Part::Type::Component, "PNP", {10, 0}, 0);
    ed.stepField(q, "model", 1);
    EQ(ed.doc().parts[static_cast<size_t>(q)].comp.model, "2N3906");
    const Schematic back = loadSchematic(saveSchematic(ed.doc()));
    EQ(back.parts[static_cast<size_t>(q)].comp.model, "2N3906");
    const int r = ed.place(Part::Type::Component, "R", {20, 0}, 0);
    EQ(fieldText(ed, r, "model"), "<none>");
}

TEST(ed_place_subcircuit) {   // the library's first definition comes into the document with the part
    Editor ed;
    const int x = ed.place(Part::Type::Component, "X", {0, 0}, 0);
    const Component& c = ed.doc().parts[static_cast<size_t>(x)].comp;
    EQ(c.subckt, "TL072");
    CHECK(c.nodes.size() == 5 && ed.doc().subckts.size() == 1);
    EQ(fieldText(ed, x, "model"), "TL072");
    EQ(fieldText(ed, x, "gbw"), "3M");
    const Schematic back = loadSchematic(saveSchematic(ed.doc()));   // the definition's own name, in any case, loads back
    CHECK(back.parts[static_cast<size_t>(x)].comp.nodes.size() == 5);
    std::string err;
    const int sr = ed.structureRevision();
    CHECK(ed.setField(x, "model", "lm358", err) && ed.structureRevision() > sr);
    EQ(ed.doc().parts[static_cast<size_t>(x)].comp.subckt, "LM358");
    CHECK(ed.doc().subckts.size() == 2);
    CHECK(!ed.setField(x, "model", "1N4148", err));
    ed.undo();
    EQ(ed.doc().parts[static_cast<size_t>(x)].comp.subckt, "TL072");
    Library none;
    ed.setLibrary(none);
    CHECK(ed.place(Part::Type::Component, "X", {10, 0}, 0) < 0);   // nothing to place
}

TEST(ed_parts_live) {   // parts of the library in the live simulation: a 555 at 480 Hz, a flip-flop that halves it, a 7805
    Editor ed;
    std::string err;
    int x = 0;
    const auto put = [&](const char* type, const std::string& model, const std::vector<std::string>& nets) {
        const int k = ed.place(Part::Type::Component, type, {40 * x++, 0}, 0, model);
        CHECK_MSG(k >= 0, model);
        const std::vector<Pt> at = pinPositions(ed.doc().parts[static_cast<size_t>(k)]);
        CHECK_MSG(at.size() == nets.size(), model);
        for (size_t i = 0; i < at.size(); ++i) {
            const int l = ed.place(nets[i] == "0" ? Part::Type::Ground : Part::Type::Label, "", at[i], 0);
            if (nets[i] != "0") CHECK_MSG(ed.setField(l, "net", nets[i], err), err);
        }
        return ed.doc().parts[static_cast<size_t>(k)].comp.id;
    };
    const auto value = [&](const std::string& id, const char* key, const char* v) { for (size_t k = 0; k < ed.doc().parts.size(); ++k) if (ed.doc().parts[k].comp.id == id) CHECK_MSG(ed.setField(static_cast<int>(k), key, v, err), err); };
    const std::string v = put("V", "", {"in", "0"});
    value(v, "wave", "DC");
    value(v, "offset", "9");
    put("X", "LM7805", {"in", "0", "vcc"});
    value(put("R", "", {"vcc", "dis"}), "value", "10k");
    value(put("R", "", {"dis", "t"}), "value", "10k");
    value(put("C", "", {"t", "0"}), "value", "100n");
    const std::string timer = put("X", "NE555", {"0", "t", "q", "vcc", "c", "t", "dis", "vcc"});
    const std::string ff = put("X", "74HC74", {"dn", "q", "vcc", "vcc", "d", "dn", "vcc", "0"});
    put("R", "", {"d", "0"});
    Engine g;
    g.restart(ed.doc());
    EQ(g.error(), "");
    int rises = 0, halves = 0;
    double q = 0, d = 0;
    for (int k = 0; k < 5000; ++k) {   // 50 ms
        g.simulate(10e-6);
        const double q1 = g.pinVoltage(timer, 2), d1 = g.pinVoltage(ff, 4);
        rises += q < 2 && q1 >= 2;
        halves += d < 2 && d1 >= 2;
        q = q1;
        d = d1;
    }
    EQ(g.error(), "");
    NEAR(g.pinVoltage(timer, 7), 5, 0.1);
    CHECK_MSG(rises >= 22 && rises <= 26, std::to_string(rises));
    CHECK_MSG(std::abs(halves * 2 - rises) <= 2, std::to_string(halves));
}

TEST(ed_real_mode) {   // Real mode copies the kinds the parts take into the document; a part's kind is a field
    Editor ed;
    const int c = ed.place(Part::Type::Component, "C", {0, 0}, 0);    // 1 uF: a ceramic
    const int v = ed.place(Part::Type::Component, "V", {10, 0}, 0);   // a new source is a sine: a function generator
    CHECK(!ed.real() && ed.doc().realKinds.empty());
    EQ(fieldText(ed, c, "kind"), "<none>");   // only in Real mode
    const int sr = ed.structureRevision();
    ed.setReal(true);
    CHECK(ed.real() && ed.structureRevision() > sr);
    CHECK(ed.doc().realKinds.size() == 2);
    EQ(fieldText(ed, c, "kind"), "Auto: Ceramic X7R");
    EQ(fieldText(ed, v, "kind"), "Auto: Function generator");
    std::string err;
    CHECK(ed.setField(c, "kind", "Tantalum", err));
    EQ(fieldText(ed, c, "kind"), "Tantalum");
    EQ(ed.doc().parts[static_cast<size_t>(c)].comp.model, "Tantalum");
    CHECK(ed.doc().realKinds.size() == 2 && ed.doc().realKinds[0].name == "Tantalum");
    CHECK(!ed.setField(c, "kind", "Unobtainium", err) && err.find("Unobtainium") != std::string::npos);
    ed.stepField(c, "kind", 1);   // the kind after Tantalum: Ideal
    EQ(fieldText(ed, c, "kind"), "Ideal");
    CHECK(ed.setField(c, "kind", "auto", err));
    EQ(fieldText(ed, c, "kind"), "Auto: Ceramic X7R");
    // The file carries them; undo goes back to ideal parts and no kinds.
    const Schematic back = loadSchematic(saveSchematic(ed.doc()));
    CHECK(back.real && back.realKinds == ed.doc().realKinds);
    for (int i = 0; i < 4; ++i) ed.undo();
    CHECK(!ed.real() && ed.doc().realKinds.empty());
}
