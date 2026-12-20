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
