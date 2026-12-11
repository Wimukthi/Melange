// Tests of the KiCad import (sch_kicad.h): tests/kicad/test.kicad_sch and the sheet in it.
#include <cmath>
#include "../src/core/sch_kicad.h"
#include "check.h"
using namespace ohm;

static const Component& part(const Schematic& s, const std::string& id) {
    for (const Part& p : s.parts)
        if (p.comp.id == id) return p.comp;
    throw CircuitError("no part " + id);
}

TEST(kicad_import) {
    const KicadImport k = importKicad(std::string(MELANGE_SOURCE) + "/tests/kicad/test.kicad_sch", standardLibrary());
    EQ(std::to_string(k.parts) + " " + std::to_string(k.left), "5 1");   // V1 R1 R2 Q1 R3; J1 is no part, R9 is not fitted
    NEAR(part(k.schematic, "V1").get("offset"), 3, 1e-12);
    NEAR(part(k.schematic, "R1").get("value"), 4700, 1e-9);
    NEAR(part(k.schematic, "R2").get("value"), 10e3, 1e-9);
    EQ(part(k.schematic, "Q1").model, "2N3904");
    const Schematic s = loadSchematic(saveSchematic(k.schematic));
    const Netlist n = buildNetlist(s);
    const auto at = [&](const char* id, size_t pin) { return n.pinNodes.at(id)[pin]; };
    EQ(at("V1", 1), "0");
    EQ(at("R2", 1), "0");
    EQ(at("V1", 0), at("R1", 0));
    EQ(at("R1", 1), "OUT");
    EQ(at("R2", 0), "OUT");
    EQ(at("Q1", 1), "OUT");      // its base
    EQ(at("Q1", 0), "0");        // mirrored upside down: the collector below, at ground
    EQ(at("Q1", 2), "+5V");
    EQ(at("R3", 0), "OUT");      // in the sheet
    EQ(at("R3", 1), "+5V");
    EQ(at("VSUP1", 0), "+5V");   // the supply that nothing on the drawing gives
    NEAR(part(s, "VSUP1").get("offset"), 5, 1e-12);
    std::string notes;
    for (const std::string& t : k.notes) notes += t + "\n";
    CHECK_MSG(notes.find("J1 (Out)") != std::string::npos && notes.find("R9") != std::string::npos, notes);
}

TEST(kicad_errors_and_names) {
    THROWS(importKicad(std::string(MELANGE_SOURCE) + "/tests/kicad/none.kicad_sch", Library()));
    THROWS(importKicad(std::string(MELANGE_SOURCE) + "/CMakeLists.txt", Library()));
    double v = 0;
    CHECK(kicad::railVoltage("+3V3", v) && std::fabs(v - 3.3) < 1e-9);
    CHECK(kicad::railVoltage("-12V", v) && v == -12);
    CHECK(kicad::railVoltage("+5VA", v) && v == 5);
    CHECK(!kicad::railVoltage("VCC", v) && !kicad::railVoltage("VIN", v) && !kicad::railVoltage("5", v));
}

TEST(library_vendor_models) {   // parentheses apart from the type, commas, and parameters that Melange has not: read, and said
    const Library l = readLibrary(".model QX NPN (BF=200, IS=1e-14 Vceo=40 mfg=Any)\n.model DX D(IS=1n N=1.2 Iave=1 Vpk=100 type=silicon)\n"
                                  ".subckt two a b\nR1 a c 1k\nD1 c b DY\n.model DY D (IS=1p)\n.ends\n");
    CHECK(l.model("QX") != nullptr && l.model("DX") != nullptr && l.subckt("two") != nullptr);
    NEAR(l.model("QX")->params.at("beta"), 200, 1e-9);
    NEAR(l.model("DX")->params.at("n"), 1.2, 1e-9);
    CHECK(l.warnings.size() == 2 && l.warnings[0].find("vceo") != std::string::npos);
}
