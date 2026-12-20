// tests/test_real.cpp - real parts (real.h): the kinds file, the numbers for a part, and real circuits checked against
// exact formulas: a source's internal resistance, an inductor's winding resistance, a capacitor's leakage, and a real
// capacitor's impedance across its self-resonance.
#include "../src/core/circuit.h"
#include "../src/core/library.h"
#include "../src/core/real.h"
#include "../src/core/sch_file.h"
#include "../src/core/schematic.h"
#include "check.h"
#include <cmath>
#include <complex>
#include <fstream>
#include <sstream>
using namespace ohm;
constexpr double kPi = 3.14159265358979323846;
namespace {
Component comp(const std::string& id, const std::string& type, const std::string& a, const std::string& b, double value) {
    Component c; c.id = id; c.type = type; c.nodes = { a, b };
    if (type == "V" || type == "I") c.params["offset"] = value; else c.params["value"] = value;
    return c;
}
std::vector<RealKind> kinds(const std::string& text) {
    std::vector<std::string> w;
    std::vector<RealKind> k = readRealKinds(text, w);
    CHECK(w.empty());
    return k;
}
const RealKind* named(const std::vector<RealKind>& all, const std::string& type, const std::string& name) {
    for (const RealKind& k : all) if (k.type == type && k.name == name) return &k;
    return nullptr;
}
}  // namespace

TEST(real_kinds_file) {   // the file that comes with Melange reads without a warning and holds every type
    std::ifstream in(std::string(MELANGE_SOURCE) + "/lib/Real parts.ini", std::ios::binary);
    std::stringstream text; text << in.rdbuf();
    std::vector<std::string> w;
    const std::vector<RealKind> all = readRealKinds(text.str(), w);
    for (const std::string& s : w) std::printf("  %s\n", s.c_str());
    CHECK(w.empty());
    for (const char* t : { "R", "C", "L", "V", "I", "D", "NPN", "PNP", "NMOS", "PMOS" }) {
        int n = 0; for (const RealKind& k : all) n += k.type == t;
        CHECK(n >= 2);
    }
    CHECK(standardLibrary().realKinds.size() == all.size());   // read with the libraries
    for (const RealKind& k : all) CHECK(readRealKinds(formatRealKind(k), w).front() == k);   // and written back exactly
    // The kind a part takes: by value, by waveform, by name.
    Component c = comp("C1", "C", "a", "0", 100e-9);
    EQ(realKindOf(c, all)->name, std::string("Ceramic X7R"));
    c.params["value"] = 470e-6;
    EQ(realKindOf(c, all)->name, std::string("Aluminium electrolytic"));
    NEAR(realValues(*realKindOf(c, all), c).at("esr"), 0.3 * std::pow(100.0 / 470.0, 0.75), 1e-12);
    c.model = "Film (polyester)";
    EQ(realKindOf(c, all)->name, std::string("Film (polyester)"));
    c.model = "nothing of that name";
    EQ(realKindOf(c, all)->name, std::string("Aluminium electrolytic"));
    Component v = comp("V1", "V", "a", "0", 5);
    EQ(realKindOf(v, all)->name, std::string("Bench supply"));
    v.params["wave"] = 1;
    EQ(realKindOf(v, all)->name, std::string("Function generator"));
    EQ(realKindOf(comp("D1", "D", "a", "0", 0), all)->name, std::string("Small-signal diode"));   // no model: the default
    // What cannot be read is a warning naming its line; the rest is kept.
    w.clear();
    const std::vector<RealKind> bad = readRealKinds("[Q: x]\nesr=1\n[C: a]\nesr = -1\nesq = 2\nleak = v(x)\nesl = 1n\n[C a]\n", w);
    CHECK(w.size() == 5 && bad.size() == 1 && bad[0].values.size() == 1);
    CHECK(w[0].rfind("line 1:", 0) == 0);
}

TEST(real_source_and_inductor) {   // DC: 10 V with 1 Ohm inside into 9 Ohm gives 9 V; a 2 Ohm winding with 8 Ohm gives 0.8 V
    const std::vector<RealKind> k = kinds("[V: Supply]\ndefault = dc\nrint = 1\n[L: Coil]\ndefault = yes\ndcr = 2\ncpar = 1p\n");
    Circuit c;
    c.components = { comp("V1", "V", "in", "0", 10), comp("R1", "R", "in", "0", 9) };
    const Circuit r = realCircuit(c, k);
    CHECK(r.components.size() == 3 && r.components[0].id == "V1" && r.components[1].id == "V1#rint");
    const Solution s = solveDC(r);
    NEAR(s.voltages.at("in"), 9, 1e-9);
    NEAR(s.currents.at("V1"), -1, 1e-9);   // the source's own current, as before
    Circuit l;
    l.components = { comp("V1", "V", "in", "0", 1), comp("L1", "L", "in", "mid", 1e-3), comp("R1", "R", "mid", "0", 8) };
    const Solution t = solveDC(realCircuit(l, kinds("[L: Coil]\ndcr = 2\n")));
    NEAR(t.voltages.at("mid"), 0.8, 1e-9);
    NEAR(t.currents.at("L1"), 0.1, 1e-9);
    CHECK(realCircuit(l, {}).components.size() == 3);   // no kinds: the ideal circuit
}

