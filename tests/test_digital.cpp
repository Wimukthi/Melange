// tests/test_digital.cpp - the gates and flip-flops, and the bridges between them and the analog circuit.
#include <algorithm>
#include <cmath>
#include "../src/core/analysis.h"
#include "../src/core/spice.h"
#include "check.h"
using namespace ohm;

static Component part(const char* id, const char* type, std::vector<std::string> nodes, std::initializer_list<std::pair<const char*, double>> params = {}) {
    Component c;
    c.id = id;
    c.type = type;
    c.nodes = std::move(nodes);
    for (const auto& p : params) c.set(p.first, p.second);
    return c;
}
static Component square(const char* id, const char* node, double freq, double high = 5) {
    return part(id, "V", { node, "0" }, { { "wave", 2 }, { "offset", high / 2 }, { "amplitude", high / 2 }, { "freq", freq } });
}
/// The times at which the node rises through 2.5 V.
static std::vector<double> rises(Simulator& s, const char* node, double until) {
    std::vector<double> out;
    double before = s.voltage(node);
    while (s.time() < until) {
        s.step();
        const double v = s.voltage(node);
        if (before < 2.5 && v >= 2.5) out.push_back(s.time());
        before = v;
    }
    return out;
}

TEST(digital_truth_tables) {
    const int want[6][4] = { { 0, 0, 0, 1 }, { 1, 1, 1, 0 }, { 0, 1, 1, 1 }, { 1, 0, 0, 0 }, { 0, 1, 1, 0 }, { 1, 0, 0, 1 } };
    for (int kind = 0; kind < 6; ++kind)
        for (int in = 0; in < 4; ++in) {
            auto s = solveDC({ { part("A", "V", { "a", "0" }, { { "offset", in & 1 ? 5.0 : 0.0 } }), part("B", "V", { "b", "0" }, { { "offset", in & 2 ? 5.0 : 0.0 } }),
                                 part("U1", "Gate", { "y", "a", "b" }, { { "kind", double(kind) } }), part("U2", "Inverter", { "n", "y" }), part("R", "R", { "y", "0" }, { { "value", 4950 } }) } });
            NEAR(s.voltages["y"], want[kind][in] ? 4.95 : 0, 1e-6);   // 50 Ohm into 4950
            NEAR(s.voltages["n"], want[kind][in] ? 0 : 5, 1e-6);
            NEAR(s.currents["U1"], want[kind][in] ? 1e-3 : 0, 1e-9);
        }
    auto s = solveDC({ { part("U1", "Inverter", { "y", "open" }), part("U2", "Inverter", { "z", "y" }, { { "kind", 1 }, { "high", 3.3 } }), part("R", "R", { "z", "0" }, { { "value", 1e6 } }) } });
    NEAR(s.voltages["y"], 5, 1e-6);   // an open input is low
    NEAR(s.voltages["z"], 3.3, 1e-3);
}
TEST(digital_delay) {   // the output crosses half way one delay and half an edge after the input
    for (double delay : { 1e-8, 1e-6, 3.7e-5 }) {
        Analysis a;
        a.type = Analysis::Type::Tran;
        a.tstep = 1e-6;
        a.tstop = 200e-6;
        const Dataset d = run({ { part("V", "V", { "a", "0" }, { { "wave", 4 }, { "v1", 0 }, { "v2", 5 }, { "td", 50.5e-6 }, { "tr", 1e-9 }, { "tf", 1e-9 }, { "pw", 100e-6 }, { "per", 1 } }),
                                  part("U", "Inverter", { "y", "a" }, { { "kind", 1 }, { "delay", delay }, { "edge", 1e-7 } }), part("R", "R", { "y", "0" }, { { "value", 1e6 } }) } }, a);
        const Signal* y = nullptr;
        for (const Signal& q : d.signals) if (q.name == "V(y)" || q.name == "y") y = &q;
        CHECK(y != nullptr);
        if (!y) return;
        for (size_t k = 0; k < d.x.size(); ++k) {
            const double t = d.x[k], on = 50.5e-6 + delay, off = 150.5e-6 + delay;
            if (t < on || t > off + 2e-7) CHECK_MSG(std::fabs(y->re[k]) < 0.01, "low at " + std::to_string(t * 1e6));
            if (t > on + 2e-7 && t < off) CHECK_MSG(std::fabs(y->re[k] - 5) < 0.01, "high at " + std::to_string(t * 1e6));
        }
    }
}
TEST(digital_counter) {   // three flip-flops divide by 8, at a step of any size
    for (double dt : { 1e-7, 1e-6, 7.3e-6 }) {
        Circuit c{ { square("V", "c", 10e3), part("F1", "DFF", { "q1", "n1", "n1", "c", "s", "r" }), part("F2", "DFF", { "q2", "n2", "n2", "n1", "s", "r" }),
                     part("F3", "JKFF", { "q3", "n3", "h", "n2", "h", "s", "r" }), part("H", "V", { "h", "0" }, { { "offset", 5 } }), part("R", "R", { "q3", "0" }) } };
        Simulator s(c, dt);
        const auto at = rises(s, "q3", 4e-3);
        CHECK_MSG(at.size() == 5, std::to_string(at.size()));
        for (size_t k = 1; k < at.size(); ++k) NEAR(at[k] - at[k - 1], 8e-4, 2 * dt);
        CHECK_MSG(s.voltage("q1") == 0 || s.voltage("q1") == 5, "a digital net is at a level");
    }
}
TEST(digital_set_reset) {
    auto q = [](const char* type, std::vector<std::string> nodes, double set, double reset, double first) {
        auto s = solveDC({ { part("F", type, std::move(nodes), { { "first", first } }), part("S", "V", { "s", "0" }, { { "offset", set } }), part("Z", "V", { "r", "0" }, { { "offset", reset } }) } });
        NEAR(s.voltages["q"] + s.voltages["n"], 5, 1e-6);
        return s.voltages["q"] > 2.5;
    };
    for (double first : { 0.0, 1.0 }) {
        CHECK(q("DFF", { "q", "n", "d", "c", "s", "r" }, 5, 0, first));
        CHECK(!q("DFF", { "q", "n", "d", "c", "s", "r" }, 0, 5, first));
        CHECK(q("DFF", { "q", "n", "d", "c", "s", "r" }, 0, 0, first) == (first != 0));
        CHECK(q("JKFF", { "q", "n", "j", "c", "k", "s", "r" }, 5, 0, first));
        CHECK(!q("JKFF", { "q", "n", "j", "c", "k", "s", "r" }, 0, 5, first));
    }
}
TEST(digital_latch_of_gates) {   // two NANDs hold what they were last told
    Circuit c{ { part("S", "V", { "s", "0" }, { { "offset", 0 } }), part("R", "V", { "r", "0" }, { { "offset", 5 } }), part("U1", "Gate", { "q", "s", "n" }, { { "kind", 1 } }), part("U2", "Gate", { "n", "r", "q" }, { { "kind", 1 } }) } };
    Simulator s(c, 1e-6);
    auto put = [&](const char* id, const char* node, double v) { s.update(part(id, "V", { node, "0" }, { { "offset", v } })); for (int k = 0; k < 3; ++k) s.step(); };
    for (int k = 0; k < 3; ++k) s.step();
    NEAR(s.voltage("q"), 5, 1e-9);
    put("S", "s", 5);
    NEAR(s.voltage("q"), 5, 1e-9);
    put("R", "r", 0);
    NEAR(s.voltage("q"), 0, 1e-9);
    put("R", "r", 5);
    NEAR(s.voltage("q"), 0, 1e-9);
    NEAR(s.voltage("n"), 5, 1e-9);
}
TEST(digital_ring) {   // five inverters in a ring: a period of ten delays
    Circuit c;
    for (int k = 0; k < 5; ++k) c.components.push_back(part(("U" + std::to_string(k)).c_str(), "Inverter", { "n" + std::to_string((k + 1) % 5), "n" + std::to_string(k) }, { { "delay", 1e-6 } }));
    c.components.push_back(part("R", "R", { "x", "0" }));
    c.components.push_back(part("V", "V", { "x", "0" }));
    Simulator s(c, 1e-7);
    const auto at = rises(s, "n2", 200e-6);
    CHECK_MSG(at.size() >= 18, std::to_string(at.size()));
    for (size_t k = 2; k < at.size(); ++k) NEAR(at[k] - at[k - 1], 10e-6, 2.1e-7);
}
TEST(digital_schmitt_oscillator) {   // R from the output to the input, C: the capacitor swings between the thresholds
    for (double dt : { 1e-6, 1e-5 }) {
        Circuit c{ { part("U", "Inverter", { "o", "i" }, { { "hyst", 0.4 } }), part("R", "R", { "o", "i" }, { { "value", 10e3 } }), part("C", "C", { "i", "0" }, { { "value", 10e-9 } }) } };
        Simulator s(c, dt);
        const auto at = rises(s, "o", 5e-3);
        const double tau = 10050 * 10e-9, period = 2 * tau * std::log(3.5 / 1.5);
        CHECK_MSG(at.size() > 20, std::to_string(at.size()));
        if (at.size() > 3) NEAR((at.back() - at[1]) / static_cast<double>(at.size() - 2), period, 0.003 * period + 2 * dt / static_cast<double>(at.size()));
    }
}
TEST(digital_glitch) {   // a pulse shorter than the delay disappears
    for (double width : { 0.5e-6, 2e-6 }) {
        Circuit c{ { part("V", "V", { "a", "0" }, { { "wave", 4 }, { "v1", 0 }, { "v2", 5 }, { "td", 5e-6 }, { "tr", 1e-9 }, { "tf", 1e-9 }, { "pw", width }, { "per", 0 } }),
                     part("U", "Inverter", { "y", "a" }, { { "kind", 1 }, { "delay", 1e-6 } }), part("F", "DFF", { "q", "n", "n", "y", "s", "r" }) } };
        Simulator s(c, 1e-6);
        while (s.time() < 20e-6) s.step();
        NEAR(s.voltage("q"), width > 1e-6 ? 5 : 0, 1e-9);
    }
}
TEST(digital_drives_analog) {   // a 1 kHz square through an inverter into an RC: the mean of the two halves
    Circuit c{ { square("V", "a", 1000), part("U", "Inverter", { "y", "a" }), part("R", "R", { "y", "o" }, { { "value", 9950 } }), part("C", "C", { "o", "0" }, { { "value", 100e-9 } }) } };
    Simulator s(c, 1e-5);
    double lo = 9, hi = -9;
    while (s.time() < 20e-3) {
        s.step();
        if (s.time() > 15e-3) lo = std::min(lo, s.voltage("o")), hi = std::max(hi, s.voltage("o"));
    }
    const double e = std::exp(-0.5);   // half a period of 0.5 ms over 1 ms
    NEAR(hi, 5 / (1 + e), 2e-2);
    NEAR(lo, 5 * e / (1 + e), 2e-2);
}
TEST(digital_behavioural_listens) {   // a B source that reads a gate's net sees it at the same time
    Component b = part("B1", "B", { "o", "0" });
    b.expr = "2*v(y)";
    Simulator s({ { square("V", "a", 1000), part("U", "Inverter", { "y", "a" }), b, part("R", "R", { "o", "0" }) } }, 1e-5);
    while (s.time() < 3e-3) {
        s.step();
        NEAR(s.voltage("o"), 2 * s.voltage("y"), 1e-5);
    }
}
TEST(digital_checks) {
    CHECK(!checkComponent(part("U", "Inverter", { "y", "a" }, { { "hyst", 1 } })).empty());
    CHECK(!checkComponent(part("U", "Inverter", { "y", "a" }, { { "delay", 0 } })).empty());
    CHECK(!checkComponent(part("U", "Gate", { "y", "a", "b" }, { { "kind", 6 } })).empty());
}
TEST(digital_supply_pins) {   // with vdd and vss connected a gate or flip-flop switches between them, whatever high says
    {   // a NAND from 12 V: both inputs at 7 V (above half of 12) give 0 V, one at 5 V (below) gives 12 V into 10 k
        Circuit c;
        c.components = { part("V1", "V", { "s", "0" }, { { "offset", 12 } }), part("V2", "V", { "a", "0" }, { { "offset", 7 } }), part("V3", "V", { "b", "0" }, { { "offset", 7 } }),
                         part("U1", "Gate", { "y", "a", "b", "s", "0" }, { { "kind", 1 } }), part("R1", "R", { "y", "0" }, { { "value", 1e4 } }) };
        NEAR(solveDC(c).voltages.at("y"), 0, 1e-6);
        c.components[2].set("offset", 5);
        NEAR(solveDC(c).voltages.at("y"), 12 * 1e4 / (1e4 + 50), 0.01);
        const std::string deck = writeSpice(c, {}, "t");   // and so in SPICE: the levels from the supply
        CHECK_MSG(deck.find("v(s,0)") != std::string::npos || deck.find("v(s, 0)") != std::string::npos, deck);
    }
    {   // supply pins open: its high parameter
        Circuit c;
        c.components = { part("V2", "V", { "a", "0" }, { { "offset", 0 } }), part("U1", "Inverter", { "y", "a", "p", "q" }), part("R1", "R", { "y", "0" }, { { "value", 1e6 } }) };
        NEAR(solveDC(c).voltages.at("y"), 5, 0.01);
    }
    {   // a D flip-flop from 3.3 V with vss at -1 V divides a 3.3 V square wave by two; q swings from -1 V to 3.3 V
        Circuit c;
        c.components = { part("V1", "V", { "s", "0" }, { { "offset", 3.3 } }), part("V2", "V", { "n", "0" }, { { "offset", -1 } }), square("VC", "clk", 1e5, 3.3),
                         part("U1", "DFF", { "q", "qn", "qn", "clk", "n", "n", "s", "n" }), part("R1", "R", { "q", "0" }, { { "value", 1e6 } }) };
        Simulator s(c, 1e-7);
        double lo = 10, hi = -10;
        int edges = 0;
        double before = s.voltage("q");
        while (s.time() < 100e-6) {
            s.step();
            const double v = s.voltage("q");
            lo = std::min(lo, v);
            hi = std::max(hi, v);
            edges += (before < 1.15) != (v < 1.15);
            before = v;
        }
        NEAR(lo, -1, 0.01);
        NEAR(hi, 3.3, 0.01);
        CHECK_MSG(edges >= 9 && edges <= 11, std::to_string(edges));
    }
}
