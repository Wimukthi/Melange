// src/core/sch_examples_b.cpp - the last five built-in examples and the examples() registry.
#include "sch_examples.h"

#include "sch_layout.h"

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
    Part& v2 = lay.comp("V2", Kind::V, -6, -2, 1);
    v2.comp.wave = {Wave::Type::Sine, 0, 0.02, 1000, 0, 0.5};
    Part& c1 = lay.comp("C1", Kind::C, -3, -1);
    c1.comp.value = 1e-4;
    c1.comp.ic = -2.75;  // pre-biased: the base sits at its working point from the first step
    Part& r1 = lay.comp("R1", Kind::R, 6, -5, 1);
    r1.comp.value = 68000;
    Part& r2 = lay.comp("R2", Kind::R, 6, 2, 1);
    r2.comp.value = 22000;
    Part& q1 = lay.comp("Q1", Kind::NPN, 16, 0);
    q1.comp.beta = 200;
    Part& r3 = lay.comp("R3", Kind::R, 17, -5, 1);
    r3.comp.value = 1500;
    Part& r4 = lay.comp("R4", Kind::R, 17, 5, 1);
    r4.comp.value = 1000;
    Part& c3 = lay.comp("C3", Kind::C, 13, 5, 1);
    c3.comp.value = 1e-4;
    c3.comp.ic = 2.1;
    Part& c2 = lay.comp("C2", Kind::C, 20, -2);
    c2.comp.value = 1e-4;
    c2.comp.ic = 9;
    Part& r5 = lay.comp("R5", Kind::R, 24, 2, 1);
    r5.comp.value = 10000;
    lay.ground("GND1", 10, 10);
    lay.ground("GND2", -6, 2);
    lay.probe("P1", 23, -4);
    // The supply rail and the ground rail.
    lay.wire({0, -2}, {0, -8});
    lay.wire({0, -8}, {17, -8});
    lay.wire({0, 2}, {0, 8});
    lay.wire({0, 8}, {24, 8});
    lay.wire({10, 8}, {10, 10});
    // The input coupling and the bias divider.
    lay.wire({-6, -4}, {-5, -4});
    lay.wire({-5, -4}, {-5, -1});
    lay.wire({-1, -1}, {-1, -3});
    lay.wire({-1, -3}, {14, -3});
    lay.wire({6, -7}, {6, -8});
    lay.wire({6, 0}, {6, -3});
    lay.wire({6, 4}, {6, 8});
    lay.wire({14, -3}, {14, 0});
    lay.wire({-6, 0}, {-6, 2});
    // The collector, the emitter and the output.
    lay.wire({17, -7}, {17, -8});
    lay.wire({17, -3}, {17, -2});
    lay.wire({17, 3}, {17, 2});
    lay.wire({17, 7}, {17, 8});
    lay.wire({13, 3}, {13, 2});
    lay.wire({13, 2}, {17, 2});
    lay.wire({13, 7}, {13, 8});
    // The output coupling and the load.
    lay.wire({17, -2}, {18, -2});
    lay.connect(c2, 1, r5, 0);
    lay.wire({24, 4}, {24, 8});
    lay.wire({23, -2}, {23, -4});
    return e;
}

