// tests/test_spice_write.cpp - writeSpice (spice.h): every example and a circuit of every part type are written, read
// back and simulated against the original.  With MELANGE_EXPORT_DIR set, the examples' decks are written there.
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include "check.h"
#include "../src/core/analysis.h"
#include "../src/core/library.h"
#include "../src/core/schematic.h"
#include "../src/core/spice.h"

using namespace ohm;

namespace {

Analysis tran(double tstep, double tstop) {
    Analysis a;
    a.type = Analysis::Type::Tran;
    a.tstep = tstep;
    a.tstop = tstop;
    a.uic = true;
    return a;
}

/// The two circuits give the same node voltages; `nodes` maps the original's node names to the deck's (lower case).
/// `tolerance`: of the largest value.  A free-running oscillator gets more: two equally good formulations of its parts
/// (an op-amp as itself or as a B source) drift apart in phase over many cycles.
void sameRun(const Circuit& a, const Circuit& b, const Analysis& an, const std::string& what, double tolerance = 1e-6) {
    Dataset da, db;
    try {
        da = run(a, an);
        db = run(b, an);
    } catch (const CircuitError& e) {
        CHECK_MSG(false, what + ": " + e.what());
        return;
    }
    int compared = 0;
    for (const Signal& s : da.signals) {
        if (s.name.compare(0, 2, "V(") != 0) continue;
        std::string n = s.name.substr(2, s.name.size() - 3);
        for (char& c : n) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        const Signal* t = db.find("V(" + n + ")");
        if (t == nullptr) continue;
        ++compared;
        double worst = 0, scale = 1e-3;
        for (size_t k = 0; k < s.re.size(); ++k) {
            worst = std::max(worst, std::fabs(s.re[k] - t->re[k]));
            scale = std::max(scale, std::fabs(s.re[k]));
        }
        CHECK_MSG(worst <= tolerance * scale + 1e-9, what + " " + s.name + " differs by " + std::to_string(worst));
    }
    CHECK_MSG(compared > 0, what + ": no node to compare");
}

}  // namespace

TEST(spice_write_examples) {   // every example reads back part for part and runs the same
#pragma warning(suppress : 4996)   // getenv: only read, never kept
    const char* dir = std::getenv("MELANGE_EXPORT_DIR");
    for (const Example& e : examples()) {
        const Netlist n = buildNetlist(e.schematic);
        bool logic = false;   // gates have delays and flip-flops a memory that a SPICE deck does not
        for (const Component& c : n.circuit.components) logic = logic || !findType(c.type)->digital.empty();
        if (logic) continue;
        const bool blocks = !e.schematic.subckts.empty();   // a deck is read with what is inside its subcircuits: only the run is the same
        const Analysis an = tran(e.schematic.dt, 10 * e.schematic.secondsPerDiv);
        const std::string deck = writeSpice(n.circuit, { an }, e.name);
        if (dir != nullptr) std::ofstream(std::string(dir) + "/" + e.key + ".cir", std::ios::binary) << deck;
        SpiceDeck back;
        try {
            back = readSpice(deck);
        } catch (const CircuitError& err) {
            CHECK_MSG(false, e.key + ": " + err.what() + "\n" + deck);
            continue;
        }
        CHECK_MSG(blocks || back.circuit.components.size() == n.circuit.components.size(), e.key);
        for (size_t k = 0; !blocks && k < n.circuit.components.size() && k < back.circuit.components.size(); ++k) {
            const Component& a = n.circuit.components[k];
            const Component& b = back.circuit.components[k];
            const std::string want = a.type == "OpAmp" ? "B" : a.type == "Switch" ? "R" : a.type;
            CHECK_MSG(b.type == want, e.key + " " + a.id + ": " + b.type);
            if (b.type != a.type) continue;
            for (const ParamDef& pd : findType(a.type)->params)
                CHECK_MSG(std::fabs(a.get(pd.name) - b.get(pd.name)) <= 1e-12 * std::fabs(a.get(pd.name)), e.key + " " + a.id + "." + pd.name);
        }
        CHECK_MSG(back.analyses.size() == 1 && back.analyses[0].uic && back.analyses[0].tstep == an.tstep, e.key);
        bool driven = false;   // a source that is not DC sets the pace; without one the circuit oscillates by itself
        for (const Component& c : n.circuit.components)
            driven = driven || ((c.type == "V" || c.type == "I") && c.wave().type != Wave::Type::DC);
        driven = driven && e.key != "stereo-fm-radio";   // it has both: microphones, and an oscillator of its own
        sameRun(n.circuit, back.circuit, tran(e.schematic.dt, std::min(an.tstop, 2000 * e.schematic.dt)), e.key, driven ? 1e-6 : 1e-3);
    }
}

