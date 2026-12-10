// Acceptance tests of the simulator core, expected values from textbook formulas.  Read-only.
#include <chrono>
#include <cmath>
#include <numbers>
#include "../src/core/circuit.h"
#include "check.h"
using namespace ohm;
static const double PI = std::numbers::pi, VT = 0.0258649;

static Component make(const char* id, const char* type, std::vector<std::string> nodes) { Component c; c.id = id; c.type = type; c.nodes = std::move(nodes); return c; }
static Component R(const char* id, const char* a, const char* b, double v) { return make(id, "R", {a, b}).set("value", v); }
static Component C(const char* id, const char* a, const char* b, double v, double ic = 0) { return make(id, "C", {a, b}).set("value", v).set("ic", ic); }
static Component L(const char* id, const char* a, const char* b, double v, double ic = 0) { return make(id, "L", {a, b}).set("value", v).set("ic", ic); }
static Component V(const char* id, const char* a, const char* b, double dc) { return make(id, "V", {a, b}).set("offset", dc); }
static Component I(const char* id, const char* a, const char* b, double dc) { return make(id, "I", {a, b}).set("offset", dc); }
static Component Sine(const char* id, const char* a, const char* b, double amp, double f) { Wave w; w.type = Wave::Type::Sine; w.amplitude = amp; w.freq = f; return make(id, "V", {a, b}).setWave(w); }
static Component Three(const char* id, const char* type, const char* a, const char* b, const char* d) { return make(id, type, {a, b, d}); }
static Component D(const char* id, const char* a, const char* b) { return make(id, "D", {a, b}); }

