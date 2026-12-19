// tests/test_parts_digital.cpp - the library's counters, registers, multiplexers, decoders, adders and converters
// (lib/Counters and registers.lib, lib/Converters.lib): logic blocks with programs, in the simulation.
#include <cmath>
#include "../src/core/analysis.h"
#include "../src/core/library.h"
#include "check.h"
using namespace ohm;
namespace {
struct Board {
    Circuit c;
    Component& add(const std::string& id, const char* type, std::vector<std::string> n) {
        Component k;
        k.id = id;
        k.type = type;
        k.nodes = std::move(n);
        c.components.push_back(k);
        return c.components.back();
    }
    void v(const std::string& id, const char* node, double volts) { add(id, "V", { node, "0" }).set("offset", volts); }
    void clock(const std::string& id, const char* node, double freq, double td = 0) {
        Component& k = add(id, "Clock", { node });
        k.set("freq", freq);
        k.set("td", td);
    }
    void x(const std::string& name, std::vector<std::string> n) {
        const Subcircuit* s = standardLibrary().subckt(name);
        if (s == nullptr || s->pins.size() != n.size()) {
            CHECK_MSG(false, name);
            return;
        }
        c.subckts.push_back(*s);
        add("X" + std::to_string(c.components.size()), "X", std::move(n)).subckt = s->name;
    }
};
/// The levels of nodes as the bits of a number, the first the lowest.
int number(Simulator& s, std::initializer_list<const char*> nodes) {
    int n = 0, k = 0;
    for (const char* node : nodes) n += (s.voltage(node) > 2.5 ? 1 : 0) << k++;
    return n;
}
void until(Simulator& s, double t) { while (s.time() < t - 1e-12) s.step(); }
}  // namespace

