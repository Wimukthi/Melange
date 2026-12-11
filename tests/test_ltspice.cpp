// Tests of the import of LTspice's drawings and SPICE netlists (sch_deck.h): tests/ltspice.
#include <algorithm>
#include "../src/core/sch_deck.h"
#include "../src/core/sim_system.h"
#include "check.h"
using namespace ohm;

namespace {

const std::string kDir = std::string(MELANGE_SOURCE) + "/tests/ltspice/";

const Component& part(const Schematic& s, const std::string& id) {
    for (const Part& p : s.parts)
        if (p.comp.id == id) return p.comp;
    throw CircuitError("no part " + id);
}

std::string notesOf(const KicadImport& k) {
    std::string all;
    for (const std::string& n : k.notes) all += n + "\n";
    return all;
}

/// The voltage of a node at the operating point.
double volts(const Netlist& n, const std::string& node) {
    sim::System s(n.circuit);
    std::vector<double> x(s.dim(), 0.0);
    operatingPoint(s, x);
    return x[static_cast<size_t>(s.nodeIndex.at(node))];
}

int wires(const Schematic& s) { return static_cast<int>(s.wires.size()); }

}  // namespace

TEST(ltspice_drawing) {   // its symbols, a subcircuit and a model from files beside it, no LTspice needed
    setLtspiceFiles({ {}, std::string(MELANGE_SOURCE) + "/lib/ltspice-symbols.txt" });
    const KicadImport k = importLtspice(kDir + "follower.asc", standardLibrary());
    CHECK_MSG(k.parts == 8, std::to_string(k.parts));
    CHECK_MSG(notesOf(k).find("chip") != std::string::npos, notesOf(k));   // a symbol that is nowhere
    const Schematic s = loadSchematic(saveSchematic(k.schematic));
    const Netlist n = buildNetlist(s);
    const auto at = [&](const char* id, size_t pin) { return n.pinNodes.at(id)[pin]; };
    EQ(at("V1", 0), "in");
    EQ(at("V1", 1), "0");
    EQ(at("R1", 0) == "in" ? at("R1", 1) : at("R1", 0), at("C1", 0));
    EQ(at("C1", 1), "0");
    EQ(at("U1", 0), at("C1", 0));
    EQ(at("U1", 1), "out");
    EQ(at("U1", 2), "vp");
    EQ(at("U1", 3), "vn");
    EQ(at("U1", 4), "out");
    EQ(at("D1", 0), "out");
    EQ(at("D1", 1), "0");
    CHECK((at("R2", 0) == "out" && at("R2", 1) == "0") || (at("R2", 1) == "out" && at("R2", 0) == "0"));   // mirrored and turned
    NEAR(part(s, "R1").get("value"), 2000, 1e-9);
    NEAR(part(s, "D1").get("is"), 1e-12, 1e-20);
    CHECK(isAmp(part(s, "U1")));
    CHECK_MSG(static_cast<int>(s.subckts.size()) == 1, std::to_string(static_cast<int>(s.subckts.size())));
    CHECK(!s.analyses.empty() && s.analyses[0].type == Analysis::Type::Tran && s.analyses[0].tstop == 5e-3);
    NEAR(volts(n, "out"), 1, 1e-3);
    THROWS(importLtspice(kDir + "none.asc", standardLibrary()));
}

TEST(netlist_drawing) {   // placed, and wired
    const KicadImport k = importNetlist(kDir + "amp.cir", standardLibrary());
    CHECK_MSG(k.parts == 11, std::to_string(k.parts));
    CHECK_MSG(k.notes.empty(), notesOf(k));
    EQ(k.schematic.title, "Common emitter amplifier");
    CHECK_MSG(static_cast<int>(k.schematic.analyses.size()) == 2, std::to_string(static_cast<int>(k.schematic.analyses.size())));
    CHECK(wires(k.schematic) > 10);
    const Netlist n = buildNetlist(k.schematic);
    EQ(n.pinNodes.at("Q1")[1], n.pinNodes.at("R2")[0]);
    EQ(n.pinNodes.at("R1")[0], "vcc");
    EQ(n.pinNodes.at("R5")[0], "out");
    NEAR(volts(n, "vcc"), 12, 1e-9);
    const double c = volts(n, n.pinNodes.at("Q1")[0]);
    CHECK(c > 5 && c < 7.5);
    std::vector<Pt> at;   // no two parts at one place
    for (const Part& p : k.schematic.parts)
        if (p.type == Part::Type::Component) at.push_back(p.pos);
    std::sort(at.begin(), at.end());
    CHECK(std::adjacent_find(at.begin(), at.end()) == at.end());
}

TEST(netlist_parameters_and_switch) {
    const KicadImport k = importNetlist(kDir + "buck.cir", standardLibrary());
    CHECK_MSG(k.parts == 7, std::to_string(k.parts));
    CHECK_MSG(k.notes.empty(), notesOf(k));
    NEAR(part(k.schematic, "Vg").get("per"), 10e-6, 1e-12);
    const Netlist n = buildNetlist(k.schematic);
    NEAR(volts(n, "out"), 0, 0.01);   // the switch is off
    THROWS(importNetlist(std::string(MELANGE_SOURCE) + "/tests/kicad/test.kicad_sch", Library()));
}
