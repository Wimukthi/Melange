// tests/test_parts.cpp - the part library that comes with Melange (the files of lib): every part reads and runs, and one
// of each kind does what its datasheet says.
#include <algorithm>
#include <cmath>
#include <set>
#include <tuple>
#include "../src/core/analysis.h"
#include "../src/core/library.h"
#include "../src/core/spice.h"
#include "check.h"
using namespace ohm;
namespace {
Component part(const std::string& id, const char* type, std::vector<std::string> nodes) { Component c; c.id = id; c.type = type; c.nodes = std::move(nodes); return c; }
/// A circuit put together in words: each call adds one part.
struct Rig {
    Circuit c;
    Component& add(const std::string& id, const char* type, std::vector<std::string> n) { c.components.push_back(part(id, type, std::move(n))); return c.components.back(); }
    void v(const std::string& id, const char* a, double volts, const char* b = "0") { add(id, "V", { a, b }).set("offset", volts); }
    void r(const std::string& id, const char* a, const char* b, double ohms) { add(id, "R", { a, b }).set("value", ohms); }
    void cap(const std::string& id, const char* a, const char* b, double f) { add(id, "C", { a, b }).set("value", f); }
    void x(const std::string& name, std::vector<std::string> n) {
        const Subcircuit* s = standardLibrary().subckt(name);
        if (s == nullptr) { CHECK_MSG(false, "no " + name); return; }
        if (n.size() != s->pins.size()) { CHECK_MSG(false, name + " has other pins"); return; }
        c.subckts.push_back(*s);
        add("X" + std::to_string(c.components.size()), "X", std::move(n)).subckt = s->name;
    }
    void model(const std::string& id, const std::string& name, std::vector<std::string> n) {
        const LibraryModel* m = standardLibrary().model(name);
        if (m == nullptr) { CHECK_MSG(false, "no " + name); return; }
        Component q = part(id, m->type.c_str(), std::move(n));
        applyModel(q, *m);
        c.components.push_back(q);
    }
    void set(const std::string& id, double volts) { for (auto& k : c.components) if (k.id == id) k.set("offset", volts); }
    double dc(const char* node) { return solveDC(c).voltages.at(node); }
    std::vector<std::pair<double, double>> tran(const char* node, double stop, double step) {
        Analysis a; a.type = Analysis::Type::Tran; a.tstop = stop; a.tstep = step; a.uic = true;
        const Dataset d = run(c, a);
        std::vector<std::pair<double, double>> out;
        if (const Signal* s = d.find(std::string("V(") + node + ")")) for (size_t k = 0; k < s->re.size(); ++k) out.emplace_back(d.x[k], s->re[k]);
        return out;
    }
};
}  // namespace

