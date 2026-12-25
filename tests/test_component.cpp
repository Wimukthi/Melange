// tests/test_component.cpp - a component of one's own: a model's text read, named, drawn, written as a library file and
// read back; and everything that can be wrong with a pasted text said in words.
#include <cmath>
#include <fstream>
#include <sstream>
#include "../src/core/component.h"
#include "../src/core/analysis.h"
#include "../src/core/sch_file.h"
#include "../src/core/spice.h"
#include "check.h"
using namespace ohm;
namespace {
ComponentDraft read(const std::string& text) { ComponentDraft d; d.text = tidySpiceText(text); readComponent(d); return d; }
const char kReg[] = "* A maker's file\n.param rs=0.1\n.func lim(a,b) {min(a,b)}\n* 5 V regulator, 1 A\n.SUBCKT XREG VIN EN GND VOUT\nB1 x GND V={lim(V(VIN,GND),5)}\nR1 x VOUT {rs}\nR2 EN GND 1Meg\nX1 VOUT GND LOAD1\n.ENDS XREG\n"
                    ".SUBCKT LOAD1 A B\nR1 A B 1Meg\n.ENDS\n";
std::string sides(const ChipDrawing& d) { std::string s; for (const PinSpot& p : d.pins) s += p.side + std::to_string(p.slot) + " "; return s; }
}  // namespace

