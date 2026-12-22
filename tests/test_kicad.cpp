// Tests of the KiCad import (sch_kicad.h): tests/kicad/test.kicad_sch and the sheet in it.
#include <cmath>
#include "../src/core/sch_kicad.h"
#include "../src/core/sch_kicad_names.h"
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

TEST(kicad_parts_by_rules) {   // tests/kicad/parts.kicad_sch: symbols of anybody's making; each part with its model and the numbers of its pins
    const kicad::Design d = kicad::read(std::string(MELANGE_SOURCE) + "/tests/kicad/parts.kicad_sch");
    const kicad::Parts p = kicad::partsOf(d, ".", standardLibrary());
    std::string got;
    for (const kicad::Placed& q : p.placed) {
        got += q.comp.id + " " + (q.comp.type == "X" ? q.comp.subckt : q.comp.model.empty() ? q.comp.type : q.comp.model);
        for (const kicad::Placed::Use& u : q.pins) {
            const std::string net = u.net < 0 || d.nets[static_cast<size_t>(u.net)].names.empty() ? "open" : d.nets[static_cast<size_t>(u.net)].names[0];
            got += " " + (q.comp.id == "C1" ? net : net.substr(net.find('.') + 1));
        }
        got += "\n";
    }
    EQ(got,
       "BR1 gbj2510 2 3 1 4\n"
       "BR2 db107 1 2 3 4\n"
       "K1 relay 2 5 1 3 4\n"
       "K2 relay-2p A1 A2 11 14 12 21 24 22\n"
       "K3 relay 2 5 1 3 4\n"
       "R1 R 1 4\n"
       "R1s1 R 1 2\n"
       "R1s2 R 4 3\n"
       "RN1_1 R 1 4\n"
       "RN1_2 R 2 3\n"
       "U1 lm339 5 4 3 12 1\n"
       "U2A 74hc74 2 3 4 1 5 6 14 7\n"
       "U2B 74hc74 12 11 10 13 9 8 14 7\n"
       "U3A Gate 3 1 2 14 7\n"
       "U3B Gate 6 4 5 14 7\n"
       "U4A Gate 3 1 2 14 7\n"
       "U4B Gate 6 4 5 14 7\n"
       "U5A uln2003 16 1 8\n"
       "U5B uln2003 15 2 8\n"
       "U7 icl7660 8 3 5\n"
       "C1 C U7.2 U7.4\n"
       "U8 ltv817 1 2 3 4\n"
       "U9 ltv817 1 2 3 4\n"
       "U10 ldo 1 3 2\n"
       "U11 ldo 3 1 2\n"
       "U12 ldo-neg 1 2 3\n"
       "U13 buck 1 3 2 4 open\n"
       "U15 dcdc 2 1 3 4\n"
       "U16 dcdc-dual 2 1 6 5 4\n"
       "U17 boost 5 2 1 3 4\n"
       "U19 lm2596-5 1 3 2 4 5\n"
       "U14A tlv9002 3 2 8 4 1\n"
       "U14B tlv9002 5 6 8 4 7\n"
       "Q1A BC847B 6 2 1\n"
       "Q1B BC847B 3 5 4\n"
       "Q2 IRF520 2 1 3\n"
       "D1 SS34 2 1\n"
       "D2 MUR120 2 1\n"
       "D3 LED-RED 2 1\n"
       "D4b LED-BLUE 1 4\n"
       "D4g LED-GREEN 1 3\n"
       "D4r LED-RED 1 2\n"
       "D5a BAS16 1 3\n"
       "D5b BAS16 3 2\n"
       "D6a BAT54 1 3\n"
       "D6b BAT54 2 3\n");
    std::string left, notes;
    for (const std::string& t : p.left) left += t + "; ";
    for (const std::string& t : p.notes) notes += t + "\n";
    EQ(left, "K4 (X); U18 (ZZ1234); U6 (74HC138); ");   // latching, a converter whose reference nothing says, and a decoder whose A B C E are no transistor
    for (const char* says : { "BR1 GBU1510 as GBJ2510", "K1 12 V, K2 24 V, K3 5 V", "U10 HT7533A-1 3.3 V", "U12 L7908 -8 V", "U7 CAP+ CAP-" })
        CHECK_MSG(notes.find(says) != std::string::npos, std::string(says) + " is not in: " + notes);
    const auto value = [&](const char* id, const char* name) {
        for (const kicad::Placed& q : p.placed)
            if (q.comp.id == id) return q.comp.params.at(name);
        throw CircuitError("no part " + std::string(id));
    };
    NEAR(value("R1", "value"), 0.025, 1e-12);
    NEAR(value("K2", "r"), 1600, 1e-9);
    NEAR(value("U10", "vo"), 3.3, 1e-12);
    NEAR(value("U11", "vo"), 1.25, 1e-12);   // adjustable: against its ADJ pin
    NEAR(value("U13", "vref"), 5, 1e-12);
    NEAR(value("U15", "io"), 1, 1e-12);
    NEAR(value("U15", "vmin"), 17.1, 1e-9);
    NEAR(value("U16", "vo"), 15, 1e-12);
    NEAR(value("U16", "io"), 2 / 30.0, 1e-9);
    NEAR(value("U17", "f"), 600e3, 1e-3);
}