TEST(parts_all) {   // every one reads, has a description, and runs on resistors
    const Library& lib = standardLibrary();
    for (const std::string& w : lib.warnings) CHECK_MSG(false, w);
    CHECK_MSG(lib.models.size() > 400 && lib.subckts.size() > 250, std::to_string(lib.models.size()) + " models, " + std::to_string(lib.subckts.size()) + " subcircuits");
    std::set<std::string> names;
    for (const auto& m : lib.models) { std::string n; for (char ch : m.name) n += (char) std::tolower((unsigned char) ch); CHECK_MSG(names.insert(n).second, m.name + " twice"); CHECK_MSG(!lib.note(m.name).empty(), m.name); }
    for (const auto& s : lib.subckts) {
        CHECK_MSG(names.insert(s.name).second, s.name + " twice");
        CHECK_MSG(!lib.note(s.name).empty(), s.name);
        Rig g;
        std::vector<std::string> n;
        for (size_t k = 0; k < s.pins.size(); ++k) {
            n.push_back("p" + std::to_string(k));
            g.v("V" + std::to_string(k), ("s" + std::to_string(k)).c_str(), s.pins[k] == "vss" || s.pins[k] == "vee" || s.pins[k] == "com" || s.pins[k] == "0" ? 0 : 1.5 * static_cast<double>(k));
            g.r("R" + std::to_string(k), ("s" + std::to_string(k)).c_str(), n.back().c_str(), 10e3);
        }
        g.x(s.name, n);
        try { const Solution sol = solveDC(g.c); for (const auto& [k, v] : sol.voltages) CHECK_MSG(std::isfinite(v), s.name + " " + k); }
        catch (const std::exception& e) { CHECK_MSG(false, s.name + ": " + e.what()); }
    }
}
TEST(parts_models) {
    for (const auto& m : standardLibrary().models) {
        if (m.type == "D" && m.params.count("bv") && m.params.at("bv") > 0 && standardLibrary().note(m.name).rfind("Zener", 0) == 0) {   // what its description says, at its current
            double volts = std::atof(standardLibrary().note(m.name).c_str() + 13);
            Rig g; g.add("I1", "I", { "0", "k" }).set("offset", m.params.at("ibv")); g.model("D1", m.name, { "0", "k" });
            CHECK_MSG(std::fabs(g.dc("k") / volts - 1) < 0.02, m.name + ": " + std::to_string(g.dc("k")));
        }
        if (m.name.rfind("LED-", 0) == 0 && m.name.size() < 12 && m.name != "LED-LOW" && m.name.find('W') == std::string::npos) {
            Rig g; g.add("I1", "I", { "0", "a" }).set("offset", 0.02); g.model("D1", m.name, { "a", "0" });
            const std::string& t = standardLibrary().note(m.name);
            NEAR(g.dc("a"), std::atof(t.c_str() + t.rfind(", ") + 2), 0.02);
        }
        if (m.type == "NPN" || m.type == "PNP") {   // at 1 mA: gain and base voltage of a transistor
            const double s = m.type == "PNP" ? -1 : 1; Rig g; g.v("V1", "c", 5 * s); g.r("R1", "b", "c", 4.3e5 ); g.model("Q1", m.name, { "c", "b", "0" });
            const double vb = g.dc("b") * s, i = -solveDC(g.c).currents.at("V1") * s * 1e3;
            CHECK_MSG(vb > 0.35 && vb < 0.8 && i > 0.1 && i < 10, m.name + ": " + std::to_string(vb) + " V, " + std::to_string(i) + " mA");
        }
        const std::string& t = standardLibrary().note(m.name);
        const size_t ohm = t.find(" mohm");
        if ((m.type == "NVDMOS" || m.type == "PVDMOS") && ohm != std::string::npos) {   // fully on, 0.1 A
            const double s = m.type == "PVDMOS" ? -1 : 1, g0 = t.find("logic") != std::string::npos ? 4.5 : m.name == "C2M0080120D" ? 20 : 10;
            Rig g; g.v("V1", "g", g0 * s); g.add("I1", "I", { "0", "d" }).set("offset", 0.1 * s); g.model("M1", m.name, { "d", "g", "0" });
            const double said = std::atof(t.substr(t.rfind(' ', ohm - 1)).c_str()), got = g.dc("d") * s / 0.1 * 1e3;
            CHECK_MSG(got > said * 0.5 && got < said * 1.5, m.name + ": " + std::to_string(got));
        }
        if (m.type == "NJFET" || m.type == "PJFET") { const double s = m.type == "PJFET" ? -1 : 1; Rig g; g.v("V1", "d", 10 * s); g.model("J1", m.name, { "d", "0", "0" }); const double i = std::fabs(solveDC(g.c).currents.at("V1")) * 1e3; CHECK_MSG(i > 0.3 && i < 200, m.name + std::to_string(i)); }
    }
}
TEST(parts_regulators) {
    for (const auto& [n, v, in] : { std::tuple{ "LM7805", 5.0, 9.0 }, { "LM7812", 12.0, 18.0 }, { "AMS1117-3.3", 3.3, 5.0 }, { "REF5025", 2.5, 5.0 } }) { Rig g; g.v("V1", "i", in); g.r("RL", "o", "0", 1e3); g.x(n, { "i", "0", "o" }); NEAR(g.dc("o"), v, 0.02); }
    { Rig g; g.v("V1", "i", -18); g.r("RL", "o", "0", 100); g.x("LM7912", { "0", "i", "o" }); NEAR(g.dc("o"), -12, 0.05); NEAR(solveDC(g.c).currents.at("V1"), 0.123, 0.002); }
    { Rig g; g.v("V1", "i", 9); g.r("RL", "o", "0", 10); g.x("LM7805", { "i", "0", "o" }); NEAR(solveDC(g.c).currents.at("V1"), -0.505, 0.01); g.set("V1", 6); NEAR(g.dc("o"), 4.2, 0.1); }
    { Rig g; g.v("V1", "i", 15); g.r("R1", "o", "a", 240); g.r("R2", "a", "0", 1.2e3); g.r("RL", "o", "0", 100); g.x("LM317", { "i", "a", "o" }); NEAR(g.dc("o"), 7.56, 0.05); g.set("V1", 0); NEAR(g.dc("o"), 0, 0.1); }
    { Rig g; g.v("V1", "i", -15); g.r("R1", "o", "a", 240); g.r("R2", "a", "0", 1.2e3); g.x("LM337", { "i", "a", "o" }); NEAR(g.dc("o"), -7.56, 0.05); }
    { Rig g; g.v("V1", "i", 12); g.r("R0", "i", "k", 470); g.r("R1", "k", "r", 10e3); g.r("R2", "r", "0", 10e3); g.x("TL431", { "r", "0", "k" }); NEAR(g.dc("k"), 5, 0.1); }
}
TEST(parts_regulators_start) {   // from no voltage at all into an empty capacitor, and into a short: the current limit holds
    for (const auto& [n, v, limit] : { std::tuple{ "LM7805", 5.0, 1.5 }, { "LM317L", 1.25, 0.2 }, { "78L05", 5.0, 0.15 } }) {
        const std::string name = n;
        const std::vector<std::string> pins = name == "LM317L" ? std::vector<std::string>{ "i", "a", "o" } : std::vector<std::string>{ "i", "0", "o" };
        Rig g; g.v("V1", "i", 15); g.x(name, pins); g.cap("C1", "o", "0", 22e-6); g.r("RL", "o", "0", 1e3);
        if (name == "LM317L") g.r("Ra", "a", "0", 1);
        const auto w = g.tran("o", 5e-3, 1e-6);
        CHECK_MSG(!w.empty() && w.back().second > 0.97 * v, name);
        for (const auto& [t, o] : w) if (t > 2e-6 && t < 11e-6) CHECK_MSG(o < 2.5 * limit * t / 22e-6 + 0.02, name + " starts with too much current");
        Rig s; s.v("V1", "i", 15); s.x(name, pins); s.r("RL", "o", "0", 1e-3);
        if (name == "LM317L") s.r("Ra", "a", "0", 1);
        const double i = -solveDC(s.c).currents.at("V1");
        CHECK_MSG(i > limit && i < 1.4 * limit + 0.2, name + " shorted: " + std::to_string(i));
    }
}

