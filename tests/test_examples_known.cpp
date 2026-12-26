// tests/test_examples_known.cpp - the example circuits against values worked out by hand: every line below is a formula
// of a textbook with the part values of the drawing in it, never a number taken from an earlier run of Melange.
#include <algorithm>
#include <cmath>
#include "../src/core/library.h"
#include "../src/core/schematic.h"
#include "check.h"
using namespace ohm;

namespace {

constexpr double kPi = 3.14159265358979;

/// What a probe of an example saw, a voltage or a current.
struct Seen {
    double lo = 1e300, hi = -1e300, mean = 0, rms = 0, hertz = 0, above = 0;   ///< above: the share of the time over the middle
    double peak() const { return (hi - lo) / 2; }
};

const Schematic& drawing(const std::string& key) {
    for (const Example& e : examples()) if (e.key == key) return e.schematic;
    static const Schematic none;
    CHECK_MSG(false, "no example " + key);
    return none;
}

/// The probe `id` over `span` seconds after `settle`.
Seen seen(const std::string& key, const std::string& id, double settle, double span) {
    const Schematic& s = drawing(key);
    const Netlist n = buildNetlist(s);
    Simulator sim(n.circuit, s.dt);
    for (long k = std::lround(settle / s.dt); k > 0; --k) sim.step();
    std::vector<double> v;
    const auto part = n.probeParts.find(id);
    for (long k = std::lround(span / s.dt); k > 0; --k) {
        sim.step();
        v.push_back(part != n.probeParts.end() ? sim.current(part->second) : sim.voltage(n.probes.at(id)));
    }
    Seen r;
    for (const double x : v) r.lo = std::min(r.lo, x), r.hi = std::max(r.hi, x), r.mean += x / static_cast<double>(v.size()), r.rms += x * x / static_cast<double>(v.size());
    r.rms = std::sqrt(r.rms);
    const double middle = (r.lo + r.hi) / 2;
    double first = -1, last = -1;
    int rises = 0;
    for (size_t k = 0; k < v.size(); ++k) {
        r.above += v[k] > middle ? 1.0 / static_cast<double>(v.size()) : 0;
        if (k == 0 || v[k - 1] >= middle || v[k] < middle) continue;
        last = (static_cast<double>(k) - (v[k] - middle) / (v[k] - v[k - 1])) * s.dt;
        if (rises++ == 0) first = last;
    }
    if (rises > 1) r.hertz = (rises - 1) / (last - first);
    return r;
}

}  // namespace

TEST(known_leds) {
    const double i = seen("led-resistor", "P1", 0, 0.01).mean, v = seen("led-resistor", "P2", 0, 0.01).mean;
    NEAR(i, (9 - v) / 470, 1e-6);                                                   // Ohm's law at R1
    CHECK_MSG(v > 1.7 && v < 2.1, std::to_string(v));                               // a red LED
    NEAR(seen("led-constant-current", "P1", 1e-3, 1e-3).mean, 0.65 / 2.2, 0.015);   // the base voltage of Q2 across R2
}

TEST(known_supplies) {
    NEAR(seen("lm317-adjustable", "P2", 0, 0.02).mean, 16, 0.01);
    NEAR(seen("lm317-adjustable", "P1", 0.1, 0.02).mean, 9.14, 0.05);               // 1.25 V (1 + R2 / R1) + 50 uA R2
    NEAR(seen("mains-supply", "P2", 0.2, 0.02).mean, 5, 0.03);                      // a 7805
}

TEST(known_amplifiers) {
    NEAR(seen("non-inverting-amp", "P2", 1e-3, 2e-3).peak(), 0.5 * 10, 0.01);
    NEAR(seen("difference-amp", "P2", 0.02, 0.02).peak(), 0.05 * 100 / 10, 0.002);  // the 2 V hum of both inputs is gone
    NEAR(seen("integrator", "P2", 5e-3, 2e-3).peak(), 2.5, 0.01);
    NEAR(seen("precision-rectifier", "P3", 2e-3, 2e-3).mean, 0.2 * 2 / kPi, 0.001);
    const Seen loop = seen("voltage-to-current", "P2", 0.02, 0.04);
    NEAR(loop.lo, 1.0 / 250, 2e-5); NEAR(loop.hi, 5.0 / 250, 2e-5);                 // 4 to 20 mA
    const Seen follower = seen("emitter-follower", "P2", 5e-3, 2e-3);
    CHECK_MSG(follower.peak() / 2 > 0.93 && follower.peak() / 2 < 1, std::to_string(follower.peak()));
}

TEST(known_filters) {
    const double f = 1 / (2 * kPi * 10e3 * 10e-9);                                  // where both RC filters are at 1 / sqrt 2
    NEAR(seen("rc-filters", "P1", 2e-3, 5e-3).peak(), 1 / std::sqrt(1 + 1600 * 1600 / (f * f)), 0.003);
    NEAR(seen("rc-filters", "P2", 2e-3, 5e-3).peak(), 1 / std::sqrt(1 + f * f / (1600 * 1600)), 0.003);
    NEAR(seen("band-pass", "P2", 5e-3, 5e-3).peak(), 4 / kPi, 0.015);               // the first harmonic of a square wave
    NEAR(seen("lc-low-pass", "P2", 1e-5, 1e-5).peak(), 4 / kPi / 2 / std::sqrt(1 + std::pow(0.8, 6)), 0.008);   // Butterworth, 3rd order
    NEAR(seen("state-variable", "P2", 0.01, 5e-3).peak(), 1, 0.02);
}