TEST(real_capacitor_leaks_and_resonates) {
    // An electrolytic's leakage: 100/value = 1 MOhm for 100 uF, against 1 MOhm from 10 V: 5 V at DC.
    Circuit c;
    c.components = { comp("V1", "V", "in", "0", 10), comp("R1", "R", "in", "mid", 1e6), comp("C1", "C", "mid", "0", 100e-6) };
    NEAR(solveDC(realCircuit(c, kinds("[C: Elco]\nleak = 100 / value\n"))).voltages.at("mid"), 5, 1e-5);   // within the 1 pS every node has to ground
    // A real capacitor: 100 nF with ESR 0.1 Ohm and ESL 10 nH behind 50 Ohm.  Its impedance is ESR + j(wL - 1/wC):
    // the divider matches the formula everywhere, and at f0 = 1/(2 pi sqrt(LC)) only the ESR is left.
    const double C = 100e-9, L = 10e-9, esr = 0.1, R = 50;
    Circuit d;
    d.components = { comp("V1", "V", "in", "0", 0), comp("R1", "R", "in", "out", R), comp("C1", "C", "out", "0", C) };
    const Circuit real = realCircuit(d, kinds("[C: Cap]\nesr = 0.1\nesl = 10n\n"));
    const double f0 = 1 / (2 * kPi * std::sqrt(L * C));
    const std::vector<double> freqs = { 1e3, 100e3, f0, 10e6, 100e6 };
    const AcResult ac = solveAC(real, "V1", freqs);
    for (size_t i = 0; i < freqs.size(); ++i) {
        const double w = 2 * kPi * freqs[i];
        const std::complex<double> z(esr, w * L - 1 / (w * C));
        const double want = 20 * std::log10(std::abs(z / (z + R)));
        NEAR(ac.db.at("out")[i], want, 1e-6);
    }
    NEAR(ac.db.at("out")[2], 20 * std::log10(esr / (esr + R)), 1e-6);   // -54 dB at resonance, not minus infinity
}

TEST(real_mode_in_the_file) {   // "real on" and the kinds go into the file and back; only Real mode changes the netlist
    Schematic s = loadSchematic("Melange 2\ntitle t\ndt 1e-05\ndiv 0.001\npart V1 V 0 0 1 offset=10\npart R1 R 4 -2 0 value=9\n"
                                "ground G1 0 2 0\nwire 0 -2 2 -2\nwire 6 -2 6 2\nwire 6 2 0 2\nend\n");
    const size_t ideal = buildNetlist(s).circuit.components.size();
    s.real = true;
    s.realKinds = kinds("[V: Supply]\nnote = a lab supply; 3 A\ndefault = dc\nrint = 1\n");
    const std::string text = saveSchematic(s);
    CHECK(text.find("real on\n") != std::string::npos && text.find("realkind [V: Supply]") != std::string::npos);
    const Schematic back = loadSchematic(text);
    CHECK(back.real && back.realKinds == s.realKinds);
    EQ(saveSchematic(back), text);
    const Netlist n = buildNetlist(back);
    CHECK(n.circuit.components.size() == ideal + 1);
    NEAR(solveDC(n.circuit).voltages.at(n.pinNodes.at("R1")[0]) - solveDC(n.circuit).voltages.at(n.pinNodes.at("R1")[1]), 9, 1e-9);
    bool threw = false;
    try { (void)loadSchematic("Melange 2\ntitle t\ndt 1e-05\ndiv 0.001\nreal maybe\nend\n"); } catch (const CircuitError&) { threw = true; }
    CHECK(threw);
}

TEST(real_ratings_by_model) {   // diodes and transistors: ratings alone, found by the library model's name
    CHECK(modelFits("LED-RED", "LED-IR, LED-RED*") && modelFits("led-red-hb", "LED-RED*") && !modelFits("LED-REDX", "LED-RED"));
    CHECK(modelFits("1N4007", "1N400*") && modelFits("MUR160", "MUR1*0") && !modelFits("1N5408", "1N400*, UF*"));
    CHECK(modelFits("TIP31C", "*31*") && modelFits("ANY", "*") && !modelFits("", "A*") && !modelFits("BC547", ""));
    std::ifstream in(std::string(MELANGE_SOURCE) + "/lib/Real parts.ini", std::ios::binary);
    std::stringstream text; text << in.rdbuf();
    std::vector<std::string> w;
    const std::vector<RealKind> all = readRealKinds(text.str(), w);
    const auto kindOf = [&](const char* type, const char* model) {
        Component c = comp("X1", type, "a", "0", 0);
        if (std::string(type) == "NPN" || std::string(type) == "PNP" || std::string(type) == "NMOS" || std::string(type) == "PMOS") c.nodes = { "a", "b", "0" };
        c.model = model;
        const RealKind* k = realKindOf(c, all);
        return k ? k->name : std::string("none");
    };
    EQ(kindOf("D", "LED-RED"), std::string("LED"));
    EQ(kindOf("D", "1N4007"), std::string("Rectifier 1 A"));
    EQ(kindOf("D", "1N5408"), std::string("Rectifier 3 A"));
    EQ(kindOf("D", "BZX55C5V1"), std::string("Zener 0.5 W"));
    EQ(kindOf("D", "1N4148"), std::string("Small-signal diode"));
    EQ(kindOf("NPN", "TIP31C"), std::string("Power, on a heatsink"));
    EQ(kindOf("NPN", "BD139"), std::string("Medium power"));
    EQ(kindOf("PNP", "2N3906"), std::string("Small-signal"));
    EQ(kindOf("NMOS", "IRF540N"), std::string("Power, on a heatsink"));
    EQ(kindOf("NMOS", "2N7000"), std::string("Small-signal"));
    // Nothing is added to them, and a resistor has no models line.
    Component d = comp("D1", "D", "a", "0", 0);
    d.model = "LED-RED";
    CHECK(realParts(d, all).size() == 1 && realParts(d, all)[0].get("rs") == 1e-3);
    w.clear();
    (void)readRealKinds("[R: x]\nmodels = A*\n[D: y]\nmodels = LED*\namps = 0.02\n", w);
    CHECK(w.size() == 1);
}