TEST(parts_corners) {   // a source with sharp corners: Newton's full steps jump between 0 and 250 A for ever
    const Circuit c = readSpice("t\nV1 i 0 15\nBo x 0 V={max(min(5+0.0005*(v(i)-10),v(i)-1.8)-20*max(i(Vs)-1.5,0),0)}\nVs x y 0\nRo y o 0.02\nC1 o 0 22u\nRL o 0 1k\n.end\n").circuit;
    Simulator s(c, 1e-6);
    for (int k = 0; k < 500; ++k) s.step();
    NEAR(s.voltage("o"), 5.0, 0.02);
}

TEST(parts_unpowered) {   // a supply pin that nothing feeds stays near 0: the part's own current does not drag it away
    Rig g; g.v("V1", "i", 1); g.x("NE5532", { "i", "o", "vcc", "vee", "o" }); g.r("R1", "vcc", "0", 1e9); g.r("R2", "vee", "0", 1e9); g.r("RL", "o", "0", 1e4);
    CHECK(std::fabs(g.dc("vcc")) < 20);
    CHECK(std::fabs(g.dc("vee")) < 20);
}

TEST(parts_logic) {
    for (const auto& [n, truth] : { std::pair{ "74HC00", 0b0111 }, { "74HC02", 0b0001 }, { "74HC08", 0b1000 }, { "74HC32", 0b1110 }, { "74HC86", 0b0110 }, { "CD4093", 0b0111 }, { "CD4077", 0b1001 } })
        for (int k = 0; k < 4; ++k) { Rig g; g.v("V1", "vdd", 5); g.v("VA", "a", k & 1 ? 5 : 0); g.v("VB", "b", k & 2 ? 5 : 0); g.x(n, { "a", "b", "q", "vdd", "0" }); g.r("R1", "q", "0", 1e5); NEAR(g.dc("q"), (truth >> k) & 1 ? 5 : 0, 0.1); }
    for (const char* n : { "NE555", "TLC555" }) {   // astable: 1.44 / (3k 10n) = 48 kHz
        Rig g; g.v("V1", "vcc", 9); g.r("R1", "vcc", "dis", 1e3); g.r("R2", "dis", "t", 1e3); g.cap("C1", "t", "0", 10e-9); g.x(n, { "0", "t", "q", "vcc", "c", "t", "dis", "vcc" }); g.r("R3", "q", "0", 1e4);
        const auto w = g.tran("q", 200e-6, 100e-9); double first = 0, last = 0; int rises = 0;
        for (size_t k = 1; k < w.size(); ++k) if (w[k - 1].second < 4 && w[k].second >= 4 && w[k].first > 20e-6) { if (rises++ == 0) first = w[k].first; last = w[k].first; }
        CHECK_MSG(rises > 4, n); if (rises > 1) NEAR((rises - 1) / (last - first), 48e3, 4e3);
    }
    {   // a D flip-flop that divides by two
        Rig g; g.v("V1", "vdd", 5); g.v("VC", "clk", 0); for (auto& k : g.c.components) if (k.id == "VC") k.setWave({ Wave::Type::Square, 2.5, 2.5, 1e6, 0, 0.5 });
        g.x("74HC74", { "qn", "clk", "vdd", "vdd", "q", "qn", "vdd", "0" }); g.r("R1", "q", "0", 1e5);
        const auto w = g.tran("q", 8e-6, 5e-9); int rises = 0;
        for (size_t k = 1; k < w.size(); ++k) rises += w[k - 1].second < 2.5 && w[k].second >= 2.5;
        CHECK_MSG(rises >= 3 && rises <= 4, std::to_string(rises));
    }
}
TEST(parts_tubes) {   // the operating points of the data sheets
    { Rig g; g.v("VP", "p", 250); g.v("VG", "g", -2); g.x("12AX7", { "p", "g", "0" }); NEAR(-solveDC(g.c).currents.at("VP") * 1e3, 1.2, 0.35); }
    { Rig g; g.v("VP", "p", 250); g.v("VG", "g", -8.5); g.x("12AU7", { "p", "g", "0" }); NEAR(-solveDC(g.c).currents.at("VP") * 1e3, 10.5, 2.5); }
    { Rig g; g.v("VP", "p", 250); g.v("VG", "g", -8); g.x("6SN7", { "p", "g", "0" }); NEAR(-solveDC(g.c).currents.at("VP") * 1e3, 9, 2); }
    { Rig g; g.v("VP", "p", 300); g.v("VG", "g", -61); g.x("300B", { "p", "g", "0" }); NEAR(-solveDC(g.c).currents.at("VP") * 1e3, 62, 15); }
    { Rig g; g.v("VP", "p", 250); g.v("VG", "g", -14); g.v("VS", "s", 250); g.x("6L6GC", { "p", "s", "g", "0" }); NEAR(-solveDC(g.c).currents.at("VP") * 1e3, 72, 18); }
    { Rig g; g.v("VP", "p", 250); g.v("VG", "g", -13.5); g.v("VS", "s", 250); g.x("EL34", { "p", "s", "g", "0" }); NEAR(-solveDC(g.c).currents.at("VP") * 1e3, 100, 30); }
    { Rig g; g.v("VP", "p", 250); g.v("VG", "g", -12.5); g.v("VS", "s", 250); g.x("6V6GT", { "p", "s", "g", "0" }); NEAR(-solveDC(g.c).currents.at("VP") * 1e3, 45, 15); }
}
TEST(parts_others) {
    { Rig g; g.v("V1", "i", 5); g.r("R1", "i", "a", 380); g.v("V2", "vc", 5); g.r("R2", "vc", "c", 200); g.x("PC817", { "a", "0", "0", "c" }); const double vc = g.dc("c"); NEAR((5 - vc) / 200, 0.015, 0.002); }
    for (const auto& [volts, on] : { std::pair{ 24.0, true }, { 20.0, true }, { 6.0, false } }) {   // the relay of any coil: 24 V, 1600 ohm
        for (const int poles : { 1, 2, 4 }) {
            Rig g;
            g.v("V1", "i", volts);
            g.v("V2", "s", 10);
            std::vector<std::string> n{ "i", "0" };
            for (int k = 1; k <= poles; ++k) {
                const std::string at = std::to_string(k);
                n.insert(n.end(), { "s", "n" + at, "c" + at });
                g.r("RN" + at, ("n" + at).c_str(), "0", 100);
                g.r("RC" + at, ("c" + at).c_str(), "0", 100);
            }
            g.x(poles == 1 ? "RELAY" : "RELAY-" + std::to_string(poles) + "P", n);
            g.c.components.back().set("v", 24).set("r", 1600);
            const Solution s = solveDC(g.c);
            NEAR(s.currents.at("V1"), -volts / 1600, 1e-5);
            for (int k = 1; k <= poles; ++k) {
                NEAR(s.voltages.at("n" + std::to_string(k)), on ? 10 : 0, 0.1);
                NEAR(s.voltages.at("c" + std::to_string(k)), on ? 0 : 10, 0.1);
            }
        }
    }
    {   // regulators of any voltage: regulating, in dropout, at the current limit; and a negative one
        Rig g;
        g.v("V1", "i", 9);
        g.r("RL", "o", "0", 100);
        g.x("LDO", { "i", "0", "o" });
        g.c.components.back().set("vo", 5).set("imax", 0.5);
        NEAR(g.dc("o"), 5, 0.02);
        g.set("V1", 4);
        NEAR(g.dc("o"), 3.7, 0.02);
        g.set("V1", 9);
        g.c.components[1].set("value", 1);
        NEAR(g.dc("o"), 0.8, 0.05);
        Rig n;
        n.v("V1", "i", -15);
        n.r("RL", "o", "0", 100);
        n.x("LDO-NEG", { "0", "i", "o" });
        n.c.components.back().set("vo", 12);
        NEAR(n.dc("o"), -12, 0.02);
        Rig a;   // an adjustable one: 1.25 V from the output to ADJ
        a.v("V1", "i", 12);
        a.r("R1", "o", "a", 240);
        a.r("R2", "a", "0", 720);
        a.x("LDO", { "i", "a", "o" });
        a.c.components.back().set("vo", 1.25).set("iq", 5e-5);
        NEAR(a.dc("o"), 5.036, 0.02);
    }
    { Rig g; g.v("V1", "i", 12); g.v("V2", "s", 10); g.r("R1", "n", "0", 100); g.x("RELAY-12V", { "i", "0", "s", "n", "c" }); g.r("R2", "c", "0", 100); NEAR(g.dc("n"), 10, 0.1); g.set("V1", 1); NEAR(g.dc("n"), 0, 0.1); NEAR(g.dc("c"), 10, 0.1); }
    { Rig g; g.v("V1", "s", 5); g.v("V2", "i", 1); g.r("R1", "o", "0", 1e5); g.r("R2", "s", "o", 1e4); g.v("V3", "r", 2); g.x("LM393", { "i", "r", "s", "0", "o" }); CHECK(g.dc("o") < 0.3); g.set("V2", 2.1); CHECK(g.dc("o") > 4); }
    { Rig g; g.v("V1", "s", 5); g.v("V2", "i", 1); g.r("R1", "a", "b", 1e3); g.v("V3", "m", -5); g.x("INA128", { "i", "0", "a", "b", "s", "m", "0", "o" }); g.set("V2", 0.05); NEAR(g.dc("o"), 0.05 * 51, 0.02); }
    { Rig g; g.v("V1", "p", 15); g.v("V2", "m", -15); g.v("VX", "x", 4); g.v("VY", "y", -5); g.x("AD633", { "x", "0", "y", "0", "m", "0", "w", "p" }); NEAR(g.dc("w"), -2, 0.01); }
    { Rig g; g.v("V1", "i", 12); g.x("LAMP-12V-5W", { "i", "0" }); NEAR(-solveDC(g.c).currents.at("V1"), 5 / 12.0, 0.02); }
    { Rig g; g.add("I1", "I", { "0", "a" }).set("offset", 1e-3); g.x("NTC-10K", { "a", "0" }); NEAR(g.dc("a"), 10, 0.01); }
    { Rig g; g.add("I1", "I", { "0", "a" }).set("offset", 1e-3); g.x("PT100", { "a", "0" }); NEAR(g.dc("a"), 0.10973, 1e-4); }
    { Rig g; g.add("I1", "I", { "0", "a" }).set("offset", 1e-3); g.x("LDR", { "a", "0" }); NEAR(g.dc("a"), 10, 0.01); }
    { Rig g; g.v("V1", "i", 10); g.x("POT", { "i", "w", "0" }); NEAR(g.dc("w"), 5, 0.01); }
    { Rig g; g.v("V1", "i", 12); g.r("R1", "i", "a", 24); g.v("VG", "gs", 0); g.r("RG", "gs", "g", 1e3); g.x("C106", { "a", "g", "0" }); CHECK(g.dc("a") > 11); g.set("VG", 5); CHECK(g.dc("a") < 1.6); }
    for (const double sign : { 1.0, -1.0 }) for (const double gate : { 0.0, 12.0, -12.0 }) { Rig g; g.v("V1", "i", 24 * sign); g.r("R1", "i", "a", 24); g.v("VG", "gs", gate); g.r("RG", "gs", "g", 120); g.x("BT136", { "a", "g", "0" }); CHECK_MSG(gate == 0 ? std::fabs(g.dc("a")) > 22 : std::fabs(g.dc("a")) < 2.5, "triac " + std::to_string(sign) + " " + std::to_string(gate) + " " + std::to_string(g.dc("a"))); }
    { Rig g; g.v("V1", "i", 20); g.r("R1", "i", "a", 1e3); g.x("DB3", { "a", "0" }); CHECK(g.dc("a") > 19); g.set("V1", -60); CHECK(std::fabs(g.dc("a")) < 5); g.set("V1", 60); CHECK(std::fabs(g.dc("a")) < 5); }
}
TEST(parts_power_mosfets) {   // every one switches a resistor on and off through its gate
    for (const auto& m : standardLibrary().models) {
        if (m.type != "NVDMOS" && m.type != "PVDMOS") continue;
        const double s = m.type == "PVDMOS" ? -1 : 1, v = 12, r = standardLibrary().note(m.name).find("power") != std::string::npos ? 12 : 1200;
        Rig g; g.v("V1", "vdd", v * s); g.r("RL", "vdd", "d", r); g.v("VG", "in", 0); g.r("RG", "in", "g", 47); g.model("M1", m.name, { "d", "g", "0" });
        Wave w; w.type = Wave::Type::Pulse; w.v1 = 0; w.v2 = 10 * s; w.td = 20e-6; w.tr = w.tf = 50e-9; w.pw = 20e-6; w.per = 200e-6; g.c.components[2].setWave(w);
        try {
            const auto y = g.tran("d", 80e-6, 50e-9);
            const double off = y[380].second * s, on = y[780].second * s, again = y.back().second * s;
            CHECK_MSG(y.size() > 1000 && off > v * 0.97 && on < v * 0.15 && again > v * 0.97, m.name + ": " + std::to_string(off) + " " + std::to_string(on) + " " + std::to_string(again));
        } catch (const std::exception& e) { CHECK_MSG(false, m.name + ": " + e.what()); }
    }
    // an inductor switched off without a diode: the MOSFET's breakdown holds the drain
    Rig g; g.v("V1", "vdd", 12); g.add("L1", "L", { "vdd", "d" }).set("value", 100e-6); g.v("VG", "g", 0); g.model("M1", "IRF540N", { "d", "g", "0" });
    Wave w; w.type = Wave::Type::Pulse; w.v2 = 10; w.td = 1e-6; w.tr = w.tf = 50e-9; w.pw = 20e-6; w.per = 100e-6; g.c.components[2].setWave(w);
    double top = 0; for (const auto& [t, y] : g.tran("d", 40e-6, 20e-9)) top = std::max(top, y);
    NEAR(top, 111, 2);
}
/// The LM3886 in the typical application of its data sheet: gain 21 (26 dB), +-28 V, the mute resistor to V-.
Rig amp3886(double load, double muteR = 47e3, double supply = 28) {
    Rig g;
    g.v("VP", "p", supply); g.v("VN", "n", -supply); g.v("VI", "in", 0);
    g.r("RI", "in", "a", 1e3); g.r("RG", "fb", "0", 1e3); g.r("RF", "o", "fb", 20e3); g.r("RL", "o", "0", load); g.r("RM", "m", "n", muteR);
    g.x("LM3886", { "p", "n", "0", "m", "fb", "a", "o" });
    return g;
}
TEST(parts_lm3886) {   // the figures of its data sheet, SNAS091C page 4
    Rig g = amp3886(1e6);
    g.set("VI", 0.1);
    CHECK_MSG(std::fabs(g.dc("o") - 2.1) < 0.01, "gain " + std::to_string(g.dc("o")));
    CHECK_MSG(std::fabs(solveDC(g.c).currents.at("VP") + 0.05) < 0.002, "50 mA quiescent: " + std::to_string(solveDC(g.c).currents.at("VP")));
    // Dropout at 100 mA: 1.6 V to V+, 2.5 V to V-
    g = amp3886(260); g.set("VI", 2);
    CHECK_MSG(std::fabs(28 - g.dc("o") - 1.6) < 0.1, "up " + std::to_string(g.dc("o")));
    g.set("VI", -2);
    CHECK_MSG(std::fabs(g.dc("o") + 28 - 2.5) < 0.1, "down " + std::to_string(g.dc("o")));
    // Continuous power just below clipping: 68 W in 4 ohm, 38 W in 8 ohm
    for (const auto& [load, watts] : { std::pair{ 4.0, 68.0 }, { 8.0, 38.0 } }) {
        g = amp3886(load); g.set("VI", -2);
        const double v = g.dc("o");
        CHECK_MSG(std::fabs(v * v / 2 / load / watts - 1) < 0.05, std::to_string(load) + " ohm: " + std::to_string(v * v / 2 / load) + " W");
    }
    // Output current limit 11.5 A into a short, at +-20 V
    g = amp3886(0.01, 33e3, 20); g.set("VI", 1);
    CHECK_MSG(std::fabs(g.dc("o") / 0.01 - 11.5) < 0.6, "limit " + std::to_string(g.dc("o") / 0.01));
    // Muted with pin 8 open; on again with (28 - 2.6) V / 0.5 mA; too little supply switches it off
    g = amp3886(8, 1e9); g.set("VI", 0.5);
    CHECK_MSG(std::fabs(g.dc("o")) < 0.01, "muted " + std::to_string(g.dc("o")));
    g = amp3886(8, 50.8e3); g.set("VI", 0.5);
    CHECK_MSG(std::fabs(g.dc("o") - 10.5) < 0.1, "on " + std::to_string(g.dc("o")));
    g = amp3886(8, 1e3, 6); g.set("VI", 0.1);
    CHECK_MSG(std::fabs(g.dc("o")) < 0.01, "12 V " + std::to_string(g.dc("o")));
    // Slew rate 19 V/us, and it settles: stable at a gain of 21
    g = amp3886(8); g.set("VI", 1.1);
    const auto s = g.tran("o", 8e-6, 5e-9);
    double t4 = 0, t14 = 0, peak = 0;
    for (const auto& [t, v] : s) { if (t4 == 0 && v > 1) t4 = t; if (t14 == 0 && v > 6) t14 = t; peak = std::max(peak, v); }
    CHECK_MSG(t14 > t4 && std::fabs(5 / (t14 - t4) / 19e6 - 1) < 0.1, "slew " + std::to_string(5 / (t14 - t4) / 1e6));
    CHECK_MSG(!s.empty() && std::fabs(s.back().second - 23.1) < 0.1 && peak < 25.5, "settles " + std::to_string(s.empty() ? 0 : s.back().second) + ", peak " + std::to_string(peak));
    // Bandwidth: 8 MHz / 21 = 380 kHz, and somewhat more for the second poles
    Analysis a; a.type = Analysis::Type::AC; a.source = "VI"; a.sweep = { Sweep::Scale::Decade, 1e3, 1e7, 40 };
    g = amp3886(1e6);
    const Dataset d = run(g.c, a);
    const Signal* o = d.find("V(o)");
    double f3 = 0;
    if (o != nullptr) for (size_t k = 0; k < o->re.size() && f3 == 0; ++k) if (std::hypot(o->re[k], o->im[k]) < 21 * 0.7071) f3 = d.x[k];
    CHECK_MSG(f3 > 300e3 && f3 < 600e3, "bandwidth " + std::to_string(f3));
}
