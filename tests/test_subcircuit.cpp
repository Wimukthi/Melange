// tests/test_subcircuit.cpp - subcircuit parts: definitions (makeSubcircuit), flattening in the simulator, the
// schematic's pins, netlist and file.
#include "check.h"
#include "../src/core/schematic.h"

using namespace ohm;

namespace {

const char* kDivider = ".subckt div in out params: ratio=0.5 rt=10k\n"
                       "R1 in out {rt*(1-ratio)}\nR2 out 0 {rt*ratio}\n.ends\n";
const char* kBuffer = ".subckt buf in out\nE1 int 0 POLY(1) (in,0) 0 1\nRo int out 1\nX1 int mid div ratio=0.25\n.ends\n";

Circuit dividerCircuit() {
    Circuit c;
    c.subckts = { makeSubcircuit(kDivider), makeSubcircuit(kBuffer) };
    Component v;
    v.id = "V1";
    v.type = "V";
    v.nodes = { "In", "0" };
    v.set("offset", 8);
    Component x;
    x.id = "X1";
    x.type = "X";
    x.subckt = "div";
    x.nodes = { "In", "Out" };
    Component y = x;
    y.id = "U2";
    y.subckt = "BUF";   // names are found whatever their case
    y.nodes = { "Out", "Buffered" };
    c.components = { v, x, y };
    return c;
}

}  // namespace

TEST(subcircuit_definition) {
    const Subcircuit s = makeSubcircuit(std::string("* a comment\n") + kDivider);
    CHECK(s.name == "div" && s.pins == std::vector<std::string>({ "in", "out" }));
    CHECK(s.params.size() == 2 && s.params.at("ratio") == 0.5 && s.params.at("rt") == 10e3);
    THROWS(makeSubcircuit("R1 a b 1k\n"));
    THROWS(makeSubcircuit(".subckt lonely\n.ends\n"));
    THROWS(makeSubcircuit(".subckt p a params: k={nosuch}\n.ends\n"));
}

TEST(subcircuit_flattened_in_the_simulator) {   // the X parts' parts, renamed after them, with their parameters
    Circuit c = dividerCircuit();
    Solution s = solveDC(c);
    NEAR(s.voltages.at("Out"), 4, 1e-6);
    NEAR(s.voltages.at("Buffered"), 4, 1e-6);                  // 1 ohm into the divider's 10k
    NEAR(s.voltages.at("U2.mid"), 1, 1e-6);     // the buffer's node, which its own divider drives
    CHECK(s.currents.count("X1.r1") == 1 && s.currents.count("U2.x1.r2") == 1);
    c.components[1].set("ratio", 0.75);
    s = solveDC(c);
    NEAR(s.voltages.at("Out"), 6, 1e-6);
    Simulator sim(c, 1e-6);
    sim.step();
    NEAR(sim.voltage("Out"), 6, 1e-6);

    Circuit bad = dividerCircuit();
    bad.components[1].set("nosuch", 1);
    THROWS(solveDC(bad));
    bad = dividerCircuit();
    bad.components[1].subckt = "missing";
    THROWS(solveDC(bad));
    bad = dividerCircuit();
    bad.components[1].nodes.push_back("extra");
    THROWS(solveDC(bad));
    bad = dividerCircuit();
    bad.components[1].subckt.clear();
    THROWS(solveDC(bad));
}

TEST(subcircuit_in_a_schematic) {   // a box with its definition's pins; the file carries the definition
    Schematic s;
    s.title = "divider";
    s.subckts = { makeSubcircuit(kDivider) };
    Part v;
    v.comp.id = "V1";
    v.comp.type = "V";
    v.comp.set("offset", 10);
    v.pos = { 0, 0 };
    v.rot = 1;
    Part x;
    x.comp.id = "X1";
    x.comp.type = "X";
    x.comp.subckt = "div";
    x.comp.nodes = s.subckts[0].pins;
    x.comp.set("ratio", 0.2);
    x.pos = { 10, 0 };
    Part g;
    g.type = Part::Type::Ground;
    g.comp.id = "GND1";
    g.pos = { 0, 6 };
    s.parts = { v, x, g };
    const std::vector<Pt> pins = pinPositions(x);
    CHECK(pins.size() == 2 && pins[0] == Pt({ 7, 0 }) && pins[1] == Pt({ 13, 0 }));
    s.wires = { { { 0, -2 }, { 7, -2 } }, { { 7, -2 }, { 7, 0 } }, { { 0, 2 }, { 0, 6 } } };
    const Netlist n = buildNetlist(s);
    CHECK(n.circuit.subckts.size() == 1);
    const Solution sol = solveDC(n.circuit);
    NEAR(sol.voltages.at(n.pinNodes.at("X1")[1]), 2, 1e-6);

    const Schematic back = loadSchematic(saveSchematic(s));
    CHECK(back.subckts.size() == 1 && back.subckts[0].text == s.subckts[0].text);
    CHECK(back.parts[1].comp.subckt == "div" && back.parts[1].comp.nodes == s.subckts[0].pins && back.parts[1].comp.params == x.comp.params);
    CHECK(saveSchematic(back) == saveSchematic(s));

    std::string text = saveSchematic(s);
    THROWS(loadSchematic(text.substr(0, text.find("subckt ")) + text.substr(text.find('\n', text.find("subckt ")) + 1)));   // no definition
    std::string wrong = text;
    wrong.replace(wrong.find("ratio=0.2"), 9, "gain=2");
    THROWS(loadSchematic(wrong));
    pinPositions(x);
}

TEST(subcircuit_pin_layout) {   // n pins: (n+1)/2 on the left, the rest on the right, 2 apart, centred
    Part x;
    x.comp.type = "X";
    x.comp.nodes = { "a", "b", "c", "d", "e" };
    const std::vector<Pt> p = pinPositions(x);
    CHECK(p.size() == 5);
    CHECK(p[0] == Pt({ -3, -2 }) && p[1] == Pt({ -3, 0 }) && p[2] == Pt({ -3, 2 }));
    CHECK(p[3] == Pt({ 3, -1 }) && p[4] == Pt({ 3, 1 }));
    x.rot = 1;
    CHECK(pinPositions(x)[0] == Pt({ 2, -3 }));
}
