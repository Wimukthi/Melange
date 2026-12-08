// src/core/sch_examples_b.cpp - the last five built-in examples and the examples() registry.
#include "sch_examples.h"

#include "sch_layout.h"

#include <algorithm>
#include <cstdio>

#include <utility>

namespace ohm::detail {

namespace {

Example make(const char* key, const char* name, const char* description) {
    Example e;
    e.key = key;
    e.name = name;
    e.description = description;
    return e;
}

/// Q1 amplifies a small AC signal; the output comes from the collector through C2.
Example ceAmp() {
    Example e = make("ce-amp", "Common-emitter amplifier",
                     "Q1 amplifies the small input signal: the probe shows the inverted, enlarged output. "
                     "Change R3 to change the gain, or R1 and R2 to move the bias point.");
    Layout lay(e.schematic);
    e.schematic.dt = 2e-6;
    e.schematic.secondsPerDiv = 1e-3;
    Part& v1 = lay.comp("V1", Kind::V, 0, 0, 1);
    v1.comp.wave = {Wave::Type::DC, 12, 0, 1000, 0, 0.5};
    Part& v2 = lay.comp("V2", Kind::V, -6, 0, 1);
    v2.comp.wave = {Wave::Type::Sine, 0, 0.02, 1000, 0, 0.5};
    Part& c1 = lay.comp("C1", Kind::C, 4, 0);
    c1.comp.value = 1e-4;
    c1.comp.ic = -2.75;  // pre-biased: the base sits at its working point from the first step
    Part& r1 = lay.comp("R1", Kind::R, 6, -5, 1);
    r1.comp.value = 68000;
    Part& r2 = lay.comp("R2", Kind::R, 6, 4, 1);
    r2.comp.value = 22000;
    Part& q1 = lay.comp("Q1", Kind::NPN, 16, 0);
    q1.comp.beta = 200;
    Part& r3 = lay.comp("R3", Kind::R, 17, -5, 1);
    r3.comp.value = 1500;
    Part& r4 = lay.comp("R4", Kind::R, 17, 5, 1);
    r4.comp.value = 1000;
    Part& c3 = lay.comp("C3", Kind::C, 21, 5, 1);
    c3.comp.value = 1e-4;
    c3.comp.ic = 2.1;
    Part& c2 = lay.comp("C2", Kind::C, 21, 0);
    c2.comp.value = 1e-4;
    c2.comp.ic = 9;
    Part& r5 = lay.comp("R5", Kind::R, 25, 0);
    r5.comp.value = 10000;
    lay.ground("GND1", 10, 10);
    lay.ground("GND2", -6, 4);
    lay.probe("P1", 23, -4);
    // The supply rail and the ground rail.
    lay.wire({0, -2}, {0, -8});
    lay.wire({0, -8}, {20, -8});
    lay.wire({0, 8}, {27, 8});
    // The bias divider and the input coupling.
    lay.wire({6, -7}, {6, -8});
    lay.wire({6, -3}, {6, 0});
    lay.wire({6, 2}, {6, 0});
    lay.wire({6, 6}, {6, 8});
    lay.wire({6, 0}, {14, 0});
    lay.wire({-6, -2}, {-6, 0});
    lay.wire({-6, 0}, {2, 0});
    lay.wire({-6, 2}, {-6, 4});
    // The collector, the emitter and the output.
    lay.wire({17, -7}, {17, -8});
    lay.wire({17, -3}, {17, -2});
    lay.wire({19, 0}, {19, -2});
    lay.wire({20, -2}, {17, -2});
    lay.wire({27, 0}, {27, 8});
    lay.wire({17, 2}, {17, 3});
    lay.wire({17, 7}, {17, 8});
    lay.wire({21, 3}, {17, 3});
    lay.wire({21, 7}, {21, 8});
    lay.wire({10, 8}, {10, 10});
    lay.wire({0, 2}, {0, 8});
    lay.wire({23, 0}, {23, -4});
    return e;
}

/// Two transistors take turns switching; C1's initial voltage makes them start by themselves.
Example astable() {
    Example e = make("astable", "Astable multivibrator",
                     "Two transistors take turns switching on and off: the probe shows one collector jumping "
                     "between the rails. Change C1, C2, R3 or R4 to change the speed.");
    Layout lay(e.schematic);
    e.schematic.dt = 1e-7;
    e.schematic.secondsPerDiv = 2e-3;
    Part& v1 = lay.comp("V1", Kind::V, 0, 0, 1);
    v1.comp.wave = {Wave::Type::DC, 9, 0, 1000, 0, 0.5};
    Part& q1 = lay.comp("Q1", Kind::NPN, 8, 0);
    q1.comp.beta = 200;
    Part& q2 = lay.comp("Q2", Kind::NPN, 20, 0);
    q2.comp.beta = 200;
    Part& r1 = lay.comp("R1", Kind::R, 9, -6, 1);
    r1.comp.value = 2200;
    Part& r2 = lay.comp("R2", Kind::R, 22, -6, 1);
    r2.comp.value = 2200;
    Part& r3 = lay.comp("R3", Kind::R, 3, -4, 1);
    r3.comp.value = 10000;
    Part& r4 = lay.comp("R4", Kind::R, 18, -6, 1);
    r4.comp.value = 10000;
    Part& c1 = lay.comp("C1", Kind::C, 13, -1);
    c1.comp.value = 2.2e-7;
    c1.comp.ic = 9;  // the unsymmetrical start: one capacitor is charged, so the circuit oscillates
    Part& c2 = lay.comp("C2", Kind::C, 13, -5);
    c2.comp.value = 2.2e-7;
    lay.ground("GND1", 12, 10);
    lay.probe("P1", 25, -2);
    // The supply rail, the ground rail and the two emitters.
    lay.wire({0, -2}, {0, -8});
    lay.wire({0, -8}, {24, -8});
    lay.wire({0, 8}, {24, 8});
    lay.wire({9, 2}, {9, 8});
    lay.wire({21, 2}, {21, 8});
    lay.wire({0, 2}, {0, 8});
    lay.wire({12, 8}, {12, 10});
    // The collector loads and the base feeds.
    lay.wire({9, -4}, {9, -2});
    lay.wire({22, -4}, {21, -4});
    lay.wire({21, -4}, {21, -2});
    lay.wire({3, -6}, {3, -8});
    lay.wire({3, -2}, {6, -2});
    lay.wire({6, -2}, {6, 0});
    lay.wire({18, -4}, {18, 0});
    // The coupling capacitors.
    lay.wire({9, -2}, {11, -2});
    lay.wire({11, -2}, {11, -1});
    lay.wire({15, -1}, {18, -1});
    lay.wire({18, -1}, {18, 0});
    lay.wire({11, -5}, {11, -3});
    lay.wire({11, -3}, {6, -3});
    lay.wire({6, -3}, {6, -2});
    lay.wire({15, -5}, {15, -3});
    lay.wire({15, -3}, {21, -3});  // over R4's pin, which sits at (18, -4): crossing wires do not join
    // The probe watches the second collector.
    lay.wire({21, -2}, {25, -2});
    return e;
}

/// The buck converter: an NMOS switches the supply into an LC filter.
Example buck() {
    Example e = make("buck", "Buck converter",
                     "The transistor switches the 12 V supply into the LC filter: the probe shows the smoothed "
                     "output near 6 V. Change the duty or the frequency of V2 to see the output follow.");
    Layout lay(e.schematic);
    e.schematic.dt = 4e-6;
    e.schematic.secondsPerDiv = 5e-3;
    Part& v1 = lay.comp("V1", Kind::V, 0, 0, 1);
    v1.comp.wave = {Wave::Type::DC, 12, 0, 1000, 0, 0.5};
    Part& v2 = lay.comp("V2", Kind::V, -4, -6, 1);
    v2.comp.wave = {Wave::Type::Square, 6, 6, 20000, 0, 0.5};
    Part& m1 = lay.comp("M1", Kind::NMOS, 6, -6);
    m1.comp.vth = 2;
    m1.comp.kp = 0.1;
    Part& d1 = lay.comp("D1", Kind::D, 7, 0, 3);
    d1.comp.is = 1e-8;
    Part& l1 = lay.comp("L1", Kind::L, 10, -4);
    l1.comp.value = 2.2e-3;
    Part& c1 = lay.comp("C1", Kind::C, 14, -4, 1);
    c1.comp.value = 4.7e-4;
    Part& r1 = lay.comp("R1", Kind::R, 18, 0, 1);
    r1.comp.value = 10;
    lay.ground("GND1", 10, 8);
    lay.ground("GND2", 0, 4);
    lay.probe("P1", 20, -4);
    // The supply rail, the ground rail and the source connections.
    lay.wire({0, -2}, {0, -8});
    lay.wire({0, -8}, {16, -8});
    lay.wire({-4, 4}, {18, 4});
    // The gate drive, the switch node and the output.
    lay.wire({-4, -8}, {-4, -6});
    lay.wire({-4, -6}, {4, -6});
    lay.wire({-4, -4}, {-4, 4});
    lay.wire({7, -4}, {8, -4});
    lay.wire({7, -2}, {7, -4});
    lay.wire({7, 2}, {7, 4});
    lay.wire({12, -4}, {18, -4});
    lay.wire({14, -6}, {14, -4});
    lay.wire({14, -2}, {14, 4});
    lay.wire({18, -2}, {18, -4});
    lay.wire({18, 2}, {18, 4});
    lay.wire({18, -4}, {20, -4});
    lay.wire({10, 4}, {10, 8});
    lay.wire({0, 2}, {0, 4});
    return e;
}

/// The Sallen-Key low-pass: the op-amp buffers the RC ladder.
Example sallenKey() {
    Example e = make("sallen-key", "Sallen-Key low-pass",
                     "The op-amp buffers an RC ladder: frequencies above about 1.6 kHz are attenuated. "
                     "Change R1, R2, C1 or C2 to change the cutoff frequency.");
    Layout lay(e.schematic);
    e.schematic.dt = 2e-6;
    e.schematic.secondsPerDiv = 2e-3;
    Part& v1 = lay.comp("V1", Kind::V, 0, 0, 1);
    v1.comp.wave = {Wave::Type::Sine, 0, 2, 5000, 0, 0.5};
    Part& r1 = lay.comp("R1", Kind::R, 6, -4);
    r1.comp.value = 10000;
    Part& r2 = lay.comp("R2", Kind::R, 12, -4);
    r2.comp.value = 10000;
    Part& c1 = lay.comp("C1", Kind::C, 8, -1, 1);
    c1.comp.value = 1e-8;
    Part& c2 = lay.comp("C2", Kind::C, 14, -1, 1);
    c2.comp.value = 1e-8;
    lay.comp("U1", Kind::OpAmp, 20, 0);
    Part& r3 = lay.comp("R3", Kind::R, 20, 6, 1);
    r3.comp.value = 10000;
    lay.ground("GND1", 0, 4);
    lay.ground("GND2", 14, 3);
    lay.ground("GND3", 20, 10);
    lay.probe("P1", 27, 0);
    // The RC ladder.
    lay.connect(v1, 0, r1, 0);
    lay.connect(r1, 1, r2, 0);
    lay.wire({8, -3}, {8, -4});
    lay.wire({14, -4}, {14, -3});
    // C1 feeds the R1-R2 junction back to the output; C2 takes the op-amp input to ground.
    lay.wire({8, 1}, {8, 4});
    lay.wire({8, 4}, {23, 4});
    lay.wire({23, 4}, {23, 0});
    lay.wire({14, -4}, {16, -4});
    lay.wire({16, -4}, {16, 1});
    lay.wire({16, 1}, {17, 1});
    // The op-amp: the output feeds the inverting input, the output drives the load and the probe.
    lay.wire({17, -1}, {17, -3});
    lay.wire({17, -3}, {23, -3});
    lay.wire({23, -3}, {23, 0});
    lay.wire({23, 0}, {27, 0});
    lay.wire({20, 8}, {20, 10});
    lay.wire({0, 2}, {0, 4});
    lay.wire({14, 1}, {14, 3});
    return e;
}

/// Two diodes clip the sine at about +-0.7 V.
Example diodeClipper() {
    Example e = make("diode-clipper", "Diode clipper",
                     "The two diodes clip the sine at about 0.7 V: the probe shows the flattened tops. "
                     "Change R1 to change the current, or the source frequency to see it.");
    Layout lay(e.schematic);
    e.schematic.dt = 2e-6;
    e.schematic.secondsPerDiv = 2e-3;
    Part& v1 = lay.comp("V1", Kind::V, 0, 0, 1);
    v1.comp.wave = {Wave::Type::Sine, 0, 5, 1000, 0, 0.5};
    Part& r1 = lay.comp("R1", Kind::R, 8, -4);
    r1.comp.value = 1000;
    lay.comp("D1", Kind::D, 12, -2, 3);
    lay.comp("D2", Kind::D, 16, -2, 1);
    lay.ground("GND1", 14, 4);
    lay.ground("GND2", 0, 4);
    lay.probe("P1", 20, -4);
    lay.connect(v1, 0, r1, 0);
    lay.wire({10, -4}, {20, -4});
    lay.wire({12, 0}, {12, 2});
    lay.wire({12, 2}, {16, 2});
    lay.wire({16, 0}, {16, 2});
    lay.wire({14, 2}, {14, 4});
    lay.wire({0, 2}, {0, 4});
    return e;
}

}  // namespace

void addAmplifierExamples(std::vector<Example>& out) {
    out.push_back(ceAmp());
    out.push_back(astable());
    out.push_back(buck());
    out.push_back(sallenKey());
    out.push_back(diodeClipper());
}

}  // namespace ohm::detail