TEST(chips_counters) {
    {   // 74HC161 at 1 MHz: 10 rising edges by 10.5 us, 15 and tc by 15.5 us, cleared by mr
        Board b;
        b.v("VH", "h", 5);
        b.v("VM", "mr", 5);
        b.clock("K", "cp", 1e6);
        b.x("74HC161", { "cp", "mr", "h", "h", "h", "0", "0", "0", "0", "q0", "q1", "q2", "q3", "tc", "h", "0" });
        Simulator s(b.c, 1e-7);
        until(s, 10.5e-6);
        CHECK_MSG(number(s, { "q0", "q1", "q2", "q3" }) == 10, std::to_string(number(s, { "q0", "q1", "q2", "q3" })));
        CHECK(s.voltage("tc") < 0.1);
        until(s, 15.5e-6);
        CHECK_MSG(number(s, { "q0", "q1", "q2", "q3" }) == 15, std::to_string(number(s, { "q0", "q1", "q2", "q3" })));
        NEAR(s.voltage("tc"), 5, 0.01);
        Component mr;
        mr.id = "VM";
        mr.type = "V";
        mr.nodes = { "mr", "0" };
        mr.set("offset", 0);
        s.update(mr);
        until(s, 16.2e-6);
        CHECK(number(s, { "q0", "q1", "q2", "q3" }) == 0);
    }
    {   // CD4017: after 3 rising edges q3 alone is high, and co with it
        Board b;
        b.clock("K", "clk", 1e3);
        b.v("VH", "h", 5);
        b.x("CD4017", { "clk", "0", "0", "q0", "q1", "q2", "q3", "q4", "q5", "q6", "q7", "q8", "q9", "co", "h", "0" });
        Simulator s(b.c, 1e-5);
        until(s, 3.5e-3);
        CHECK(number(s, { "q0", "q1", "q2", "q3", "q4", "q5", "q6", "q7", "q8", "q9" }) == 8);
        CHECK(s.voltage("co") > 4.9);
        until(s, 7.5e-3);
        CHECK(number(s, { "q0", "q1", "q2", "q3", "q4", "q5", "q6", "q7", "q8", "q9" }) == 128 && s.voltage("co") < 0.1);
    }
    {   // 74HC4040 counts the falling edges: at 0.5, 1.5 ... 12.5 us, 13 of them by 12.75 us
        Board b;
        b.clock("K", "clk", 1e6);
        b.v("VH", "h", 5);
        b.x("74HC4040", { "clk", "0", "q1", "q2", "q3", "q4", "q5", "q6", "q7", "q8", "q9", "q10", "q11", "q12", "h", "0" });
        Simulator s(b.c, 5e-8);
        until(s, 12.75e-6);
        CHECK_MSG(number(s, { "q1", "q2", "q3", "q4", "q5", "q6" }) == 13, std::to_string(number(s, { "q1", "q2", "q3", "q4", "q5", "q6" })));
    }
}
TEST(chips_shift_register) {   // 74HC595: ser high, three shifts, then the latch at 3.2 us; qhs after eight
    Board b;
    b.v("VH", "h", 5);
    b.clock("K", "sck", 1e6);
    b.clock("L", "rck", 1e5, 3.2e-6);
    b.x("74HC595", { "h", "sck", "rck", "h", "0", "qa", "qb", "qc", "qd", "qe", "qf", "qg", "qh", "qhs", "h", "0" });
    Simulator s(b.c, 1e-7);
    until(s, 3.5e-6);
    CHECK_MSG(number(s, { "qa", "qb", "qc", "qd", "qe", "qf", "qg", "qh" }) == 7, std::to_string(number(s, { "qa", "qb", "qc", "qd", "qe", "qf", "qg", "qh" })));
    CHECK(s.voltage("qhs") < 0.1);
    until(s, 8.5e-6);
    CHECK(s.voltage("qhs") > 4.9);
}
TEST(chips_mux_decoder_adder) {
    for (int sel = 0; sel < 8; ++sel) {   // 74HC151 picks bit sel of 10110010
        Board b;
        const int pattern = 0b10110010;
        std::vector<std::string> n;
        for (int k = 0; k < 8; ++k) n.push_back((pattern >> k) & 1 ? "h" : "0");
        for (int k = 0; k < 3; ++k) n.push_back((sel >> k) & 1 ? "h" : "0");
        n.insert(n.end(), { "0", "y", "yn", "h", "0" });
        b.v("VH", "h", 5);
        b.x("74HC151", n);
        const Solution p = solveDC(b.c);
        NEAR(p.voltages.at("y"), (pattern >> sel) & 1 ? 5 : 0, 1e-6);
        NEAR(p.voltages.at("yn"), (pattern >> sel) & 1 ? 0 : 5, 1e-6);
    }
    {   // 74HC138: address 5 pulls y5 low alone
        Board b;
        b.v("VH", "h", 5);
        b.x("74HC138", { "h", "0", "h", "0", "0", "h", "y0", "y1", "y2", "y3", "y4", "y5", "y6", "y7", "h", "0" });
        const Solution p = solveDC(b.c);
        for (int k = 0; k < 8; ++k) NEAR(p.voltages.at("y" + std::to_string(k)), k == 5 ? 0 : 5, 1e-6);
    }
    {   // 74HC283: 7 + 9 + 1 = 17
        Board b;
        b.v("VH", "h", 5);
        b.x("74HC283", { "h", "h", "h", "0", "h", "0", "0", "h", "h", "s1", "s2", "s3", "s4", "co", "h", "0" });
        const Solution p = solveDC(b.c);
        NEAR(p.voltages.at("s1"), 5, 1e-6);
        for (const char* k : { "s2", "s3", "s4" }) NEAR(p.voltages.at(k), 0, 1e-6);
        NEAR(p.voltages.at("co"), 5, 1e-6);
    }
}
TEST(chips_converters) {
    {   // ADC8 into DAC8: 1.234 V of 5 V is code 63 once the clock has risen; the DAC gives 63 / 256 of 5 V
        Board b;
        b.v("VI", "in", 1.234);
        b.v("VR", "ref", 5);
        b.clock("K", "clk", 1e5);
        std::vector<std::string> adc = { "in", "ref", "clk" }, dac;
        for (int k = 0; k < 8; ++k) adc.push_back("d" + std::to_string(k)), dac.push_back("d" + std::to_string(k));
        adc.insert(adc.end(), { "ref", "0" });
        dac.insert(dac.end(), { "ref", "out", "ref", "0" });
        b.x("ADC8", adc);
        b.x("DAC8", dac);
        Simulator s(b.c, 1e-6);
        until(s, 15e-6);
        NEAR(s.voltage("out"), 63.0 / 256 * 5, 1e-3);
    }
    {   // a 1 kHz sine through ADC10 and DAC10 at 100 kHz: within a step of the sine and a code
        Board b;
        b.add("VI", "V", { "in", "0" }).setWave({ Wave::Type::Sine, 2.5, 2.4, 1e3, 0, 0.5 });
        b.v("VR", "ref", 5);
        b.clock("K", "clk", 1e5);
        std::vector<std::string> adc = { "in", "ref", "clk" }, dac;
        for (int k = 0; k < 10; ++k) adc.push_back("d" + std::to_string(k)), dac.push_back("d" + std::to_string(k));
        adc.insert(adc.end(), { "ref", "0" });
        dac.insert(dac.end(), { "ref", "out", "ref", "0" });
        b.x("ADC10", adc);
        b.x("DAC10", dac);
        Simulator s(b.c, 1e-6);
        double worst = 0;
        while (s.time() < 3e-3) {
            s.step();
            if (s.time() > 20e-6) worst = std::max(worst, std::fabs(s.voltage("out") - s.voltage("in")));
        }
        CHECK_MSG(worst < 2.4 * 2 * 3.14159 * 1e3 * 1.1e-5 + 5.0 / 1024, std::to_string(worst));
    }
    {   // CD4051: c b a = 1 0 1 connects x5 (3 V) to x, into 10 k; inh opens it
        Board b;
        b.v("VD", "vdd", 10);
        b.v("V5", "x5", 3);
        b.v("V2", "x2", 7);
        b.add("R", "R", { "x", "0" }).set("value", 1e4);
        b.v("VI", "inh", 0);
        b.x("CD4051", { "0", "0", "x2", "0", "0", "x5", "0", "0", "vdd", "0", "vdd", "inh", "x", "vdd", "0" });
        NEAR(solveDC(b.c).voltages.at("x"), 3 * 1e4 / (1e4 + 120), 0.01);
        b.c.components[4].set("offset", 10);
        CHECK(std::fabs(solveDC(b.c).voltages.at("x")) < 0.01);
    }
}
TEST(chips_supply) {   // the levels follow vdd - vss: the outputs, the thresholds and the current from vdd
    {   // CD4017 at 12 V from a 12 V clock: q2 at 12 V after two edges; a 1 k load on it draws 12 V / (1 k + 400) from vdd
        Board b;
        b.clock("K", "clk", 1e3);
        b.c.components.back().set("high", 12);
        b.v("VH", "h", 12);
        b.x("CD4017", { "clk", "0", "0", "q0", "q1", "q2", "q3", "q4", "q5", "q6", "q7", "q8", "q9", "co", "h", "0" });
        b.add("RL", "R", { "q2", "0" }).set("value", 1e3);
        Simulator s(b.c, 1e-5);
        until(s, 2.5e-3);
        NEAR(s.voltage("q2"), 12 * 1e3 / 1.4e3, 0.01);
        NEAR(s.voltage("q0"), 0, 1e-6);
        NEAR(s.voltage("co"), 12, 0.01);
    }
    {   // a 5 V clock does not reach half of 12 V: no count
        Board b;
        b.clock("K", "clk", 1e3);
        b.v("VH", "h", 12);
        b.x("CD4017", { "clk", "0", "0", "q0", "q1", "q2", "q3", "q4", "q5", "q6", "q7", "q8", "q9", "co", "h", "0" });
        Simulator s(b.c, 1e-5);
        until(s, 2.5e-3);
        NEAR(s.voltage("q0"), 12, 0.01);
    }
    {   // 74HC138 at 3.3 V, its vss at -1 V: the high outputs at 3.3 V, the low one at -1 V; 1 V on a pin is low
        Board b;
        b.v("VH", "h", 3.3);
        b.v("VN", "n", -1);
        b.v("VM", "m", 1);
        b.x("74HC138", { "h", "m", "h", "m", "m", "h", "y0", "y1", "y2", "y3", "y4", "y5", "y6", "y7", "h", "n" });
        const Solution p = solveDC(b.c);
        for (int k = 0; k < 8; ++k) NEAR(p.voltages.at("y" + std::to_string(k)), k == 5 ? -1 : 3.3, 1e-6);
    }
    {   // unpowered: every output at 0
        Board b;
        b.v("VA", "a", 5);
        b.x("74HC138", { "a", "0", "a", "0", "0", "a", "y0", "y1", "y2", "y3", "y4", "y5", "y6", "y7", "0", "0" });
        NEAR(solveDC(b.c).voltages.at("y0"), 0, 1e-6);
    }
}
