// src/app/page_speed.cpp - the right panel's page about the speed of the live simulation (engine_speed.cpp): slower,
// faster, real time or as fast as possible, and what this computer reaches.
#include "page_parts.h"

#include <cmath>

namespace ohm {

void speedPage(PageRows& p, const Engine& g) {
    using Kind = SimSpeed::Kind;
    const SimSpeed s = g.speed();
    const auto is = [&](Kind k, double f) { return s.kind == k && (k == Kind::Max || std::fabs(s.factor - f) < 1e-9); };
    p.text("How fast the circuit runs while you watch it. The results are the same at every speed.");
    p.stepper("Speed", speedText(s), "speed", "page:speed|-1", "page:speed|1", "Click to type it, or press the keys , and . for slower and faster");
    p.choices("Or choose one",
              { choice("Slow motion", "page:speed|slow", is(Kind::Screen, 0.1), "Ten times slower: to follow a signal through the circuit"),
                choice("Normal", "page:speed|normal", is(Kind::Screen, 1), "One screen passes in 2 seconds, whatever its time per square"),
                choice("10 times", "page:speed|fast", is(Kind::Screen, 10), "Ten times faster: to get past a slow start"),
                choice("Real time", "page:speed|real", is(Kind::RealTime, 1), "A second of the circuit takes a second: for lamps, motors, buttons and Arduino programs"),
                choice("Fastest", "page:speed|max", is(Kind::Max, 1), "As fast as this computer can") });
    p.text(s.kind == Kind::Max        ? "The circuit runs as fast as this computer can."
           : s.kind == Kind::RealTime ? "Time in the circuit goes with the clock on the wall. The time per square does not change that."
                                      : "One screen passes in " + spaced(formatValue(2 / s.factor, "s")) + ". With less time per square you see the circuit in slower motion.");
    p.heading("Now");
    const double rate = g.reachedRate();
    if (!g.running()) return p.text("The circuit is stopped: press Run.");
    if (!(rate > 0)) return p.text("Measuring ...");
    p.text("Each second you see " + spaced(formatValue(rate, "s")) + " of the circuit: " + speedWords(rate) + ".");
    if (g.heldBack()) p.text("This circuit is too heavy for this computer to run as fast as set (" + spaced(formatValue(g.wantedRate(), "s")) + " each second). It takes longer; the results are the same.");
}

}  // namespace ohm
