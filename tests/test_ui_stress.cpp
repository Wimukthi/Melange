// tests/test_ui_stress.cpp - Real mode's magic smoke: a part over its rating is reported once, one at its burning point
// for a whole screen burns out and opens, and Replace puts a new one in.
#include "../src/app/app.h"
#include "../src/app/engine.h"
#include "../src/core/sch_file.h"
#include "check.h"
#include <cmath>
using namespace ohm;
namespace {
/// 10 V across R1 (and, with a diode, an LED in series): 1 W in a 0.25 W resistor.
Schematic loop(double ohms, bool real = true) {
    Schematic s = loadSchematic("Melange 2\ntitle t\ndt 1e-05\ndiv 0.002\npart V1 V 0 0 1 offset=10\npart R1 R 4 -2 0 value=" +
                                std::to_string(ohms) + "\nground G1 0 2 0\nwire 0 -2 2 -2\nwire 6 -2 6 2\nwire 6 2 0 2\nend\n");
    s.real = real;
    std::vector<std::string> w;
    s.realKinds = readRealKinds("[R: Metal film 1/4 W]\ndefault = yes\npower = 0.25\n[V: Bench supply]\ndefault = dc\namps = 3\n", w);
    return s;
}
}  // namespace

TEST(stress_burns_out) {
    Engine eng;
    eng.restart(loop(100));
    CHECK(eng.error().empty());
    eng.simulate(0.005);
    const PartStress* s = eng.stressOf("R1");
    CHECK(s != nullptr && !s->burnt && s->what == "power" && s->ratio > 1 && s->ratio < 2);
    std::vector<PartStress> ev = eng.takeStressEvents();
    CHECK(ev.size() == 1 && ev[0].id == "R1" && !ev[0].burnt);
    CHECK(std::abs(eng.current("R1") - 0.1) < 1e-3);
    eng.simulate(0.06);   // at twice its rating for a screen (20 ms): it burns
    s = eng.stressOf("R1");
    CHECK(s->burnt && std::abs(s->value - 1.0) < 0.15 && s->rating == 0.25);
    ev = eng.takeStressEvents();
    CHECK(ev.size() == 1 && ev[0].burnt);
    CHECK(std::abs(eng.current("R1")) < 1e-6);   // open
    eng.update([] { Component c = loop(100).parts[1].comp; c.set("value", 1000); return c; }());   // a new value while burnt
    eng.simulate(0.002);
    CHECK(std::abs(eng.current("R1")) < 1e-6);
    eng.replace("R1");   // a new one, with the value set meanwhile
    eng.simulate(0.002);
    CHECK(!eng.stressOf("R1")->burnt && std::abs(eng.current("R1") - 0.01) < 1e-4);
    eng.simulate(0.1);
    CHECK(!eng.stressOf("R1")->burnt && eng.takeStressEvents().empty());
}

TEST(stress_within_rating_and_ideal) {
    Engine eng;
    eng.restart(loop(1000));   // 0.1 W: 40 % of the rating
    eng.simulate(0.1);
    const PartStress* s = eng.stressOf("R1");
    CHECK(s != nullptr && !s->burnt && std::abs(s->ratio - 0.4) < 0.02);
    CHECK(eng.takeStressEvents().empty());
    const PartStress* v = eng.stressOf("V1");   // the supply: 10 mA of 3 A, never burns
    CHECK(v != nullptr && !v->canBurn && v->what == "current" && v->ratio < 0.01);
    eng.restart(loop(10, false));   // Ideal mode: nothing is rated
    eng.simulate(0.1);
    CHECK(eng.stress().empty() && eng.stressOf("R1") == nullptr);
}

TEST(stress_led_without_resistor) {   // the classic: an LED straight across a supply
    Schematic s = loadSchematic("Melange 2\ntitle t\ndt 1e-05\ndiv 0.002\npart V1 V 0 0 1 offset=5\n"
                                "part D1 D 4 -2 0 is=7.01e-18 n=2 rs=3 model=LED-RED\nground G1 0 2 0\n"
                                "wire 0 -2 2 -2\nwire 6 -2 6 2\nwire 6 2 0 2\nend\n");
    s.real = true;
    std::vector<std::string> w;
    s.realKinds = readRealKinds("[D: Small-signal diode]\ndefault = yes\namps = 0.2\n[D: LED]\nmodels = LED*\namps = 0.03\n", w);
    Engine eng;
    eng.restart(s);
    CHECK(eng.error().empty());
    eng.simulate(0.1);
    const PartStress* d = eng.stressOf("D1");
    CHECK(d != nullptr && d->burnt && d->what == "current" && d->rating == 0.03);
    CHECK_MSG(std::abs(eng.current("D1")) < 1e-6, std::to_string(eng.current("D1")) + " " + std::to_string(d->value));
}