TEST(component_reads) {
    const ComponentDraft d = read(kReg);
    EQ(d.error, ""); EQ(d.type, "X"); EQ(d.name, "XREG"); EQ(d.note, "5 V regulator, 1 A");
    CHECK(d.choices.size() == 1 && d.pins.size() == 4);   // LOAD1 is only a part of it
    EQ(d.drawing.pins.at(0).label, "VIN");   // as written, capitals and all
    CHECK(d.drawing.pins.at(3).side == 'R' && d.drawing.pins.at(2).side == 'B');
    // one definition that needs nothing else, and does the same
    ComponentDraft n = d;
    n.name = "MY5V"; n.drawing.pins[0].number = "1"; n.drawing.pins[0].label = "IN";
    const std::string text = writeComponent(n);
    CHECK_MSG(text.rfind("* Made with Melange's component editor", 0) == 0, text);
    CHECK(text.find("A maker's file") != std::string::npos);
    const Library lib = readLibrary(text);
    CHECK_MSG(lib.warnings.empty() && lib.subckts.size() == 1 && lib.subckt("MY5V") != nullptr, text);
    EQ(lib.note("MY5V"), "5 V regulator, 1 A");
    Circuit c;
    c.subckts = lib.subckts;
    Component v; v.id = "V1"; v.type = "V"; v.nodes = { "in", "0" }; v.set("offset", 9);
    Component x; x.id = "X1"; x.type = "X"; x.subckt = lib.subckts[0].name; x.nodes = { "in", "in", "0", "out" };
    c.components = { v, x };
    CHECK(std::fabs(solveDC(c).voltages.at("out") - 5) < 1e-3);
    // read back: everything as it was made
    ComponentDraft again; again.text = text; readComponent(again);
    CHECK(again.ready() && again.name == "MY5V" && again.note == n.note && again.choices.size() == 1);
    EQ(sides(again.drawing), sides(n.drawing));
    CHECK(again.drawing.pins[0].label == "IN" && again.drawing.pins[0].number == "1");
    EQ(writeComponent(again), text);   // and nothing piles up
}
TEST(component_keeps_what_was_made) {
    ComponentDraft d = read(std::string(kReg) + ".SUBCKT SECOND A B\nR1 A B 1\n.ENDS\n");
    movePin(d.drawing, 1, 'T', 0); d.name = "MINE";
    const std::string was = sides(d.drawing);
    d.text += "* another line\n"; readComponent(d);
    CHECK(d.name == "MINE" && sides(d.drawing) == was);
    d.chosen = 1; d.name.clear(); readComponent(d);
    CHECK(d.name == "SECOND" && d.pins.size() == 2 && d.drawing.pins.size() == 2);
}
TEST(component_uses_the_library) {   // a chip in one line, made of a block that comes with Melange
    const Library was = standardLibrary();
    setStandardLibrary(readLibrary("* a block\n.subckt CORE a b params: r=1k\nR1 a b {r}\n.ends\n.subckt BLOCK a b params: r=1k\nX1 a b CORE params: r={2*r}\n.ends\n"));
    ComponentDraft d = read(".subckt MYCHIP a b\nX1 a b BLOCK params: r=3k\n.ends\n");
    EQ(d.error, ""); CHECK(d.ready() && d.warnings.size() == 1);
    if (!d.warnings.empty()) EQ(d.warnings[0], "BLOCK is taken from Melange's library");
    const Library own = readLibrary(writeComponent(d));   // the person's folder is read by itself
    CHECK(own.warnings.empty() && own.subckt("MYCHIP") != nullptr);
    if (own.subckt("MYCHIP") != nullptr) NEAR(-1 / solveDC(readSpice("t\nV1 a 0 1\n" + own.subckt("MYCHIP")->text + "\nX1 a 0 MYCHIP\n.end\n").circuit).currents.at("v1"), 6e3, 1e-2);
    CHECK(read(".subckt MYCHIP a b\nX1 a b NOTTHERE\n.ends\n").error.find("notthere") != std::string::npos);
    setStandardLibrary(was);
}
TEST(component_model_line) {
    ComponentDraft d = read("* Small NPN\n.MODEL MYQ NPN(IS=1e-14 BF=250\n+ VAF=80)\n");
    EQ(d.error, ""); EQ(d.type, "NPN"); EQ(d.name, "MYQ"); CHECK(d.pins.empty());
    d.name = "Q-MINE";
    const Library lib = readLibrary(writeComponent(d));
    CHECK(lib.model("Q-MINE") != nullptr && lib.model("Q-MINE")->params.at("beta") == 250 && lib.note("Q-MINE") == "Small NPN");
}
TEST(component_errors) {
    CHECK(!read("").ready() && !read("").error.empty());
    CHECK(read("Hello, I am a web page").error.find(".SUBCKT") != std::string::npos);
    CHECK(read(".SUBCKT A 1 2\nR1 1 2 1k\n").error.find(".ENDS") != std::string::npos);
    CHECK(!read("** Encrypted\n$CDNENCSTART\n1234567890abcdef\n$CDNENCFINISH\n").ready());
    CHECK(!read(".SUBCKT A 1 2\nX1 1 2 MISSING\n.ENDS\n").ready());
    CHECK(read(".SUBCKT A 1 2\r\nR1 1 2 4.7\xC2\xB5\r\n.ENDS\r\n").ready());
    CHECK(componentNameError("OPA1656").empty() && componentNameError("A+B-2_x").empty());
    for (const char* bad : { "", "two words", "a/b", "..", "a*b", "con" }) CHECK_MSG(!componentNameError(bad).empty(), bad);
}
TEST(component_drawings) {
    ChipDrawing d = guessDrawing({ "IN+", "IN-", "VCC", "VEE", "OUT" });
    CHECK(d.pins[2].side == 'T' && d.pins[3].side == 'B' && d.pins[4].side == 'R' && d.pins[0].side == 'L');
    EQ(ampDrawing({ "inp", "inn", "vcc", "vee", "out" }, d), "");
    CHECK(d.shape == ChipDrawing::Shape::Amp && d.pins[0].slot == 1 && d.pins[1].slot == 0 && d.pins[4].side == 'R');
    movePin(d, 0, 'L', 0); CHECK(d.pins[0].slot == 0 && d.pins[1].slot == 1);   // on the triangle: they swap
    CHECK(!ampDrawing({ "a", "b" }, d).empty());
    d = guessDrawing({ "a", "b", "c" });
    movePin(d, 2, 'R', 9); movePin(d, 0, 'R', 0); CHECK(d.pins[0].slot == 0 && d.pins[2].slot == 1 && d.pins[1].slot == 0);
    CHECK(pinTextError("IN+").empty() && !pinTextError("a b").empty() && !pinTextError("a,b").empty());
}
TEST(component_lm3886) {   // the library's own example goes through the editor unchanged
    const Subcircuit* s = standardLibrary().subckt("LM3886");
    CHECK(s != nullptr && s->pins.size() == 7); if (s == nullptr) return;
    const ComponentDraft d = read("* " + standardLibrary().note("LM3886") + "\n" + s->text);
    CHECK_MSG(d.ready(), d.error);
    CHECK(d.drawing.pins.at(3).label == "MUTE" && d.drawing.pins.at(3).number == "8" && d.drawing.pins.at(6).side == 'R');
    const Library lib = readLibrary(writeComponent(d));
    CHECK(lib.warnings.empty() && lib.subckt("LM3886") != nullptr && lib.subckt("LM3886")->pins == s->pins);
}
