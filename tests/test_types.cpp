// Acceptance tests of the part type table, the parameters and the new core behind the old interface.  Read-only.
#include <chrono>
#include <cmath>
#include <set>
#include "../src/core/circuit.h"
#include "alloc.h"
#include "check.h"
using namespace ohm;

static Component make(const char* id, const char* type, std::vector<std::string> nodes) { Component c; c.id = id; c.type = type; c.nodes = std::move(nodes); return c; }
static const ParamDef* def(const TypeInfo& t, const char* name) { for (auto& p : t.params) if (p.name == name) return &p; return nullptr; }

TEST(types_table) {
    std::vector<std::string> names; for (auto& t : partTypes()) names.push_back(t.name);
    CHECK((names == std::vector<std::string>{"R", "C", "L", "V", "I", "D", "NPN", "PNP", "NMOS", "PMOS", "NJFET", "PJFET", "E", "G", "F", "H", "K", "B", "T", "Laplace", "OpAmp", "Switch", "Gate", "Inverter", "DFF", "JKFF", "Clock", "PWM", "MCU", "Micro", "Logic", "NMOS4", "PMOS4", "NVDMOS", "PVDMOS", "X"}));
    CHECK(!findType("NMOS4")->palette && !findType("PMOS4")->palette && findType("X")->palette && findType("PMOS")->palette);
    for (auto& t : partTypes()) {
        CHECK_MSG(findType(t.name) == &t, t.name); CHECK_MSG(!t.title.empty() && !t.idPrefix.empty(), t.name); CHECK_MSG((t.pins.size() >= 2 && t.pins.size() <= 8) || t.name == "K" || t.name == "X" || t.name == "Clock" || t.name == "MCU" || t.name == "JKFF" || t.name == "Logic" || t.name == "Micro", t.name);
        std::set<std::string> seen; for (auto& p : t.params) {
            CHECK_MSG(seen.insert(p.name).second, t.name + "." + p.name); CHECK_MSG(!p.label.empty() && std::isfinite(p.def), t.name + "." + p.name);
            if (p.rule == ParamDef::Rule::Choice || p.rule == ParamDef::Rule::Flag) CHECK_MSG(!p.choices.empty() && p.wheel == ParamDef::Wheel::Next, t.name + "." + p.name);
            if (!p.onlyIf.empty()) CHECK_MSG(seen.count(p.onlyIf) && !p.onlyValues.empty(), t.name + "." + p.name + ": onlyIf must name an earlier parameter");
            Component c = make("X1", t.name.c_str(), std::vector<std::string>(t.pins.size(), "0")); NEAR(c.get(p.name), p.def, 0);
        }
        Component c = make("X1", t.name.c_str(), std::vector<std::string>(t.pins.size(), "a")); if (t.name == "X") { c.nodes = {"0", "a"}; c.subckt = "s"; } if (!c.nodes.empty()) c.nodes[0] = "0";
        c.refs.assign(t.refs.size(), "Y1"); if (t.expression || t.transfer) c.expr = "1"; if (t.name == "Logic") { c.expr = "outputs y\ninputs a\ny = !a"; c.nodes = {"0", "a"}; } if (t.name == "Micro") { c.expr = "chip T AVR\npin PB0 number=0"; c.nodes = {"b", "a", "0"}; } EQ(checkComponent(c), "");   // the defaults are valid
        c.refs.clear(); if (!t.refs.empty()) CHECK_MSG(!checkComponent(c).empty(), t.name + ": its references are needed");
        if (!t.mainParam.empty()) CHECK_MSG(def(t, t.mainParam.c_str()) != nullptr, t.name);
    }
    CHECK(findType("Q") == nullptr && findType("r") == nullptr); EQ(findType("NPN")->idPrefix, "Q"); EQ(findType("PNP")->idPrefix, "Q"); EQ(findType("NMOS")->idPrefix, "M"); EQ(findType("OpAmp")->idPrefix, "U");
    const TypeInfo& v = *findType("V"); const ParamDef* w = def(v, "wave"); CHECK(w && w->rule == ParamDef::Rule::Choice && w->choices.size() == 6); EQ(w->choices[1], "Sine"); EQ(w->choices[4], "Pulse"); EQ(w->choices[5], "PWL");
    CHECK(def(v, "amplitude")->onlyIf == "wave" && def(v, "duty")->onlyValues == std::vector<int>{2}); NEAR(def(v, "duty")->display, 100, 0); EQ(def(v, "duty")->unit, "%");
    CHECK(def(*findType("R"), "value")->wheel == ParamDef::Wheel::E12); CHECK(def(*findType("Switch"), "closed")->rule == ParamDef::Rule::Flag); EQ(findType("R")->mainParam, "value");
    std::vector<std::string> np; for (auto& p : findType("NPN")->params) if (!p.advanced) np.push_back(p.name); CHECK((np == std::vector<std::string>{"is", "beta", "betaR"}));   // the Gummel-Poon rest is advanced
    CHECK(findType("PNP")->params.size() == 36 && def(*findType("PNP"), "kf")->advanced && def(*findType("NPN"), "vaf")->advanced && def(*findType("D"), "rs")->advanced);
    CHECK((findType("NMOS")->pins == std::vector<std::string>{"drain", "gate", "source"}));
}
TEST(types_get_set_wave) {
    Component r = make("R1", "R", {"a", "0"}); NEAR(r.get("value"), 1000, 0); CHECK(r.params.empty()); r.set("value", 47); NEAR(r.get("value"), 47, 0); CHECK(r.params.size() == 1);
    THROWS(r.get("beta")); Component bad = make("X1", "Nope", {"a", "0"}); THROWS(bad.get("value"));
    Component v = make("V1", "V", {"a", "0"}); const Wave none = v.wave(); CHECK(none.type == Wave::Type::DC); NEAR(none.freq, 1000, 0); NEAR(none.duty, 0.5, 0);
    v.setWave({Wave::Type::Square, 1, 2, 50, 30, 0.25}); NEAR(v.get("wave"), 2, 0); NEAR(v.get("phase"), 30, 0); const Wave w = v.wave(); CHECK(w.type == Wave::Type::Square); NEAR(w.offset, 1, 0); NEAR(w.amplitude, 2, 0); NEAR(w.freq, 50, 0); NEAR(w.phaseDeg, 30, 0); NEAR(w.duty, 0.25, 0); CHECK(v.params.size() == 15 && v.expr.empty());
}
TEST(types_check) {
    auto bad = [](Component c, const char* why) { const std::string e = checkComponent(c); CHECK_MSG(!e.empty(), why); CHECK_MSG(e.find(c.id) != std::string::npos, std::string(why) + ": the message must name the part: " + e); };
    bad(make("X1", "Nope", {"a", "0"}), "unknown type"); bad(make("R1", "R", {"a"}), "too few pins"); bad(make("Q1", "NPN", {"a", "0"}), "too few pins"); bad(make("R1", "R", {"a", "0"}).set("beta", 1), "a parameter R does not have");
    bad(make("R1", "R", {"a", "0"}).set("value", 0), "R = 0"); bad(make("C1", "C", {"a", "0"}).set("value", -1e-6), "C < 0"); bad(make("R1", "R", {"a", "0"}).set("value", NAN), "NaN"); bad(make("L1", "L", {"a", "0"}).set("ic", INFINITY), "infinite ic");
    bad(make("V1", "V", {"a", "0"}).set("wave", 6), "no waveform 6"); { Component p = make("V1", "V", {"a", "0"}); p.set("wave", 5); p.expr = "0 1 2"; bad(p, "PWL odd count"); p.expr = "1 0 0 1"; bad(p, "PWL time going back"); p.expr = ""; bad(p, "PWL without points"); p.set("wave", 0); p.expr = "0 1"; bad(p, "points on a DC source"); }
    bad(make("V1", "V", {"a", "0"}).set("wave", 4).set("per", 1e-3).set("pw", 1e-3), "a pulse longer than its period"); bad(make("V1", "V", {"a", "0"}).set("wave", 4).set("tr", -1), "a negative rise time"); bad(make("V1", "V", {"a", "0"}).set("wave", 1.5), "a choice is an integer"); bad(make("V1", "V", {"a", "0"}).set("duty", 1.2), "duty above 1"); bad(make("V1", "V", {"a", "0"}).set("freq", 0), "frequency 0");
    bad(make("S1", "Switch", {"a", "0"}).set("closed", 0.5), "a flag is 0 or 1"); bad(make("U1", "OpAmp", {"o", "p", "m"}).set("vmin", 5).set("vmax", 5), "vmin must be below vmax"); bad(make("D1", "D", {"a", "0"}).set("n", 0), "n = 0");
    bad(make("M1", "NMOS", {"d", "g", "0"}).set("kp", -1), "kp < 0"); bad(make("Q1", "PNP", {"c", "b", "e"}).set("betaR", 0), "betaR = 0");
    EQ(checkComponent(make("V1", "V", {"a", "0"}).set("offset", -5).set("phase", -720)), ""); EQ(checkComponent(make("M1", "NMOS", {"d", "g", "0"}).set("vth", -1)), "");
    THROWS(solveDC({{make("V1", "V", {"a", "0"}).set("offset", 1), make("R1", "R", {"a", "0"}).set("gain", 3)}}));     // the solver checks too
}
TEST(types_update_any_parameter) {
    Component q = make("Q1", "NPN", {"c", "b", "0"}); Component ib = make("IB", "I", {"0", "b"}).set("offset", 10e-6);
    Simulator s({{make("VCC", "V", {"vcc", "0"}).set("offset", 12), make("RC", "R", {"vcc", "c"}).set("value", 5000), ib, q}}, 1e-6);
    for (int i = 0; i < 100; ++i) s.step(); NEAR(s.current("Q1"), 1e-3, 1e-5); q.set("beta", 50); s.update(q); for (int i = 0; i < 100; ++i) s.step(); NEAR(s.current("Q1"), 0.5e-3, 1e-5);
    q.type = "PNP"; THROWS(s.update(q)); Component r = make("RC", "R", {"vcc", "c"}).set("value", -1); THROWS(s.update(r)); NEAR(s.current("Q1"), 0.5e-3, 1e-5);     // a bad update changes nothing
}
TEST(core_steps_allocate_nothing) {
    Wave w; w.type = Wave::Type::Sine; w.amplitude = 10; w.freq = 50;
    std::vector<Component> c{make("V1", "V", {"in", "0"}).setWave(w), make("D1", "D", {"in", "out"}), make("RL", "R", {"out", "0"}), make("C1", "C", {"out", "0"}).set("value", 100e-6),
                             make("L1", "L", {"out", "x"}), make("R2", "R", {"x", "0"}).set("value", 10), make("U1", "OpAmp", {"o", "x", "o"}), make("Q1", "NPN", {"q", "o", "0"}), make("R3", "R", {"in", "q"})};
    Simulator s({c}, 1e-5); for (int i = 0; i < 100; ++i) s.step(); s.update(c[2].set("value", 2000)); for (int i = 0; i < 10; ++i) s.step();   // update() itself may allocate (it copies the part)
    const long long before = g_allocations.load(); for (int i = 0; i < 2000; ++i) s.step();
    CHECK_MSG(g_allocations.load() == before, std::to_string(g_allocations.load() - before) + " allocations in 2000 steps");
}
TEST(core_large_circuit_speed) {    // the sparse solver: a 40 x 40 RC mesh (1600 nodes) driven at one corner, with a diode, steps fast enough for a live scope
    const int side = 40; std::vector<Component> c; Wave w; w.type = Wave::Type::Sine; w.amplitude = 5; w.freq = 1e3; c.push_back(make("V1", "V", {"n0_0", "0"}).setWave(w));
    auto n = [](int x, int y) { return "n" + std::to_string(x) + "_" + std::to_string(y); }; int k = 0;
    for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x) {
        const std::string id = std::to_string(k++); if (x + 1 < side) c.push_back(make(("RH" + id).c_str(), "R", {n(x, y), n(x + 1, y)}).set("value", 100)); if (y + 1 < side) c.push_back(make(("RV" + id).c_str(), "R", {n(x, y), n(x, y + 1)}).set("value", 100));
        c.push_back(make(("C" + id).c_str(), "C", {n(x, y), "0"}).set("value", 1e-9));
    }
    c.push_back(make("D1", "D", {n(side - 1, side - 1), "0"})); Simulator s({c}, 1e-6); s.step(); const auto t = std::chrono::steady_clock::now(); for (int i = 0; i < 200; ++i) s.step();
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t).count() / 200; std::printf("  %.0f us per step, 1600 nodes\n", us); CHECK(us < 3000); CHECK(std::isfinite(s.voltage(n(side - 1, side - 1))));
    CHECK(std::abs(s.voltage(n(1, 0))) > 0 && std::abs(s.voltage(n(1, 0))) < 5.0001);
}

TEST(types_subcircuit_part) {   // X: its pins and parameters are its definition's; it must name one
    Component x = make("X1", "X", {"a", "0"}); x.subckt = "amp"; x.set("gain", 3); EQ(checkComponent(x), ""); NEAR(x.get("gain"), 3, 0);
    THROWS(x.get("other"));
    Component c = x; c.subckt.clear(); CHECK(!checkComponent(c).empty());
    c = x; c.nodes.clear(); CHECK(!checkComponent(c).empty());
    c = x; c.set("gain", std::nan("")); CHECK(!checkComponent(c).empty());
    c = x; c.refs = {"R1"}; CHECK(!checkComponent(c).empty());
    c = make("R1", "R", {"a", "0"}); c.subckt = "amp"; CHECK(!checkComponent(c).empty());
}