TEST(stress_transistor_burns_open) {   // collector straight to 10 V, base through 1k: far over 200 mA, then open
    Schematic s = loadSchematic("Melange 2\ntitle t\ndt 1e-05\ndiv 0.002\npart V1 V 0 0 1 offset=10\n"
                                "part R1 R 4 -2 0 value=1000\npart Q1 NPN 8 0 0 beta=100\nground G1 0 2 0\n"
                                "wire 0 -2 2 -2\nwire 6 -2 6 0\nwire 0 -2 0 -6\nwire 0 -6 9 -6\nwire 9 -6 9 -2\n"
                                "wire 9 2 9 4\nwire 9 4 0 4\nwire 0 4 0 2\nend\n");
    s.real = true;
    std::vector<std::string> w;
    s.realKinds = readRealKinds("[NPN: Small-signal]\ndefault = yes\namps = 0.2\npower = 0.625\n", w);
    Engine eng;
    eng.restart(s);
    CHECK_MSG(eng.error().empty(), eng.error());
    eng.simulate(0.1);
    const PartStress* q = eng.stressOf("Q1");
    CHECK(q != nullptr && q->burnt);
    CHECK_MSG(eng.error().empty(), eng.error());
    CHECK_MSG(std::abs(eng.current("Q1")) < 1e-6, std::to_string(eng.current("Q1")));
}

namespace {
/// An RC low-pass driven by a 100 Hz square wave: tau = 1 ms, so the capacitor's charge curve shows R and C.
Schematic rc(bool ghosts) {
    Schematic s = loadSchematic("Melange 2\ntitle t\ndt 1e-05\ndiv 0.002\n"
        "part V1 V 0 0 1 amplitude=5 duty=0.5 freq=100 offset=5 per=0.001 phase=0 pw=5e-04 repeat=0 td=0 tf=1e-06 theta=0 tr=1e-06 v1=0 v2=1 wave=2\n"
        "part R1 R 6 -8 0 value=1000\npart C1 C 12 0 1 value=1e-06\nground GND1 0 4 0\nground GND2 12 4 0\nprobe P1 16 -2 0\n"
        "wire 0 -2 0 -8\nwire 0 -8 4 -8\nwire 8 -8 12 -8\nwire 12 -8 12 -2\nwire 12 -2 16 -2\nwire 0 2 0 4\nwire 12 2 12 4\nend\n");
    s.real = true;
    s.ghosts = ghosts;
    std::vector<std::string> w;
    s.realKinds = readRealKinds("[R: Carbon]\ndefault = yes\ntol = 0.05\n[C: Electrolytic]\ndefault = yes\ntol = 0.2\n", w);
    return s;
}
}  // namespace

TEST(ghosts_spread_by_tolerance) {
    CHECK(loadSchematic(saveSchematic(rc(true))).ghosts && !loadSchematic(saveSchematic(rc(false))).ghosts);
    Engine eng;
    eng.restart(rc(true));
    CHECK(eng.error().empty());
    eng.simulate(0.05);
    const std::vector<Curve> cs = eng.scope();
    CHECK(cs.size() == 1 && cs[0].ghosts.size() == 8);
    // Each ghost differs from the real run, but by no more than the tolerances allow: RC within 0.95*0.8 .. 1.05*1.2.
    // At 0.5 ms into a charge (the capacitor from ~0), v = 10 (1 - exp(-t/RC)) roughly, so the spread is bounded.
    double most = 0;
    for (const std::vector<Curve::Point>& g : cs[0].ghosts) {
        CHECK(g.size() == cs[0].points.size());
        double diff = 0;
        for (size_t i = 0; i < g.size(); ++i) diff = std::max(diff, std::abs((g[i].lo + g[i].hi) - (cs[0].points[i].lo + cs[0].points[i].hi)) / 2);
        CHECK(diff > 1e-3 && diff < 2.0);
        most = std::max(most, diff);
    }
    CHECK(most > 0.1);   // a 20 % capacitor shows
    // The same spreads at every restart; a value change carries over with each ghost's factor.
    Engine again;
    again.restart(rc(true));
    again.simulate(0.05);
    CHECK(std::abs(again.scope()[0].ghosts[3].back().hi - cs[0].ghosts[3].back().hi) < 1e-9);
    Component r = rc(true).parts[1].comp;
    r.set("value", 1);   // R1 to 1 Ohm: everything follows the square wave closely
    eng.update(r);
    eng.simulate(0.02);
    for (const std::vector<Curve::Point>& g : eng.scope()[0].ghosts) CHECK(std::abs(g.back().hi - eng.scope()[0].points.back().hi) < 0.05);
    const ScopeCapture cap = eng.capture();   // the memory a stopped scope zooms through keeps them too
    CHECK(cap.ghosts.size() == 1 && cap.ghosts[0].size() == 8 && cap.ghosts[0][0].size() == cap.data[0].size());
    CHECK(curvesOf(cap, cap.t0, cap.span)[0].ghosts.size() == 8);
    // Off, or in Ideal mode, or with no tolerances: none.
    eng.restart(rc(false));
    eng.simulate(0.01);
    CHECK(eng.scope()[0].ghosts.empty());
    Schematic ideal = rc(true);
    ideal.real = false;
    eng.restart(ideal);
    eng.simulate(0.01);
    CHECK(eng.scope()[0].ghosts.empty());
    Schematic exact = rc(true);
    std::vector<std::string> w;
    exact.realKinds = readRealKinds("[R: Exact]\ndefault = yes\n", w);
    eng.restart(exact);
    eng.simulate(0.01);
    CHECK(eng.scope()[0].ghosts.empty());
}
