// tests/test_mcu.cpp - the timed digital parts: the clock, the PWM generator and the microcontroller with its program.
#include <cmath>
#include "../src/core/analysis.h"
#include "../src/core/sim_mcu.h"
#include "check.h"
using namespace ohm;

static Component part(const char* id, const char* type, std::vector<std::string> nodes, std::initializer_list<std::pair<const char*, double>> params = {}, const char* expr = "") {
    Component c;
    c.id = id;
    c.type = type;
    c.nodes = std::move(nodes);
    c.expr = expr;
    for (const auto& p : params) c.set(p.first, p.second);
    return c;
}
static Component dc(const char* id, const char* node, double v) { return part(id, "V", { node, "0" }, { { "offset", v } }); }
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
/// The mean voltage of a node from `from` to `until`, at the simulator's steps.
static double mean(Simulator& s, const char* node, double from, double until) {
    double sum = 0;
    int n = 0;
    while (s.time() < until) {
        s.step();
        if (s.time() > from) sum += s.voltage(node), ++n;
    }
    return n > 0 ? sum / n : 0;
}

/// The error of a logic block's text, "" for none.
static std::string error_of(const char* text) {
    try {
        sim::McuProgram::Pins pins;
        const std::string body = sim::McuProgram::header(text, pins);
        const sim::McuProgram p(body, pins);
    } catch (const CircuitError& e) {
        return e.what();
    }
    return "";
}