TEST(wave_shapes) {
    Wave w; w.type = Wave::Type::Square; w.offset = 1; w.amplitude = 2; w.freq = 100; w.duty = 0.25;
    NEAR(w.at(0.001), 3, 1e-12); NEAR(w.at(0.003), -1, 1e-12); NEAR(w.at(0.011), 3, 1e-12);
    w.type = Wave::Type::Triangle; w.offset = 0; NEAR(w.at(0), 0, 1e-9); NEAR(w.at(0.0025), 2, 1e-9); NEAR(w.at(0.005), 0, 1e-9); NEAR(w.at(0.0075), -2, 1e-9);
    w.type = Wave::Type::Sine; w.phaseDeg = 90; NEAR(w.at(0), 2, 1e-12);
}
TEST(dc_divider_and_signs) {
    auto s = solveDC({{V("V1", "in", "0", 10), R("R1", "in", "out", 1000), R("R2", "out", "0", 3000)}});
    NEAR(s.voltages["out"], 7.5, 1e-6); NEAR(s.currents["R1"], 2.5e-3, 1e-9); NEAR(s.currents["V1"], -2.5e-3, 1e-9);
    Component i = I("I1", "0", "a", 2e-3);                                  // 2 mA pushed into node a
    s = solveDC({{i, R("R1", "a", "0", 1000)}}); NEAR(s.voltages["a"], 2, 1e-6); NEAR(s.currents["I1"], 2e-3, 1e-12);
}
TEST(dc_bridge_and_reactive) {
    auto s = solveDC({{V("V1", "in", "0", 12), L("L1", "in", "x", 1e-3), R("R1", "x", "0", 120), C("C1", "x", "0", 1e-6), R("R2", "x", "y", 1e3), C("C2", "y", "0", 1e-6)}});
    NEAR(s.voltages["x"], 12, 1e-6); NEAR(s.voltages["y"], 12, 1e-3); NEAR(s.currents["L1"], 0.1, 1e-6); NEAR(s.currents["C1"], 0, 1e-9);
}
TEST(dc_diode) {
    auto s = solveDC({{V("V1", "in", "0", 5), R("R1", "in", "d", 1000), D("D1", "d", "0")}});
    const double i = s.currents["D1"], v = s.voltages["d"];
    NEAR(i, (5 - v) / 1000, 1e-8); NEAR(v, VT * std::log(i / 1e-14 + 1), 1e-4); CHECK(v > 0.6 && v < 0.75);
    s = solveDC({{V("V1", "in", "0", -50), R("R1", "in", "d", 1000), D("D1", "d", "0")}}); NEAR(s.voltages["d"], -50, 1e-2);
    s = solveDC({{V("V1", "in", "0", 100), R("R1", "in", "d", 1), D("D1", "d", "0")}}); CHECK(s.voltages["d"] > 0.8 && s.voltages["d"] < 1.1);   // needs junction limiting
}
TEST(dc_transistors) {
    Component ib = I("IB", "0", "b", 10e-6);
    auto s = solveDC({{V("VCC", "vcc", "0", 12), R("RC", "vcc", "c", 5000), ib, Three("Q1", "NPN", "c", "b", "0")}});
    NEAR(s.currents["Q1"], 1e-3, 2e-6); NEAR(s.voltages["c"], 7, 0.02);
    Component ip = I("IB", "b", "0", 10e-6);
    s = solveDC({{V("VCC", "vcc", "0", 12), R("RC", "c", "0", 5000), ip, Three("Q1", "PNP", "c", "b", "vcc")}});
    NEAR(s.currents["Q1"], -1e-3, 2e-6); NEAR(s.voltages["c"], 5, 0.02);
    s = solveDC({{V("VCC", "vcc", "0", 12), V("VG", "g", "0", 3), R("RD", "vcc", "d", 100), Three("M1", "NMOS", "d", "g", "0")}});
    NEAR(s.currents["M1"], 0.05, 1e-5); NEAR(s.voltages["d"], 7, 1e-3);
    s = solveDC({{V("VCC", "vcc", "0", 12), V("VG", "g", "0", 1), R("RD", "vcc", "d", 100), Three("M1", "NMOS", "d", "g", "0")}}); NEAR(s.voltages["d"], 12, 1e-3);
}
TEST(dc_opamp) {
    Component u = Three("U1", "OpAmp", "out", "0", "inv");
    auto s = solveDC({{V("V1", "in", "0", 0.5), R("R1", "in", "inv", 1000), R("R2", "inv", "out", 10000), u}});
    NEAR(s.voltages["out"], -5, 1e-3); NEAR(s.voltages["inv"], 0, 1e-3); NEAR(s.currents["U1"], -0.5e-3, 1e-6);
    s = solveDC({{V("V1", "in", "0", -4), R("R1", "in", "inv", 1000), R("R2", "inv", "out", 10000), u}}); NEAR(s.voltages["out"], 15, 1e-2);
}
TEST(transient_rc_rl) {
    Simulator s({{V("V1", "in", "0", 5), R("R1", "in", "c", 1000), C("C1", "c", "0", 1e-6)}}, 1e-6);
    NEAR(s.time(), 0, 0); for (int i = 0; i < 1000; ++i) s.step();
    NEAR(s.time(), 1e-3, 1e-12); NEAR(s.voltage("c"), 5 * (1 - std::exp(-1.0)), 5e-3); NEAR(s.current("C1"), 5e-3 * std::exp(-1.0), 2e-5);
    Simulator l({{V("V1", "in", "0", 10), R("R1", "in", "x", 100), L("L1", "x", "0", 0.01)}}, 1e-7);
    for (int i = 0; i < 1000; ++i) l.step();
    NEAR(l.current("L1"), 0.1 * (1 - std::exp(-1.0)), 1e-4);
}
TEST(transient_lc_keeps_energy) {
    Simulator s({{L("L1", "a", "0", 1e-3), C("C1", "a", "0", 1e-6, 1.0)}}, 1e-7);
    const double w = 1 / std::sqrt(1e-9); double peak = 0, t = 0;
    while (t < 100 * 2 * PI / w) { s.step(); t = s.time(); if (t > 99 * 2 * PI / w) peak = std::max(peak, std::abs(s.voltage("a"))); }
    NEAR(peak, 1, 0.01);
}
TEST(transient_no_trapezoidal_ringing) {   // a MOSFET cuts an inductor's current; once the freewheel diode stops, node d floats
    Wave w; w.type = Wave::Type::Sine; w.offset = 2.5; w.amplitude = 2.5; w.freq = 10e3;
    Simulator s({{V("VDD", "vdd", "0", 12), make("VG", "V", {"g", "0"}).setWave(w), Three("M1", "NMOS", "d", "g", "0").set("kp", 0.5), L("L1", "vdd", "x", 100e-6),
                  R("R1", "x", "d", 10), make("D1", "D", {"d", "vdd"}).set("is", 1e-12)}}, 0.05e-6);
    double worst = 0, last = 0;
    for (int k = 1; k <= 1500; ++k) { s.step(); const double v = s.voltage("d"); if (k > 1390) worst = std::max(worst, std::abs(v - last)); last = v; }   // 69.5 .. 75 us
    CHECK_MSG(worst < 2e-3, "node d jumps by " + std::to_string(worst) + " V from step to step"); NEAR(last, 12, 0.05);   // trapezoidal alone: 0.6 V up and down on every step
}
TEST(transient_rectifier) {
    Simulator s({{Sine("V1", "in", "0", 10, 50), D("D1", "in", "out"), R("RL", "out", "0", 1000), C("C1", "out", "0", 100e-6)}}, 1e-5);
    double lo = 1e9, hi = -1e9; for (int i = 0; i < 10000; ++i) { s.step(); if (i > 8000) { lo = std::min(lo, s.voltage("out")); hi = std::max(hi, s.voltage("out")); } }
    CHECK(hi > 9.1 && hi < 9.5); CHECK(hi - lo > 1.2 && hi - lo < 2.0);
}
TEST(transient_update_keeps_state) {
    Component sw = make("S1", "Switch", {"in", "c"}).set("closed", 1);
    Simulator s({{V("V1", "v", "0", 5), R("R1", "v", "in", 1000), sw, C("C1", "c", "0", 1e-6), R("R2", "c", "0", 1e3)}}, 1e-6);
    for (int i = 0; i < 10000; ++i) s.step(); NEAR(s.voltage("c"), 2.5, 5e-3);
    sw.set("closed", 0); s.update(sw); for (int i = 0; i < 1000; ++i) s.step(); NEAR(s.voltage("c"), 2.5 * std::exp(-1.0), 0.01); NEAR(s.time(), 11e-3, 1e-9);
}
TEST(ac_filters) {
    const double fc = 1 / (2 * PI * 1e-3);
    auto a = solveAC({{Sine("V1", "in", "0", 1, 1e3), R("R1", "in", "o", 1000), C("C1", "o", "0", 1e-6)}}, "V1", {fc / 100, fc, fc * 100});
    NEAR(a.db["o"][0], 0, 0.01); NEAR(a.db["o"][1], -3.0103, 0.001); NEAR(a.phaseDeg["o"][1], -45, 0.01); NEAR(a.db["o"][2], -40, 0.01);
    const double f0 = 1 / (2 * PI * std::sqrt(1e-9));
    a = solveAC({{Sine("V1", "in", "0", 1, 1e3), R("R1", "in", "x", 10), L("L1", "x", "y", 1e-3), C("C1", "y", "0", 1e-6)}}, "V1", {f0});
    NEAR(a.db["y"][0], 20 * std::log10(std::sqrt(1e-3 / 1e-6) / 10), 0.01); NEAR(a.phaseDeg["y"][0], -90, 0.1);
}
TEST(ac_transistor_gain) {
    Component ib = I("IB", "0", "b", 10e-6);
    auto a = solveAC({{V("VCC", "vcc", "0", 12), R("RC", "vcc", "c", 5000), ib, Three("Q1", "NPN", "c", "b", "0"), C("CI", "in", "b", 1e-3), Sine("V1", "in", "0", 0.001, 1e3)}}, "V1", {1000});
    NEAR(a.db["c"][0], 20 * std::log10(1e-3 / VT * 5000), 0.1); NEAR(std::abs(a.phaseDeg["c"][0]), 180, 1);
}
TEST(errors_are_reported) {
    THROWS(solveDC({{V("V1", "a", "0", 5), V("V2", "a", "0", 6)}}));                       // two sources fighting
    THROWS(solveDC({{V("V1", "a", "b", 5), R("R1", "a", "b", 5)}}));                       // no ground
    THROWS(solveDC({{R("R1", "a", "0", 0)}})); THROWS(solveDC({{R("R1", "a", "0", -5)}})); // bad value
    THROWS(solveDC({{R("R1", "a", "0", 5), R("R1", "a", "0", 5)}}));                       // duplicate id
    THROWS(Simulator({{R("R1", "a", "0", 5)}}, 0)); THROWS(solveAC({{R("R1", "a", "0", 5)}}, "V9", {1}));
    Component bad = R("R1", "a", "0", 5); bad.nodes.pop_back(); THROWS(solveDC({{bad}}));
    Simulator s({{V("V1", "a", "0", 5), R("R1", "a", "0", 5)}}, 1e-6); THROWS(s.voltage("nope")); THROWS(s.current("nope"));
}
TEST(floating_node_is_not_fatal) {                                                          // a half-drawn circuit must still run
    auto s = solveDC({{V("V1", "in", "0", 5), R("R1", "in", "x", 1000), C("C1", "x", "y", 1e-6), C("C2", "y", "0", 1e-6)}});
    NEAR(s.voltages["x"], 5, 1e-3); CHECK(std::isfinite(s.voltages["y"]));
}
TEST(values) {
    struct { const char* t; double v; } ok[] = {{"4k7", 4700}, {"10u", 1e-5}, {"2.2n", 2.2e-9}, {"1meg", 1e6}, {"1M", 1e6}, {"470R", 470}, {"4R7", 4.7}, {"3m", 3e-3}, {"1e3", 1000}, {"10uF", 1e-5},
                                                {"1kHz", 1000}, {"5V", 5}, {"0.1 uF", 1e-7}, {"-3", -3}, {"10\xC2\xB5" "F", 1e-5}, {"100p", 1e-10}, {"2mH", 2e-3}};
    for (auto& o : ok) { double v = -1; CHECK_MSG(parseValue(o.t, v), o.t); NEAR(v, o.v, std::abs(o.v) * 1e-9); }
    for (const char* t : {"", "abc", "k", "1..2", "1k2k", "--1", "5 apples", "nan", "inf"}) { double v = 42; CHECK_MSG(!parseValue(t, v), t); NEAR(v, 42, 0); }
    EQ(formatValue(4700), "4.7k"); EQ(formatValue(1e-5), "10u"); EQ(formatValue(0), "0"); EQ(formatValue(1e6), "1M"); EQ(formatValue(-0.0025, "A"), "-2.5mA"); EQ(formatValue(999.99), "1k"); EQ(formatValue(123.456), "123.5");
}
TEST(speed) {                                                                               // the live scope needs this
    std::vector<Component> c{Sine("V1", "n0", "0", 5, 1e3)}; std::vector<std::string> n; for (int i = 0; i <= 20; ++i) n.push_back("n" + std::to_string(i));
    for (int i = 0; i < 20; ++i) { c.push_back(R(("R" + n[i]).c_str(), n[i].c_str(), n[i + 1].c_str(), 100)); c.push_back(C(("C" + n[i]).c_str(), n[i + 1].c_str(), "0", 1e-8)); }
    c.push_back(D("D1", "n20", "0")); Simulator s({c}, 1e-6); const auto t = std::chrono::steady_clock::now(); for (int i = 0; i < 20000; ++i) s.step();
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t).count() / 20000; std::printf("  %.1f us per step\n", us); CHECK(us < 50); CHECK(std::isfinite(s.voltage("n20")));
}