TEST(known_oscillators) {
    NEAR(seen("function-generator", "P1", 5e-3, 0.02).hertz, 20e3 / (4 * 10e3 * 10e3 * 47e-9), 8);
    NEAR(seen("function-generator", "P2", 5e-3, 0.02).peak(), 10.0 * 10 / 20, 0.08);
    NEAR(seen("phase-shift", "P1", 0.1, 0.02).hertz, 1 / (2 * kPi * 10e3 * 10e-9 * std::sqrt(6.0)), 13);
    NEAR(seen("colpitts", "P2", 1e-4, 2e-5).hertz, 1 / (2 * kPi * std::sqrt(100e-6 / (1 / 1e-9 + 1 / 1e-9 + 1 / 10e-9))), 7e3);
    NEAR(seen("555-monostable", "P2", 0, 1).above * 0.25, std::log(3.0) * 100e3 * 1e-6, 0.004);   // 110 ms in every 250
}

TEST(known_logic) {
    NEAR(seen("three-phase", "P2", 5e-3, 0.02).hertz, seen("three-phase", "P1", 5e-3, 0.02).hertz / 6, 1);
    NEAR(seen("digital-pwm", "P2", 5e-3, 2e-3).mean, 5 * 5.0 / 16, 0.01);           // 5 of the 16 steps
    CHECK(seen("full-adder", "P1", 0, 0.01).hi == 5);
}

TEST(known_measuring) {
    NEAR(seen("four-wire", "P2", 0, 0.01).mean, 1 * 0.05, 1e-5);                    // the shunt alone
    NEAR(seen("four-wire", "P1", 0, 0.01).mean, 1 * (0.2 + 0.05 + 0.2), 1e-4);      // the wires with it
}

TEST(known_radio) {
    NEAR(seen("antenna-match", "P2", 5e-6, 2e-6).peak(), 0.5 * std::sqrt(800.0 / 50), 0.02);      // all the power there is
    const Seen mixed = seen("superhet-mixer", "P2", 5e-5, 2e-5);
    NEAR(mixed.peak(), 1e-3 / 2 * 5e3, 0.05); NEAR(mixed.hertz, 455e3, 2e3);        // the difference of both signals
}

TEST(known_stereo_radio) {   // the left ear hears the 1 kHz of the left microphone, the right one the 2 kHz of the right
    const Schematic& s = drawing("stereo-fm-radio");
    const Netlist n = buildNetlist(s);
    CHECK(n.warnings.empty());
    Simulator sim(n.circuit, s.dt);
    const long settle = std::lround(1.5e-3 / s.dt), count = std::lround(1e-3 / s.dt);   // one period of 1 kHz, two of 2 kHz
    for (long k = 0; k < settle; ++k) sim.step();
    double sums[2][2][2] = {};
    for (long k = 0; k < count; ++k) {
        sim.step();
        for (int ear = 0; ear < 2; ++ear) {
            const double v = sim.voltage(n.probes.at(ear == 0 ? "P1" : "P2"));
            for (int tone = 0; tone < 2; ++tone) {
                const double a = 2 * kPi * 1e3 * (tone + 1) * static_cast<double>(k) * s.dt;
                sums[ear][tone][0] += v * std::cos(a);
                sums[ear][tone][1] += v * std::sin(a);
            }
        }
    }
    const auto level = [&](int ear, int tone) { return 2 * std::hypot(sums[ear][tone][0], sums[ear][tone][1]) / static_cast<double>(count); };
    const double left = level(0, 0) / level(0, 1), right = level(1, 1) / level(1, 0);
    CHECK_MSG(left > 5 && right > 5, std::to_string(left) + ", " + std::to_string(right));   // at least 14 dB apart: a mono radio gives 1
    CHECK_MSG(level(0, 0) > 0.08 && level(1, 1) > 0.08, std::to_string(level(0, 0)) + " V, " + std::to_string(level(1, 1)) + " V");
}

TEST(known_switching) {
    CHECK(seen("reverse-polarity", "P2", 0, 0.05).lo > -0.01);                      // nothing gets through the wrong way round
    const Seen lamp = seen("triac-dimmer", "P2", 0.1, 0.1), mains = seen("triac-dimmer", "P1", 0.1, 0.1);
    NEAR(mains.rms, 325 / std::sqrt(2.0), 0.5);
    CHECK_MSG(lamp.rms > 180 && lamp.rms < 215, std::to_string(lamp.rms));          // dimmed, in both halves alike
    NEAR(lamp.hi, -lamp.lo, 3);
}

