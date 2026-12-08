// src/core/sch_examples_a.cpp - the first five built-in examples.
#include "sch_examples.h"

#include "sch_layout.h"

namespace ohm::detail {

namespace {

Example make(const char* key, const char* name, const char* description) {
    Example e;
    e.key = key;
    e.name = name;
    e.description = description;
    return e;
}

/// A square wave charges and discharges a capacitor through a resistor.
Example rcCharge() {
    Example e = make("rc-charge", "RC charging",
                     "A square wave charges and discharges the capacitor through the resistor - the probe "
                     "shows the exponential curves. Change R1 or C1 to change the time constant.");
    Layout lay(e.schematic);
    e.schematic.dt = 1e-5;
    e.schematic.secondsPerDiv = 2e-3;
    Part& v1 = lay.comp("V1", Kind::V, 0, 0, 1);
    v1.comp.wave = {Wave::Type::Square, 5, 5, 100, 0, 0.5};
    Part& r1 = lay.comp("R1", Kind::R, 6, -8);
    r1.comp.value = 1000;
    Part& c1 = lay.comp("C1", Kind::C, 12, 0, 1);
    c1.comp.value = 4.7e-6;
    Part& gnd1 = lay.ground("GND1", 0, 4);
    Part& gnd2 = lay.ground("GND2", 12, 4);
    Part& p1 = lay.probe("P1", 16, -2);
    lay.connect(v1, 0, r1, 0);  // up from the source, then along the top to R1
    lay.connect(r1, 1, c1, 0);  // over the top and down into the capacitor
    lay.connect(c1, 0, p1, 0);  // the probe watches the capacitor
    lay.connect(v1, 1, gnd1, 0);
    lay.connect(c1, 1, gnd2, 0);
    return e;
}

/// The step of a DC source rings a series RLC circuit.
Example rlcRinging() {
    Example e = make("rlc-ringing", "RLC ringing",
                     "Press Run: the 10 V step rings the series RLC circuit and the probe shows the damped "
                     "oscillation on the capacitor. Change R1 to change the damping, or L1 and C1 the frequency.");
    Layout lay(e.schematic);
    e.schematic.dt = 2e-6;
    e.schematic.secondsPerDiv = 5e-4;
    Part& v1 = lay.comp("V1", Kind::V, 0, 0, 1);
    v1.comp.wave = {Wave::Type::DC, 10, 0, 1000, 0, 0.5};
    Part& r1 = lay.comp("R1", Kind::R, 6, -8);
    r1.comp.value = 10;
    Part& l1 = lay.comp("L1", Kind::L, 12, -8);
    l1.comp.value = 0.01;
    Part& c1 = lay.comp("C1", Kind::C, 18, 0, 1);
    c1.comp.value = 1e-6;
    Part& gnd1 = lay.ground("GND1", 0, 4);
    Part& gnd2 = lay.ground("GND2", 18, 4);
    Part& p1 = lay.probe("P1", 22, -2);
    lay.connect(v1, 0, r1, 0);
    lay.connect(r1, 1, l1, 0);
    lay.connect(l1, 1, c1, 0);
    lay.connect(c1, 0, p1, 0);
    lay.connect(v1, 1, gnd1, 0);
    lay.connect(c1, 1, gnd2, 0);
    return e;
}

/// One diode passes the positive half-cycles of a sine to a resistive load.
Example halfWave() {
    Example e = make("half-wave", "Half-wave rectifier",
                     "The diode passes only the positive half-cycles: the probe shows the rectified voltage "
                     "across R1. Change the source frequency or R1 to see what happens.");
    Layout lay(e.schematic);
    e.schematic.dt = 2e-6;
    e.schematic.secondsPerDiv = 2e-4;
    Part& v1 = lay.comp("V1", Kind::V, 0, 0, 1);
    v1.comp.wave = {Wave::Type::Sine, 0, 5, 500, 0, 0.5};
    Part& d1 = lay.comp("D1", Kind::D, 8, -4);
    d1.comp.is = 2.5e-9;
    d1.comp.n = 1;
    Part& r1 = lay.comp("R1", Kind::R, 16, 0, 1);
    r1.comp.value = 1000;
    Part& gnd1 = lay.ground("GND1", 0, 4);
    Part& gnd2 = lay.ground("GND2", 16, 4);
    Part& p1 = lay.probe("P1", 20, -2);
    lay.connect(v1, 0, d1, 0);  // up from the source, then to the anode
    lay.connect(d1, 1, r1, 0);  // from the cathode over and down into the load
    lay.connect(r1, 0, p1, 0);
    lay.connect(r1, 1, gnd2, 0);
    lay.connect(v1, 1, gnd1, 0);
    return e;
}

/// Four diodes steer both half-cycles of a sine through a load.
Example bridge() {
    Example e = make("bridge", "Bridge rectifier",
                     "Four diodes steer both half-cycles through the load: the probe shows the rectified "
                     "output. Change the source frequency or R1 to see the effect.");
    Layout lay(e.schematic);
    e.schematic.dt = 2e-6;
    e.schematic.secondsPerDiv = 2e-3;
    Part& v1 = lay.comp("V1", Kind::V, 0, 0, 1);
    v1.comp.wave = {Wave::Type::Sine, 0, 12, 50, 0, 0.5};
    Part& d1 = lay.comp("D1", Kind::D, 8, -4, 3);
    d1.comp.is = 1e-8;
    Part& d2 = lay.comp("D2", Kind::D, 16, -4, 3);
    d2.comp.is = 1e-8;
    Part& d3 = lay.comp("D3", Kind::D, 8, 4, 3);
    d3.comp.is = 1e-8;
    Part& d4 = lay.comp("D4", Kind::D, 16, 4, 3);
    d4.comp.is = 1e-8;
    Part& r1 = lay.comp("R1", Kind::R, 24, 0, 1);
    r1.comp.value = 100;
    lay.ground("GND1", 12, 10);
    lay.probe("P1", 28, -2);
    // The ac source joins the two midpoints of the diode columns.
    lay.connect(v1, 0, d1, 0);
    lay.connect(d1, 0, d3, 1);  // one midpoint: D1's anode with D3's cathode
    lay.wire({0, 2}, {0, 7});
    lay.wire({0, 7}, {18, 7});
    lay.wire({18, 7}, {18, -2});
    lay.wire({18, -2}, {16, -2});  // the other midpoint, routed around the columns
    lay.connect(d2, 0, d4, 1);     // D2's anode with D4's cathode
    // The + rail, the load and the - rail.
    lay.wire({8, -6}, {8, -8});
    lay.wire({16, -6}, {16, -8});
    lay.wire({8, -8}, {24, -8});
    lay.wire({24, -8}, {24, -2});
    lay.wire({24, -2}, {28, -2});
    lay.wire({8, 6}, {8, 8});
    lay.wire({16, 6}, {16, 8});
    lay.wire({8, 8}, {24, 8});
    lay.wire({24, 8}, {24, 2});
    lay.wire({12, 8}, {12, 10});
    return e;
}

/// The op-amp inverting amplifier: gain -R2/R1.
Example invertingAmp() {
    Example e = make("inverting-amp", "Inverting amplifier",
                     "The op-amp inverts and doubles the input: the probe shows the output. Change R1 or R2 "
                     "to change the gain, or the source frequency to see it.");
    Layout lay(e.schematic);
    e.schematic.dt = 2e-6;
    e.schematic.secondsPerDiv = 1e-3;
    Part& v1 = lay.comp("V1", Kind::V, 0, 0, 1);
    v1.comp.wave = {Wave::Type::Sine, 0, 1, 1000, 0, 0.5};
    Part& r1 = lay.comp("R1", Kind::R, 6, 0);
    r1.comp.value = 10000;
    Part& r2 = lay.comp("R2", Kind::R, 15, -4);
    r2.comp.value = 20000;
    Part& u1 = lay.comp("U1", Kind::OpAmp, 16, 0);
    Part& gnd1 = lay.ground("GND1", 13, 4);
    Part& gnd2 = lay.ground("GND2", 0, 4);
    Part& p1 = lay.probe("P1", 23, 0);
    lay.wire({0, -2}, {2, -2});  // the source drives R1 straight into the inverting input
    lay.wire({2, -2}, {2, 0});
    lay.wire({2, 0}, {4, 0});
    lay.connect(r1, 1, u1, 2);
    lay.connect(r2, 0, u1, 2);  // the feedback resistor joins the same input
    lay.connect(r2, 1, u1, 0);  // and reaches back over the top to the output
    lay.connect(u1, 1, gnd1, 0);
    lay.connect(v1, 1, gnd2, 0);
    lay.connect(u1, 0, p1, 0);
    return e;
}

}  // namespace

void addBasicExamples(std::vector<Example>& out) {
    out.push_back(rcCharge());
    out.push_back(rlcRinging());
    out.push_back(halfWave());
    out.push_back(bridge());
    out.push_back(invertingAmp());
}

}  // namespace ohm::detail