TEST(kicad_drawn_chips) {   // a part with a drawing of its own: every pin joined to its net, whichever side it is on
    kicad::Design d = kicad::read(std::string(MELANGE_SOURCE) + "/tests/kicad/parts.kicad_sch");
    for (kicad::Net& n : d.nets)
        if (!n.names.empty() && n.names[0] == "U19.3") n.ground = true;
    const kicad::Parts p = kicad::partsOf(d, ".", standardLibrary());
    const KicadImport r = drawDesign(std::move(d), p, "t", "KiCad");
    for (const std::string& n : r.notes) CHECK_MSG(n.find("may be wrong") == std::string::npos, n);
    const Circuit c = buildNetlist(r.schematic).circuit;
    for (const Component& q : c.components)
        if (q.id == "U19") EQ(q.nodes[0] + " " + q.nodes[1] + " " + q.nodes[2] + " " + q.nodes[3] + " " + q.nodes[4], "U19_1 0 U19_2 U19_4 U19_5");
}

TEST(kicad_import_names) {   // "Import names.txt": what stands first wins, and a user's folder stands first
    const kicad::Names n({ "pin out = y o", "pin U9.out = z", "part TL072 = AB#2* C?D", "order X* = 3 1 2", "describe LTV817 4 = OPTO !TRIAC",
                           "rating schottky 1 10 SS(\\d)(\\d+)", "rating fast 1 L US(\\d)([A-M])", "rating bridge =0.5 100 MB(\\d)", "output 0.1 HT7\\d(\\d\\d)", "rating bad 1 1 ((" });
    CHECK(n.rank("U1", "out", "out") == 0 && n.rank("U1", "out", "o") == 2 && n.rank("U1", "out", "z") == -1 && n.rank("U9", "out", "z") == 1);
    CHECK(n.sameAs("ab12-x") && *n.sameAs("ab12-x") == "TL072" && n.sameAs("CxD") && !n.sameAs("ABC2") && !n.sameAs("C-xD"));
    CHECK(n.order("X7", "order") && n.order("X7", "order")->size() == 3 && !n.order("X7", "relay"));
    CHECK(n.described("OPTO, VCE 70V", 4) && !n.described("OPTO, VCE 70V", 6) && !n.described("OPTO TRIAC", 4));
    NEAR(n.rating("SS210").amps, 2, 1e-12);
    NEAR(n.rating("SS210").volts, 100, 1e-12);
    NEAR(n.rating("US1D").volts, 200, 1e-12);
    NEAR(n.rating("MB6S").amps, 0.5, 1e-12);
    NEAR(n.output("HT7533A"), 3.3, 1e-12);
    const kicad::Rating r = kicad::ratingIn("60V 500mA Schottky diode, SOD-123");
    CHECK(r.kind == "schottky" && std::fabs(r.volts - 60) < 1e-9 && std::fabs(r.amps - 0.5) < 1e-9);
    const kicad::Names two({ "part LM358 = MYAMP*", "relay MYRELAY* = 2 5  1 4 3", "part TL072 = MYAMP*" });   // as in docs/import-export.md
    CHECK(*two.sameAs("MYAMP2") == "LM358" && two.order("MYRELAY-5V", "relay")->size() == 5);
    Library a, b;
    a.importNames = { "part A = X" };
    b.importNames = { "part B = X" };
    a.add(b);
    CHECK(*kicad::Names(a.importNames).sameAs("X") == "B");
}

TEST(library_vendor_models) {   // parentheses apart from the type, commas, and parameters that Melange has not: read, and said
    const Library l = readLibrary(".model QX NPN (BF=200, IS=1e-14 Vceo=40 mfg=Any)\n.model DX D(IS=1n N=1.2 Iave=1 Vpk=100 type=silicon)\n"
                                  ".subckt two a b\nR1 a c 1k\nD1 c b DY\n.model DY D (IS=1p)\n.ends\n");
    CHECK(l.model("QX") != nullptr && l.model("DX") != nullptr && l.subckt("two") != nullptr);
    NEAR(l.model("QX")->params.at("beta"), 200, 1e-9);
    NEAR(l.model("DX")->params.at("n"), 1.2, 1e-9);
    CHECK(l.warnings.size() == 2 && l.warnings[0].find("vceo") != std::string::npos);
}