TEST(known_unused_outputs) {   // the outputs of a logic chip may stay open, its inputs may not
    Schematic s = drawing("led-chaser");
    CHECK(buildNetlist(s).warnings.empty());
    const Subcircuit* chip = standardLibrary().subckt("CD4017");
    CHECK(chip != nullptr);
    if (chip == nullptr) return;
    CHECK(isLogicOutput(*chip, "q7") && !isLogicOutput(*chip, "clk") && !isLogicOutput(*chip, "vdd"));
    Part open;
    open.comp.id = "X9"; open.comp.type = "X"; open.comp.model = "CD4017"; open.comp.nodes = chip->pins; open.pos = { 200, 200 };
    s.parts.push_back(open);
    const std::vector<std::string> w = buildNetlist(s).warnings;
    CHECK_MSG(!w.empty() && w[0].find("X9") != std::string::npos, w.empty() ? "no warning" : w[0]);
}

namespace {
/// What the only microcontroller of an example has sent by Serial after so many seconds.
std::string sentBy(const std::string& key, double seconds) {
    const Schematic& s = drawing(key);
    Simulator sim(buildNetlist(s).circuit, s.dt);
    for (long k = std::lround(seconds / s.dt); k > 0; --k) sim.step();
    CHECK_MSG(sim.micros().size() == 1 && sim.micros()[0].error.empty(), key);
    return sim.micros().empty() ? "" : sim.micros()[0].log;
}
}  // namespace

TEST(known_microcontrollers) {   // what the programs say: their delays, tables and numbers
    NEAR(seen("microcontroller", "P1", 0, 0.52).hertz, 10, 0.05);                     // millis() % 100 < 50
    const Seen lamp = seen("microcontroller", "P2", 0.02, 0.1);
    NEAR(lamp.hertz, 490, 3); NEAR(lamp.above, std::floor(0.3 * 1023 / 4) / 255, 0.01);   // the knob at 0.3, divided by 4
    const Seen flip = seen("push-on-push-off", "P2", 0.3, 1.2);
    NEAR(flip.hertz, 2, 0.02);                                                        // half of the button's 4 Hz
    NEAR(seen("sine-from-pwm", "P1", 0.002, 0.003).hertz, 20e3, 200);
    const Seen sine = seen("sine-from-pwm", "P2", 0.003, 0.004);                      // 20 steps of 50 us
    const double w1 = 2 * kPi * 1e3 * 47e-6, w2 = 2 * kPi * 1e3 * 47e-6, load = 2 * kPi * 1e3 * 1e3 * 4.7e-9;
    const double gain = 1 / std::hypot(1 - w1 * w2, w1 + w2 + load);                  // two RC filters, the second loading the first
    NEAR(sine.hertz, 1000, 10); NEAR(sine.peak(), 102.0 / 255 * 5 * gain, 0.12);
    NEAR(seen("heater-control", "P1", 0.42, 0.07).mean, 0.6, 0.02);                   // the wanted value, before the window opens again
    const Seen red = seen("traffic-light", "P1", 0.1, 4.9);
    NEAR(red.above, (1.1 + 1.2 + 0.2) / 4.9, 0.01);                              // on from 0 to 1.2, 2.4 to 3.6 and 4.8 on
    NEAR(seen("running-light-pic", "P2", 0, 1.3).hertz, 2.5, 0.02);                   // four places of 100 ms
    NEAR(seen("binary-counter-8051", "P1", 0, 1.5).hertz, 5, 0.05);
    NEAR(seen("shift-register", "P4", 0.05, 1.5).hertz, 5, 0.05);
    const Seen night = seen("dimming-lamp", "P2", 0.02, 0.05);
    NEAR(night.above, (255 - 255 * 511.0 / 700) / 255, 0.02);                         // 10 lux: the sensor is as large as R1
    const Seen wave = seen("waves-from-pins", "P1", 0.002, 0.01);
    NEAR(wave.hertz, 1000, 10); NEAR(wave.hi, 3.3 * 15 / 16, 0.05); NEAR(wave.lo, 0, 0.05);
    const Seen talk = seen("two-boards-talk", "P3", 0.02, 0.5);
    NEAR(talk.hertz, 10, 0.1);                                                        // a letter each 50 ms
    NEAR(seen("two-boards-talk", "P2", 0, 0.1).hi, 5.0 * 2000 / 3000, 0.05);          // the divider
    NEAR(seen("breathing-light", "P1", 0.255, 1.02).above, 1 - std::sqrt(0.5), 0.03);  // over the middle where the square of the level is
    NEAR(seen("fan-speed", "P2", 0.5, 0.1).mean, 3.3 * 127 / 255, 0.02);              // 3000 of 6000 turns
    CHECK_MSG(sentBy("fan-speed", 0.45).find("3000 rpm") != std::string::npos, sentBy("fan-speed", 0.45));
    const std::string text = sentBy("thermometer", 0.5);
    CHECK_MSG(text.rfind("Thermometer", 0) == 0 && (text.find("25.0 C") != std::string::npos || text.find("24.9 C") != std::string::npos), text);
}
