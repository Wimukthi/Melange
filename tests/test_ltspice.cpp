// Tests of the import of LTspice's drawings and SPICE netlists (sch_deck.h): tests/ltspice.
#include <algorithm>
#include <filesystem>
#include <fstream>
#include "../src/core/sch_deck.h"
#include "../src/core/sch_analysis.h"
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

TEST(ltspice_cable_and_laplace) {   // a tline, and an E line with Laplace= written on the sheet
    setLtspiceFiles({ {}, std::string(MELANGE_SOURCE) + "/lib/ltspice-symbols.txt" });
    const KicadImport k = importLtspice(kDir + "cable.asc", standardLibrary());
    CHECK_MSG(k.notes.empty(), notesOf(k));
    const Schematic s = loadSchematic(saveSchematic(k.schematic));
    EQ(part(s, "T1").type, "T");
    NEAR(part(s, "T1").get("td"), 30e-9, 1e-18);
    NEAR(part(s, "T1").get("z0"), 150, 1e-9);
    EQ(part(s, "E1").type, "Laplace");
    const Netlist n = buildNetlist(s);
    EQ(n.pinNodes.at("T1")[0], "in");
    EQ(n.pinNodes.at("T1")[1], "0");
    EQ(n.pinNodes.at("T1")[2], "out");
    EQ(n.pinNodes.at("E1")[2], "out");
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

TEST(netlist_parts_named_like_labels) {   // a coil LBL1: the drawing's own labels give way
    const std::filesystem::path f = std::filesystem::temp_directory_path() / "melange-labels.cir";
    std::ofstream(f) << "names\nV1 in 0 10\nLBL1 in a 1m\nLBL2 a b 1m\nR1 b out 1k\nR2 out 0 1k\nVSUP1 c 0 5\nR3 c out 1meg\n.op\n.end\n";
    const KicadImport k = importNetlist(f.string(), standardLibrary());
    std::filesystem::remove(f);
    CHECK_MSG(k.notes.empty(), notesOf(k));
    NEAR(volts(buildNetlist(k.schematic), "out"), 5, 0.01);
}

TEST(netlist_steps) {   // a .step that is one part's value, a source's or the temperature's becomes the analyses' step
    const auto import = [](const std::string& value, const std::string& lines) {
        const std::filesystem::path f = std::filesystem::temp_directory_path() / "melange-step.cir";
        std::ofstream(f) << "a divider\nV1 in 0 10\nR1 in out " << value << "\nR2 out 0 1k\n" << lines << "\n.op\n.end\n";
        const KicadImport k = importNetlist(f.string(), standardLibrary());
        std::filesystem::remove(f);
        return k;
    };
    KicadImport k = import("{rx}", ".param rx=1k\n.step param rx list 1k 4k 9k");
    CHECK_MSG(k.notes.empty(), notesOf(k));
    CHECK(k.schematic.analyses.size() == 1);
    if (k.schematic.analyses.empty()) return;
    EQ(k.schematic.analyses[0].step.part, "R1");
    const Dataset d = runSchematic(k.schematic, k.schematic.analyses[0]);
    const Signal* i = d.find("I(R2)");
    CHECK(d.x.size() == 3 && i != nullptr);
    if (i != nullptr && i->re.size() == 3) NEAR(i->re[1], 10.0 / 5000, 1e-9);
    k = import("1k", ".step v1 2 10 4");
    CHECK(k.schematic.analyses[0].step.part == "V1" && k.schematic.analyses[0].step.runs == 3 && k.schematic.analyses[0].step.to == 10);
    CHECK(runSchematic(k.schematic, k.schematic.analyses[0]).x == std::vector<double>({ 2, 6, 10 }));
    k = import("1k", ".step temp -40 80 60");
    CHECK(runSchematic(k.schematic, k.schematic.analyses[0]).x == std::vector<double>({ -40, 20, 80 }));
    k = import("{rx}", ".step dec param rx 100 10k 2");
    CHECK(k.schematic.analyses[0].step.values == StepOver::Values::Ratio && k.schematic.analyses[0].step.runs == 5);
    k = import("{rx*2}", ".step param rx 1k 3k 1k");   // more than a plain value: one point, and a note
    CHECK(k.schematic.analyses[0].step.part.empty() && !k.notes.empty());
}
