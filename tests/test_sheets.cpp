// tests/test_sheets.cpp - sheets as blocks, and buses: the file, the pins, the netlist, the simulation.
#include <cmath>
#include "check.h"
#include "../src/core/sch_analysis.h"
#include "../src/core/sch_file.h"
#include "../src/core/spice.h"

using namespace ohm;

namespace {

/// A divider by two as a sheet, twice in a row: 8 V -> divider -> divider.  In and out are ports.
const char* kDividers =
    "Melange 2\ntitle t\ndt 1e-06\ndiv 0.001\n"
    "part V1 V 0 0 1 amplitude=0 offset=8 wave=0\nground GND1 0 2 0\n"
    "part X1 X 10 0 0 subckt=half model=sheet\npart X2 X 30 0 0 subckt=half model=sheet\n"
    "probe P1 37 0 0\npart R1 R 40 2 1 value=1e+09\nground GND2 40 4 0\n"
    "wire 0 -2 5 -2\nwire 5 -2 5 0\nwire 15 0 25 0\nwire 35 0 40 0\n"
    "sheet half\n"
    "port LBL1 0 0 2 in\npart R1 R 2 0 0 value=1000\nport LBL2 4 0 0 out\npart R2 R 4 2 1 value=1000\nground GND1 4 4 0\nprobe P1 4 0 0\n"
    "end\n";

double at(const Schematic& s, const char* probe) {
    const Netlist n = buildNetlist(s);
    return solveDC(n.circuit).voltages.at(n.probes.at(probe));
}

int warned(const Netlist& n, const char* what) {
    int k = 0;
    for (const std::string& w : n.warnings) k += w.find(what) != std::string::npos;
    return k;
}

}  // namespace

TEST(sheets_file_and_pins) {
    const Schematic s = loadSchematic(kDividers);
    EQ(saveSchematic(s), kDividers);
    CHECK(s.sheets.size() == 1 && s.sheets[0].parts.size() == 6 && s.parts.size() == 7);
    const Part& x = s.parts[2];
    CHECK(isBlock(x) && x.comp.nodes == std::vector<std::string>({ "in", "out" }) && x.left == 1);
    const std::vector<Pt> pins = pinPositions(x);
    CHECK(pins.size() == 2 && pins[0] == Pt(5, 0) && pins[1] == Pt(15, 0));
    for (const char* bad : { "sheet a\nsheet a\n", "sheet\n", "sheet a.b\n", "part X1 X 0 0 0 subckt=no model=sheet\n", "port L 0 0 0\n", "bus 1 2 3\n", "label L 0 0 0 D[0..]\n", "label L 0 0 0 D[0..99]\n" })
        THROWS(loadSchematic(std::string("Melange 2\ntitle t\ndt 1\ndiv 1\n") + bad + "end\n"));
}

TEST(sheets_simulate) {
    const Schematic s = loadSchematic(kDividers);
    const Netlist n = buildNetlist(s);
    CHECK(n.circuit.components.size() == 6 && n.warnings.empty());
    CHECK(n.probeIds == std::vector<std::string>({ "P1", "X1.P1", "X2.P1" }));
    // 8 V through 1k into (1k parallel 2k = 667 ohm) = 3.2 V, half of that at the end.
    NEAR(at(s, "X1.P1"), 3.2, 1e-6);
    NEAR(at(s, "P1"), 1.6, 1e-5);
    CHECK(n.probes.at("X2.P1") == n.probes.at("P1"));
    CHECK(n.pinNodes.at("X1.R1").size() == 2 && n.pinNodes.at("X1")[1] == n.pinNodes.at("X1.R1")[1]);
    const Netlist v = sheetView(n, "X1.");
    CHECK(v.pinNodes.count("R1") == 1 && v.pinNodes.count("X1") == 0 && v.probes.at("P1") == n.probes.at("X1.P1"));
    const Dataset d = runSchematic(s, defaultAnalysis(Analysis::Type::OP, s));
    CHECK(d.find("V(X1.P1)") != nullptr && d.find("V(P1)") != nullptr);
    // It exports as one flat SPICE deck that reads back to the same circuit.
    const SpiceDeck back = readSpice(writeSpice(n.circuit, {}, "t"));
    CHECK(back.circuit.components.size() == 6);
}