/// Two transistors take turns switching; C1's initial voltage makes them start by themselves.
Example astable() {
    Example e = make("astable", "Astable multivibrator",
                     "Two transistors take turns switching on and off: the probe shows one collector jumping "
                     "between the rails. Change C1, C2, R3 or R4 to change the speed.");
    Layout lay(e.schematic);
    e.schematic.dt = 1e-6;
    e.schematic.secondsPerDiv = 2e-3;
    Part& v1 = lay.comp("V1", Kind::V, 0, 0, 1);
    v1.comp.wave = {Wave::Type::DC, 9, 0, 1000, 0, 0.5};
    Part& q1 = lay.comp("Q1", Kind::NPN, 8, 0);
    q1.comp.beta = 200;
    Part& q2 = lay.comp("Q2", Kind::NPN, 20, 0);
    q2.comp.beta = 200;
    Part& r1 = lay.comp("R1", Kind::R, 9, -5, 1);
    r1.comp.value = 1000;
    Part& r2 = lay.comp("R2", Kind::R, 21, -5, 1);
    r2.comp.value = 1000;
    Part& r3 = lay.comp("R3", Kind::R, 6, -5, 1);
    r3.comp.value = 47000;
    Part& r4 = lay.comp("R4", Kind::R, 24, -5, 1);
    r4.comp.value = 47000;
    Part& c1 = lay.comp("C1", Kind::C, 13, -2, 1);
    c1.comp.value = 1e-7;
    c1.comp.ic = 1;  // the unsymmetrical start: one capacitor is charged, so the circuit oscillates
    Part& c2 = lay.comp("C2", Kind::C, 17, -2, 1);
    c2.comp.value = 1e-7;
    lay.ground("GND1", 14, 10);
    lay.probe("P1", 25, -4);
    // The supply rail, the ground rail and the two emitters.
    lay.wire({0, -2}, {0, -8});
    lay.wire({0, -8}, {24, -8});
    lay.wire({0, 2}, {0, 8});
    lay.wire({0, 8}, {21, 8});
    lay.wire({9, 2}, {9, 8});
    lay.wire({21, 2}, {21, 8});
    lay.wire({14, 8}, {14, 10});
    // The collector loads and the base feeds.
    lay.wire({9, -7}, {9, -8});
    lay.wire({9, -3}, {9, -2});
    lay.wire({21, -7}, {21, -8});
    lay.wire({21, -3}, {21, -2});
    lay.wire({6, -7}, {6, -8});
    lay.wire({6, -3}, {6, 0});
    lay.wire({24, -7}, {24, -8});
    lay.wire({24, -3}, {24, 3});
    lay.wire({24, 3}, {18, 3});
    lay.wire({18, 3}, {18, 1});
    // The coupling capacitors feed across the middle; their wires cross, as textbooks draw them.
    lay.wire({9, -2}, {11, -2});
    lay.wire({11, -2}, {11, -4});
    lay.wire({11, -4}, {13, -4});
    lay.wire({13, 0}, {16, 0});
    lay.wire({16, 0}, {16, 1});
    lay.wire({16, 1}, {18, 1});
    lay.wire({18, 1}, {18, 0});
    lay.wire({17, -4}, {19, -4});
    lay.wire({19, -4}, {19, -3});
    lay.wire({19, -3}, {21, -3});
    lay.wire({17, 0}, {17, 3});
    lay.wire({17, 3}, {6, 3});
    lay.wire({6, 3}, {6, 0});
    // The probe watches the second collector.
    lay.wire({21, -2}, {25, -2});
    lay.wire({25, -2}, {25, -4});
    return e;
}

/// The buck converter: an NMOS switches the supply into an LC filter.
Example buck() {
    Example e = make("buck", "Buck converter",
                     "The transistor switches the 12 V supply into the LC filter: the probe shows the smoothed "
                     "output near 6 V. Change the duty or the frequency of V2 to see the output follow.");
    Layout lay(e.schematic);
    e.schematic.dt = 5e-7;
    e.schematic.secondsPerDiv = 2e-3;
    Part& v1 = lay.comp("V1", Kind::V, 0, 0, 1);
    v1.comp.wave = {Wave::Type::DC, 12, 0, 1000, 0, 0.5};
    Part& v2 = lay.comp("V2", Kind::V, -2, -6, 1);
    v2.comp.wave = {Wave::Type::Square, 6, 6, 20000, 0, 0.5};
    Part& m1 = lay.comp("M1", Kind::NMOS, 6, -6);
    m1.comp.vth = 2;
    m1.comp.kp = 0.1;
    Part& d1 = lay.comp("D1", Kind::D, 9, 0, 3);
    d1.comp.is = 1e-8;
    Part& l1 = lay.comp("L1", Kind::L, 12, -4);
    l1.comp.value = 2.2e-3;
    Part& c1 = lay.comp("C1", Kind::C, 16, -2, 1);
    c1.comp.value = 4.7e-4;
    Part& r1 = lay.comp("R1", Kind::R, 19, 0, 1);
    r1.comp.value = 10;
    lay.ground("GND1", 10, 6);
    lay.probe("P1", 16, -6);
    // The supply rail and the ground rail.
    lay.wire({0, -2}, {0, -9});
    lay.wire({-2, -9}, {7, -9});
    lay.wire({7, -8}, {7, -9});
    lay.wire({0, 2}, {0, 4});
    lay.wire({0, 4}, {19, 4});
    lay.wire({10, 4}, {10, 6});
    // The gate drive floats between the gate and the switch node, so the NMOS really turns on.
    lay.wire({-2, -8}, {4, -8});
    lay.wire({4, -8}, {4, -6});
    lay.wire({-2, -4}, {7, -4});
    // The switch node, the freewheel diode and the output.
    lay.wire({7, -4}, {10, -4});
    lay.wire({9, -2}, {9, -4});
    lay.wire({9, 2}, {9, 4});
    // The LC filter and the load.
    lay.wire({14, -4}, {19, -4});
    lay.wire({16, -4}, {16, -6});
    lay.wire({16, 0}, {16, 4});
    lay.wire({19, -2}, {19, -4});
    lay.wire({19, 2}, {19, 4});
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

const std::vector<Example>& examples() {
    static const std::vector<Example> e = [] {
        std::vector<Example> v;
        detail::addBasicExamples(v);
        detail::addAmplifierExamples(v);
        return v;
    }();
    return e;
}

}  // namespace ohm