namespace ohm {

namespace {

void debugTrace(const Example& e) {
    auto n = buildNetlist(e.schematic);
    Simulator s(n.circuit, e.schematic.dt);
    const std::string node = n.probes.begin()->second;
    std::vector<std::string> nodes;
    for (auto& [id, v] : n.pinNodes)
        if (id == "Q1" || id == "Q2")
            for (size_t k = 0; k < v.size(); ++k) nodes.push_back(id + "[" + std::to_string(k) + "]=" + v[k]);
    const int N = static_cast<int>(std::min(400000.0, e.schematic.secondsPerDiv * 20 / e.schematic.dt));
    std::printf("DEBUG %s nodes:", e.key.c_str());
    for (auto& x : nodes) std::printf(" %s", x.c_str());
    std::printf("\n");
    auto dump = [&]() {
        std::printf("  t=%.6f probe=%.4f", s.time(), s.voltage(node));
        for (auto& [id, v] : n.pinNodes)
            if (id == "Q1" || id == "Q2")
                for (size_t k = 0; k < v.size(); ++k)
                    if (v[k] != "0") std::printf(" %s=%.4f", (id + std::to_string(k)).c_str(), s.voltage(v[k]));
        std::printf("\n");
    };
    dump();
    for (int i = 0; i < N; ++i) {
        try {
            s.step();
        } catch (const CircuitError& err) {
            std::printf("  FAILED at step %d (t~%.6f): %s\n", i + 1, (i + 1) * e.schematic.dt, err.what());
            for (auto& [id, v] : n.pinNodes)
                for (size_t k = 0; k < v.size(); ++k)
                    std::printf("    %s.%d[%s] = %.6f\n", id.c_str(), (int) k, v[k].c_str(), s.voltage(v[k]));
            return;
        }
        if (i < 2000 ? (i + 1) % 50 == 0 : (i + 1) % 500 == 0) dump();
    }
}

}  // namespace

const std::vector<Example>& examples() {
    static const std::vector<Example> e = [] {
        std::vector<Example> v;
        detail::addBasicExamples(v);
        detail::addAmplifierExamples(v);
        for (const Example& x : v)
            if (x.key == "astable" || x.key == "ce-amp") debugTrace(x);
        return v;
    }();
    return e;
}

}  // namespace ohm