TEST(sheets_errors) {
    Schematic s = loadSchematic(kDividers);
    Part self = s.parts[2];
    self.comp.id = "X9";
    self.pos = { 50, 50 };
    s.sheets[0].parts.push_back(self);   // a sheet in itself
    THROWS(buildNetlist(s));
    CHECK(sheetHolds(s, "half", "half"));
    s = loadSchematic(kDividers);
    s.sheets[0].parts.push_back(s.sheets[0].parts[1]);   // two R1 in the sheet
    THROWS(buildNetlist(s));
    s = loadSchematic(kDividers);
    s.sheets.clear();
    THROWS(buildNetlist(s));
    s = loadSchematic(kDividers);
    s.parts[3].pos.x += 100;   // a block pin left open
    CHECK(warned(buildNetlist(s), "X2 has an unconnected pin") == 2);
}

TEST(sheets_behavioural) {   // a B source in a sheet reads the sheet's own nets and parts
    const Schematic s = loadSchematic(
        "Melange 2\ntitle t\ndt 1e-06\ndiv 0.001\npart V1 V 0 0 1 wave=0 offset=3\nground GND1 0 2 0\npart X1 X 10 0 0 subckt=sq model=sheet\n"
        "wire 0 -2 5 -2\nwire 5 -2 5 0\nprobe P1 15 0 0\npart R9 R 15 2 1 value=1000\nground GND2 15 4 0\n"
        "sheet sq\nport LBL1 0 0 2 a\npart R1 R 0 2 1 value=1000\nground GND1 0 4 0\npart B1 B 8 2 1 output=0 expr=V(A)*v(R1.0,0)\nground GND2 8 4 0\nport LBL2 8 0 0 y\nend\n");
    NEAR(at(s, "P1"), 9, 1e-6);
}

TEST(buses) {
    for (const char* ok : { "D[0..3]", "D[3..0]", "A_B[10..12]" }) CHECK(checkLabelName(ok).empty() && !busNets(ok).empty());
    for (const char* bad : { "D[0..", "D[..3]", "[0..3]", "D[0..64]", "D[0..3]x", "D.1" }) CHECK(!checkLabelName(bad).empty() && busNets(bad).empty());
    CHECK(busNets("D[2..0]") == std::vector<std::string>({ "D2", "D1", "D0" }) && busNets("D0").empty());

    // Two sources drive D1 and D0; a bus brings them to a sheet whose port Q[1..0] gives Q1 D1's and Q0 D0's.
    const std::string head = "Melange 2\ntitle t\ndt 1e-06\ndiv 0.001\npart V1 V 0 0 1 wave=0 offset=1\nground GND1 0 2 0\nlabel LBL1 0 -2 0 D0\n"
                             "part V2 V 4 0 1 wave=0 offset=2\nground GND2 4 2 0\nlabel LBL2 4 -2 0 D1\n"
                             "part X1 X 30 0 0 subckt=s model=sheet\nlabel LBL3 10 0 0 ";
    const std::string tail = "\nbus 10 0 25 0\nwire 12 -4 12 0\nlabel LBL4 12 -4 3 D1\n"
                             "sheet s\nport LBL1 0 0 2 Q[1..0]\nlabel LBL2 6 0 0 Q1\npart R1 R 6 2 1 value=1000\nground GND1 6 4 0\nprobe P1 6 0 0\nend\n";
    Schematic s = loadSchematic(head + "D[1..0]" + tail);
    EQ(saveSchematic(loadSchematic(saveSchematic(s))), saveSchematic(s));
    Netlist n = buildNetlist(s);
    NEAR(at(s, "X1.P1"), 2, 1e-9);
    EQ(n.probes.at("X1.P1"), "D1");
    CHECK(warned(n, "unconnected") <= 2 && warned(n, "bus") == 0);
    s = loadSchematic(head + "D[0..1]" + tail);   // the other way round
    NEAR(at(s, "X1.P1"), 1, 1e-9);
    s = loadSchematic(head + "D[0..2]" + tail);
    CHECK(warned(buildNetlist(s), "as many nets") == 1);
    // A plain wire on a bus without a label, a part's pin on a bus, a bus label on a plain wire.
    s.parts.erase(s.parts.end() - 1);
    CHECK(warned(buildNetlist(s), "no net label") == 1);
    s.parts[0].pos = { 14, 2 };
    CHECK(warned(buildNetlist(s), "V1 is on a bus") == 1);
    for (Wire& w : s.wires) w.bus = false;
    CHECK(warned(buildNetlist(s), "LBL3 is a bus") == 1);
}
