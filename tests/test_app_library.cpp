// tests/test_app_library.cpp - the editor and the part library: the Model field of diodes, transistors and subcircuit
// parts, and placing a subcircuit.
#include "check.h"
#include "../src/app/editor.h"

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
    EQ(ed.doc().parts[static_cast<size_t>(d)].comp.model, "1N4007");
    CHECK(ed.setField(d, "is", "1n", err));
    EQ(ed.doc().parts[static_cast<size_t>(d)].comp.model, "");
    NEAR(ed.doc().parts[static_cast<size_t>(d)].comp.get("bv"), 1000, 0);   // the other values stay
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