TEST(clock_drives_counter_and_load) {   // a 10 kHz clock into three flip-flops (events alone) and into a resistor (a bridge)
    for (double dt : { 1e-7, 1e-6, 7.3e-6 }) {
        Circuit c{ { part("K", "Clock", { "c" }, { { "freq", 10e3 } }), part("F1", "DFF", { "q1", "n1", "n1", "c", "s", "r" }),
                     part("F2", "DFF", { "q2", "n2", "n2", "n1", "s", "r" }), part("F3", "DFF", { "q3", "n3", "n3", "n2", "s", "r" }),
                     part("K2", "Clock", { "d" }, { { "freq", 10e3 } }), part("R", "R", { "d", "0" }) } };
        Simulator s(c, dt);
        const auto at = rises(s, "q3", 4e-3);
        CHECK_MSG(at.size() == 5, std::to_string(at.size()));
        for (size_t k = 1; k < at.size(); ++k) NEAR(at[k] - at[k - 1], 8e-4, 2 * dt);
    }
    Circuit c{ { part("K", "Clock", { "d" }, { { "freq", 10e3 } }), part("R", "R", { "d", "0" }) } };
    Simulator s(c, 1e-6);
    const auto at = rises(s, "d", 1e-3);
    // Every 0.1 ms from t = 0; the voltage at an edge is where its ramp of 5 ns begins, so the crossing shows a step later.
    CHECK_MSG(at.size() == 10, std::to_string(at.size()));
    for (size_t k = 0; k < at.size(); ++k) NEAR(at[k], k * 1e-4, 1.01e-6);
}
TEST(clock_duty_and_start) {
    Circuit c{ { part("K", "Clock", { "o" }, { { "freq", 1e3 }, { "duty", 0.25 }, { "td", 0.3e-3 } }), part("R", "R", { "o", "0" }, { { "value", 1e6 } }) } };
    Simulator s(c, 1e-5);
    const double high = 5 * 1e6 / (1e6 + 50);
    auto at = [&](double t) { while (s.time() < t - 1e-9) s.step(); return s.voltage("o"); };
    NEAR(at(0.25e-3), 0, 1e-9);
    NEAR(at(0.4e-3), high, 1e-6);
    NEAR(at(0.6e-3), 0, 1e-9);
    NEAR(at(1.4e-3), high, 1e-6);
    NEAR(at(1.9e-3), 0, 1e-9);
}
TEST(pwm_duty_follows_input) {
    for (double v : { 0.0, 2.0, 4.0, 5.0 }) {
        Circuit c{ { part("P", "PWM", { "o", "in" }, { { "freq", 1e3 } }), dc("V", "in", v), part("R", "R", { "o", "0" }, { { "value", 1e6 } }) } };
        Simulator s(c, 1e-6);
        NEAR(mean(s, "o", 2e-3, 6e-3), v * 1e6 / (1e6 + 50), 0.01);
    }
}
TEST(mcu_program_runs_at_its_ticks) {
    // n counts the ticks; out1 is its lowest bit (5 kHz at 10 kHz ticks); out2 copies in1; out3 is high while in2 is
    // above 2 V; in2 at 0 V never resets n.
    Circuit c{ { part("U", "MCU", { "o1", "o2", "o3", "o4", "a", "b", "0", "0" }, { { "rate", 10e3 } },
                      "n = n + 1   # the ticks\nout1 = n - 2 * floor(n / 2); out2 = in1\nout3 = vin2 > 2; if (in2) n = 0"),
                 dc("A", "a", 5), dc("B", "b", 0), part("R", "R", { "o1", "0" }, { { "value", 1e6 } }) } };
    Simulator s(c, 1e-6);
    const auto at = rises(s, "o1", 2e-3);
    CHECK_MSG(at.size() >= 9, std::to_string(at.size()));
    for (size_t k = 1; k < at.size(); ++k) NEAR(at[k] - at[k - 1], 2e-4, 2e-6);
    NEAR(s.voltage("o2"), 5, 1e-6);
    NEAR(s.voltage("o3"), 0, 1e-6);
    NEAR(s.voltage("o4"), 0, 1e-6);
}
TEST(mcu_dc_and_pwm) {
    auto p = solveDC({ { part("U", "MCU", { "o1", "o2", "o3", "o4", "0", "b", "0", "0" }, {}, "out1 = 1; out3 = vin2 > 2"), dc("B", "b", 3),
                         part("R", "R", { "o1", "0" }, { { "value", 1e6 } }) } });
    NEAR(p.voltages["o1"], 5 * 1e6 / (1e6 + 50), 1e-6);
    NEAR(p.voltages["o2"], 0, 1e-9);
    NEAR(p.voltages["o3"], 5, 1e-6);
    Circuit c{ { part("U", "MCU", { "o1", "o2", "o3", "o4", "a", "0", "0", "0" }, { { "pwmfreq", 2e3 } }, "pwm1 = vin1 / 5"), dc("A", "a", 1.5),
                 part("R", "R", { "o1", "0" }, { { "value", 1e6 } }) } };
    Simulator s(c, 1e-6);
    NEAR(mean(s, "o1", 1e-3, 5e-3), 1.5, 0.01);
}
TEST(mcu_program_errors) {
    auto error = [](const char* text) {
        try {
            const sim::McuProgram p(text);
        } catch (const CircuitError& e) {
            return std::string(e.what());
        }
        return std::string();
    };
    EQ(error(""), "");
    EQ(error("// nothing but a comment"), "");
    EQ(error("in1 = 3"), "the program's statement 1 (in1 = 3): in1 can be read, not set");
    EQ(error("x = y + 1"), "the program reads y, which no statement sets (the inputs are in1, in2, in3 and in4)");
    EQ(error("if in1 out1 = 1"), "the program's statement 1 (if in1 out1 = 1): the condition of an if goes in brackets: if (in1) out1 = 1");
    EQ(error("out1 == 1"), "the program's statement 1 (out1 == 1): a statement sets something: name = value");
    CHECK(error("n = 1; out1 = n +").rfind("the program's statement 2 (out1 = n +): the expression", 0) == 0);
    CHECK(error("out1 = v(a)").find("by name") != std::string::npos);
    EQ(error("x = 0; x = x + 1e-3 + 2k; if (x >= 1) x = 0; out1 = sin(x) > 0.5"), "");
    Component u = part("U", "MCU", { "a", "b", "c", "d", "e", "f", "g", "h" }, {}, "out1 = nope");
    CHECK(checkComponent(u).find("U: the program reads nope") == 0);
}
TEST(logic_block_program) {   // bit, mod, rise and volts in a logic block's program
    sim::McuProgram::Pins pins;
    const std::string body = sim::McuProgram::header("outputs a, b c\ninputs clk x\nif (rise(clk)) n = n + 1\na = bit(n, 1)\nb = mod(n, 3) == 2\nc = volts(x) > 1.5", pins);
    CHECK((pins.outs == std::vector<std::string>{ "a", "b", "c" }) && (pins.ins == std::vector<std::string>{ "clk", "x" }));
    const sim::McuProgram p(body, pins);
    std::vector<double> m(static_cast<size_t>(p.slots()), 0.0);
    for (int k = 1; k <= 5; ++k) {
        m[static_cast<size_t>(p.rise(0))] = 1;
        m[static_cast<size_t>(p.volt(1))] = k;
        p.run(m.data(), 0);
        NEAR(m[static_cast<size_t>(p.out(0))], (k >> 1) & 1, 0);
        NEAR(m[static_cast<size_t>(p.out(1))], k % 3 == 2 ? 1 : 0, 0);
        NEAR(m[static_cast<size_t>(p.out(2))], k > 1.5 ? 1 : 0, 0);
    }
    m[static_cast<size_t>(p.rise(0))] = 0;   // no edge: no count
    p.run(m.data(), 0);
    NEAR(m[static_cast<size_t>(p.out(1))], 1, 0);   // still 5
    sim::McuProgram::Pins none;
    THROWS(sim::McuProgram::header("inputs a\noutputs b", none));
    CHECK(error_of("outputs y\ninputs a\ny = rise(b)").find("rise() reads an input, and b is none") != std::string::npos);
}
TEST(logic_block_supply) {   // "supply vdd vss" names the last two inputs
    sim::McuProgram::Pins p;
    (void) sim::McuProgram::header("outputs y\ninputs a vdd vss\nsupply vdd vss\ny = !a", p);
    CHECK(p.supply && p.ins.size() == 1);
    CHECK(error_of("outputs y\ninputs a vdd vss\nsupply vss vdd\ny = !a").find("the positive supply first") != std::string::npos);
    CHECK(error_of("outputs y\ninputs vdd\nsupply vdd vss\ny = 1").find("last two inputs") != std::string::npos);
}
TEST(timed_parts_supply) {   // with vdd and vss connected, the clock, PWM and MCU switch between them, whatever high says
    {   // a 1 kHz clock from 12 V into 10 k: its high is 12 V less the drop in its 50 ohm, and the 12 V source gives the current
        Circuit c;
        c.components = { dc("V1", "s", 12), part("K1", "Clock", { "k", "s", "0" }, { { "freq", 1e3 } }), part("R1", "R", { "k", "0" }, { { "value", 1e4 } }) };
        Simulator s(c, 1e-5);
        while (s.time() < 0.2e-3) s.step();
        NEAR(s.voltage("k"), 12 * 1e4 / (1e4 + 50), 0.01);
        while (s.time() < 0.7e-3) s.step();
        NEAR(s.voltage("k"), 0, 1e-6);
    }
    {   // its supply pins open: its high parameter, 5 V
        Circuit c;
        c.components = { part("K1", "Clock", { "k", "a", "b" }, { { "freq", 1e3 } }), part("R1", "R", { "k", "0" }, { { "value", 1e6 } }) };
        Simulator s(c, 1e-5);
        while (s.time() < 0.2e-3) s.step();
        NEAR(s.voltage("k"), 5, 0.01);
    }
    {   // a PWM from 10 V: 2.5 V in is a quarter of its supply, so a quarter of the time high, a mean of 2.5 V
        Circuit c;
        c.components = { dc("V1", "s", 10), dc("V2", "i", 2.5), part("P1", "PWM", { "o", "i", "s", "0" }, { { "freq", 1e3 } }), part("R1", "R", { "o", "0" }, { { "value", 1e6 } }) };
        Simulator s(c, 1e-6);
        NEAR(mean(s, "o", 1e-3, 5e-3), 2.5, 0.05);
    }
    {   // an MCU from 3.3 V with its vss at -1 V: out1 high, out2 low; 1 V on in1 is below half its supply
        Circuit c;
        c.components = { dc("V1", "s", 3.3), dc("V2", "n", -1), dc("V3", "i", 1),
                         part("U1", "MCU", { "o1", "o2", "o3", "o4", "i", "0", "0", "0", "s", "n" }, {}, "out1 = 1\nout2 = in1") };
        for (const char* o : { "o1", "o2", "o3", "o4" }) c.components.push_back(part((std::string("R") + o).c_str(), "R", { o, "0" }, { { "value", 1e7 } }));
        Simulator s(c, 1e-6);
        while (s.time() < 50e-6) s.step();
        NEAR(s.voltage("o1"), 3.3, 0.01);
        NEAR(s.voltage("o2"), -1, 0.01);
    }
}