TEST(spice_write_every_part) {   // names that SPICE would not take, every type, waves, models, a subcircuit, analyses
    Circuit c;
    c.temp = 50;
    c.subckts = { *standardLibrary().subckt("TL072") };
    auto add = [&](const char* id, const char* type, std::vector<std::string> nodes) -> Component& {
        Component x;
        x.id = id;
        x.type = type;
        x.nodes = std::move(nodes);
        c.components.push_back(x);
        return c.components.back();
    };
    add("Vsq", "V", { "In put", "0" }).setWave({ Wave::Type::Square, 1, 2, 10e3, 0, 0.3 });
    add("Vtri", "V", { "t", "0" }).setWave({ Wave::Type::Triangle, 0.5, 1, 5e3, 100, 0.5 });
    add("Vs", "V", { "s", "0" }).setWave({ Wave::Type::Sine, 0, 1, 2e3, 30, 0.5 });
    add("load", "R", { "In put", "a" }).set("value", 2.2e3).set("tc1", 1e-3);
    add("C1", "C", { "a", "0" }).set("value", 10e-9).set("ic", 0.5);
    add("L1", "L", { "a", "b" }).set("value", 1e-3);
    add("L2", "L", { "c", "0" }).set("value", 4e-3);
    add("K1", "K", {}).set("k", 0.9).refs = { "L1", "L2" };
    add("Rb", "R", { "b", "0" });
    add("Rc", "R", { "c", "0" });
    applyModel(add("D1", "D", { "a", "d" }), *standardLibrary().model("1N4148"));
    add("Rd", "R", { "d", "0" });
    applyModel(add("Q1", "NPN", { "q", "t", "0" }), *standardLibrary().model("2N3904"));
    add("Rq", "R", { "s", "q" });
    add("M1", "NMOS", { "m", "s", "0" }).set("kp", 0.02);
    add("Rm", "R", { "t", "m" });
    add("J1", "NJFET", { "j", "0", "0" });
    add("Rj", "R", { "s", "j" });
    add("E1", "E", { "e", "0", "a", "0" }).set("gain", 2);
    add("Re", "R", { "e", "0" });
    add("F1", "F", { "f", "0" }).set("gain", 3).refs = { "Vs" };
    add("Rf", "R", { "f", "0" });
    add("B1", "B", { "g", "0" }).expr = "v(a)*v(In put)+i(Vs)*10";
    add("Rg", "R", { "g", "0" });
    add("U1", "OpAmp", { "o", "s", "o" });
    add("Ro", "R", { "o", "0" });
    add("S1", "Switch", { "o", "a" }).set("closed", 1);
    add("X1", "X", { "s", "xo", "vp", "vn", "xo" }).subckt = "TL072";
    add("VP", "V", { "vp", "0" }).set("offset", 15);
    add("VN", "V", { "vn", "0" }).set("offset", -15);
    add("Rx", "R", { "xo", "0" });
    Analysis ac;
    ac.type = Analysis::Type::AC;
    ac.source = "Vs";
    ac.sweep = { Sweep::Scale::Decade, 10, 1e5, 5 };
    Analysis dc;
    dc.type = Analysis::Type::DC;
    dc.part = "VP";
    dc.sweep = { Sweep::Scale::Linear, 10, 15, 6 };
    Analysis tr = tran(1e-6, 1e-3);
    tr.gear = true;
    const std::string deck = writeSpice(c, { ac, dc, tr }, "every part");
    const SpiceDeck back = readSpice(deck);
    CHECK(back.circuit.temp == 50 && back.analyses.size() == 3);
    CHECK(back.analyses[0].source == "vs" && back.analyses[0].sweep.points == 5 && back.analyses[1].part == "vp" && back.analyses[2].gear);
    CHECK(deck.find("Rload In_put a") != std::string::npos && deck.find("BU1 o 0 V={max(min(") != std::string::npos);
    const Component* vsq = nullptr;
    const Component* vtri = nullptr;
    for (const Component& x : back.circuit.components) {
        if (x.id == "vsq") vsq = &x;
        if (x.id == "vtri") vtri = &x;
    }
    CHECK(vsq != nullptr && vsq->wave().type == Wave::Type::Square && std::fabs(vsq->wave().duty - 0.3) < 1e-12);
    CHECK(vtri != nullptr && vtri->wave().type == Wave::Type::Triangle && std::fabs(vtri->wave().phaseDeg - 100) < 1e-9);
    tr.gear = false;
    sameRun(c, back.circuit, tran(1e-6, 2e-4), "every part");
    Analysis bad = dc;
    bad.param = "value";
    THROWS(writeSpice(c, { bad }, "t"));
}

TEST(spice_write_program) {   // a microcontroller's program goes along as comments, and comes back as it was
    std::ifstream in(std::string(MELANGE_SOURCE) + "/lib/Microcontrollers.lib", std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    const Library lib = readLibrary(text.str());
    const Subcircuit* chip = lib.subckt("attiny85");
    CHECK(chip != nullptr && !microCode(*chip).empty());
    CHECK(microCode(*chip).rfind("chip ATtiny85", 0) == 0);
    Circuit c;
    c.subckts = { *chip };
    Component x, v;
    x.id = "U1", x.type = "X", x.subckt = chip->name;
    x.expr = "// a; b\n  void setup() { pinMode(0, OUTPUT); }\n\nvoid loop() { digitalWrite(0, HIGH); delayMicroseconds(300); digitalWrite(0, LOW); delayMicroseconds(500); }";
    for (const std::string& p : chip->pins) x.nodes.push_back(p == "gnd" ? "0" : p);
    v.id = "V1", v.type = "V", v.nodes = { "vcc", "0" };
    v.set("offset", 5);
    c.components = { x, v };
    const std::string deck = writeSpice(c, {}, "tiny");
    CHECK(deck.find("*|  void setup()") != std::string::npos);
    sameRun(c, readSpice(deck).circuit, tran(1e-5, 3e-3), "tiny");
    // and from inside a component of one's own
    const std::string own = writeSpiceSubckt(c, "blinker", { { "pb0", "out" }, { "0", "gnd" } }, "");
    Circuit d;
    d.subckts = { makeSubcircuit(own.substr(own.find(".subckt blinker"))) };
    d.subckts[0].text = own;
    for (const Subcircuit& s : readLibrary(own).subckts)
        if (s.name == "blinker") d.subckts[0] = s;
    Component b;
    b.id = "U2", b.type = "X", b.subckt = "blinker", b.nodes = { "pb0", "0" };
    d.components = { b };
    sameRun(c, d, tran(1e-5, 3e-3), "blinker");
}
