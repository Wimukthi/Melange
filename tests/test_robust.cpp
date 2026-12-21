// Harder circuits, expected values from formulas.  Read-only.
#include <cmath>
#include "../src/core/circuit.h"
#include "check.h"
using namespace ohm;
static const double VT = 0.0258649;
static Component two(const char* id, const char* type, const std::string& a, const std::string& b, double v = 1000) {
    Component c; c.id = id; c.type = type; c.nodes = {a, b}; const std::string t = type;
    if (t == "V" || t == "I") c.set("offset", v); else if (t == "R" || t == "C" || t == "L") c.set("value", v); return c; }
static Component three(const char* id, const char* type, const char* a, const char* b, const char* d) { Component c; c.id = id; c.type = type; c.nodes = {a, b, d}; return c; }

TEST(hard_values) {
    struct { const char* t; double v; } ok[] = {{"1F", 1}, {"1mF", 1e-3}, {"100mF", 0.1}, {"2MHz", 2e6}, {"5mA", 5e-3}, {"10nF", 1e-8}, {"4m7", 4.7e-3}, {"1K", 1e3}, {"2k2 Ohm", 2200}, {"1.5e-3", 1.5e-3}, {"4n7F", 4.7e-9}, {"+5", 5}, {".5", 0.5}, {"3H", 3}};
    for (auto& o : ok) { double v = -1; CHECK_MSG(parseValue(o.t, v), o.t); NEAR(v, o.v, std::abs(o.v) * 1e-9); }
    for (const char* t : {"4.7k7", "0x10", "1e999", "-", "."}) { double v = 42; CHECK_MSG(!parseValue(t, v), t); }
    for (double v : {1.0, 4.7e-12, 3.3e-9, 2.2e-6, 0.047, 820.0, 5.6e3, 1e6, 1.8e9}) { double r = 0; CHECK(parseValue(formatValue(v), r)); NEAR(r, v, v * 1e-9); }
}
TEST(hard_bias) {
    auto s = solveDC({{two("V1", "V", "vcc", "0", 12), two("R1", "R", "vcc", "b", 47e3), two("R2", "R", "b", "0", 10e3), two("RC", "R", "vcc", "c", 4700), two("RE", "R", "e", "0", 1000), three("Q1", "NPN", "c", "b", "e")}});
    const double ic = s.currents["Q1"], vbe = s.voltages["b"] - s.voltages["e"]; NEAR(vbe, VT * std::log(ic / 1e-14), 1e-4); NEAR(s.voltages["c"], 12 - 4700 * ic, 1e-4); NEAR(ic, 1.32e-3, 0.02e-3);
    s = solveDC({{two("V1", "V", "vcc", "0", 12), two("R1", "R", "vcc", "b", 10e3), three("Q1", "NPN", "b", "b", "0"), three("Q2", "NPN", "o", "b", "0"), two("RL", "R", "vcc", "o", 1000)}});
    NEAR(s.currents["Q2"] / s.currents["R1"], 100.0 / 102.0, 1e-4);                                           // current mirror
}
TEST(hard_diode_chain) {
    std::vector<Component> c{two("V1", "V", "n0", "0", 20), two("R1", "R", "n0", "n1", 1000)};
    for (int i = 1; i <= 20; ++i) { Component d = two("D", "D", "n" + std::to_string(i), i == 20 ? "0" : "n" + std::to_string(i + 1)); d.id += std::to_string(i); c.push_back(d); }
    auto s = solveDC({c}); const double i = s.currents["R1"]; NEAR(s.voltages["n1"], 20 * VT * std::log(i / 1e-14 + 1), 1e-3); CHECK(i > 5e-3 && i < 7e-3);
}
TEST(hard_flip_flop) {                                                                                         // two stable states: any valid answer, but an answer
    auto s = solveDC({{two("V1", "V", "vcc", "0", 5), two("RA", "R", "vcc", "c1", 1000), two("RB", "R", "vcc", "c2", 1100), two("R1", "R", "c1", "b2", 10e3), two("R2", "R", "c2", "b1", 10e3), three("Q1", "NPN", "c1", "b1", "0"), three("Q2", "NPN", "c2", "b2", "0")}});
    for (const char* n : {"c1", "c2", "b1", "b2"}) CHECK(s.voltages[n] > -0.1 && s.voltages[n] < 5.1);
}
TEST(hard_relaxation_oscillator) {                                                                             // op-amp with positive feedback, period 2 R C ln 3
    for (double dt : {1e-6, 1e-7, 1.3e-8}) {
        Component c = two("C1", "C", "m", "0", 10e-9); c.set("ic", 1);
        Simulator s({{c, two("R1", "R", "o", "m", 10e3), two("R2", "R", "o", "p", 10e3), two("R3", "R", "p", "0", 10e3), three("U1", "OpAmp", "o", "p", "m")}}, dt);
        double last = -15, first = 0, end = 0; int rises = 0; const int N = (int) (3e-3 / dt);
        for (int i = 0; i < N; ++i) { s.step(); const double v = s.voltage("o"); if (last < 0 && v >= 0) { if (!rises) first = s.time(); end = s.time(); ++rises; } last = v; }
        CHECK(rises >= 10); if (rises > 1) NEAR((end - first) / (rises - 1), 2.19722e-4, 2.19722e-4 * 0.02 + 4 * dt);
    }
}
TEST(hard_buck) {                                                                                              // switch node with an inductor, diode and fast edges
    Component vg = two("VG", "V", "g", "x", 5); vg.setWave({Wave::Type::Square, 5, 5, 100e3, 0, 0.5});
    Simulator s({{two("V1", "V", "in", "0", 12), vg, three("M1", "NMOS", "in", "g", "x"), two("D1", "D", "0", "x"), two("L1", "L", "x", "o", 100e-6), two("C1", "C", "o", "0", 10e-6), two("RL", "R", "o", "0", 10)}}, 5e-8);
    double mean = 0; for (int i = 0; i < 60000; ++i) { s.step(); if (i >= 40000) mean += s.voltage("o") / 20000; } CHECK_MSG(mean > 4.5 && mean < 6.2, std::to_string(mean));
}
TEST(hard_long_run_keeps_phase) {
    Component v = two("V1", "V", "a", "0", 0); v.setWave({Wave::Type::Sine, 0, 1, 50e3, 0, 0.5}); Simulator s({{v, two("R1", "R", "a", "0", 50)}}, 1e-7);
    for (int i = 0; i < 3000000; ++i) s.step(); for (int i = 0; i < 50; ++i) s.step(); NEAR(s.voltage("a"), v.wave().at(s.time()), 1e-9);
}
TEST(hard_bad_numbers) {
    Component m = three("M1", "NMOS", "d", "g", "0"); m.set("vth", NAN); THROWS(solveDC({{two("V1", "V", "d", "0", 5), two("V2", "V", "g", "0", 5), m}}));
    Component u = three("U1", "OpAmp", "o", "p", "o"); u.set("vmin", 5).set("vmax", -5); THROWS(solveDC({{two("V1", "V", "p", "0", 1), u}}));
    Component c = two("C1", "C", "a", "0", 1e-6); c.set("ic", INFINITY); THROWS(Simulator({{c, two("R1", "R", "a", "0", 50)}}, 1e-6));
}
TEST(hard_astable) {                                                                                           // both transistors flip within one step; period about 2 * 0.69 * RB * C
    for (double dt : {2e-6, 5e-7, 1e-7}) for (double rc : {1000.0, 2200.0}) {
        Component c1 = two("C1", "C", "c1", "b2", 100e-9), c2 = two("C2", "C", "c2", "b1", 100e-9); c1.set("ic", 1);
        Simulator s({{two("V1", "V", "vcc", "0", 9), two("R1", "R", "vcc", "c1", rc), two("R2", "R", "vcc", "c2", rc), two("R3", "R", "vcc", "b1", 47e3), two("R4", "R", "vcc", "b2", 47e3), c1, c2, three("Q1", "NPN", "c1", "b1", "0"), three("Q2", "NPN", "c2", "b2", "0")}}, dt);
        double last = 0, first = 0, end = 0; int rises = 0; const int N = (int) (60e-3 / dt); bool high = false;
        for (int i = 0; i < N; ++i) { s.step(); last = s.voltage("c1"); if (!high && last > 6) { high = true; if (s.time() > 15e-3) { if (!rises) first = s.time(); end = s.time(); ++rises; } } else if (high && last < 1) high = false; }
        CHECK_MSG(rises >= 5, std::to_string(rises) + " periods at dt " + std::to_string(dt * 1e6) + " us"); if (rises > 1) NEAR((end - first) / (rises - 1), 6.5e-3, 0.7e-3);
    }
}
TEST(hard_diode_breakdown_near_its_least_current) {   // a Schottky whose IBV is just above IS BV / (N VT): forward, and IBV at BV
    for (double over : { 1.0001, 1.01, 1.1, 2.0, 1e3 }) {
        Component d = two("D1", "D", "a", "0", 0); d.set("is", 1.4e-5).set("n", 1.18).set("bv", 40).set("ibv", over * 1.4e-5 * 40 / (1.18 * 0.0258649));
        const double f = solveDC({{two("I1", "I", "0", "a", 1), d}}).voltages.at("a"); CHECK_MSG(f > 0.3 && f < 0.4, std::to_string(f));
        const double i = d.get("ibv"), r = solveDC({{two("I1", "I", "a", "0", i), d}}).voltages.at("a"); CHECK_MSG(std::fabs(r + 40) < 0.25, std::to_string(over) + ": " + std::to_string(r));
    }
}
