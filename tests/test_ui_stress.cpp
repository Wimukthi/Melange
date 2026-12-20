// tests/test_ui_stress.cpp - Real mode's magic smoke: a part over its rating is reported once, one at its burning point
// for a whole screen burns out and opens, and Replace puts a new one in.
#include "../src/app/app.h"
#include "../src/app/engine.h"
#include "../src/core/sch_file.h"
#include "../src/app/app_internal.h"
#include "../src/app/engine_workers.h"
#include "check.h"
#include <atomic>
#include <cmath>
#include <functional>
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

TEST(self_heating_resistor) {   // 10 V on 100 Ohm: about 1 W, 50 degC/W, -1000 ppm/degC: it settles where R(T) and P agree
    Schematic s = loop(100);
    std::vector<std::string> w;
    s.realKinds = readRealKinds("[R: Hot]\ndefault = yes\npower = 10\ntc = -1e-3\nrth = 50\ntau = 1\n", w);
    CHECK(w.empty());
    Engine eng;
    eng.restart(s);
    eng.simulate(0.0004);
    const PartStress* r = eng.stressOf("R1");
    CHECK(r != nullptr && r->heats && std::abs(r->temp - 27) < 1);   // it starts cold
    const double cold = eng.current("R1");
    CHECK(std::abs(cold - 0.1) < 2e-4);
    eng.simulate(0.4);   // ten time constants of 40 ms (two screens)
    r = eng.stressOf("R1");
    const double i = eng.current("R1"), p = 10 * i, rr = 10 / i;
    CHECK_MSG(std::abs(r->temp - (27 + 50 * p)) < 0.6, std::to_string(r->temp) + " " + std::to_string(p));
    CHECK_MSG(std::abs(rr - 100 * (1 - 1e-3 * (r->temp - 27))) < 0.1, std::to_string(rr));
    CHECK(r->temp > 70 && i > cold * 1.04);   // hotter, so less resistance and more current
    eng.replace("R1");   // not burnt: nothing changes
    CHECK(std::abs(eng.stressOf("R1")->temp - r->temp) < 1e-9);
}

TEST(self_heating_diode_and_none) {   // a hot junction drops 1 to 3 mV/degC (here about 1.4, as SPICE has it)
    Schematic s = loadSchematic("Melange 2\ntitle t\ndt 1e-05\ndiv 0.002\npart V1 V 0 0 1 offset=5\n"
                                "part R1 R 4 -2 0 value=100\npart D1 D 8 0 1 is=1e-14 n=1\nground G1 0 2 0\n"
                                "wire 0 -2 2 -2\nwire 6 -2 8 -2\nwire 8 2 0 2\nend\n");
    s.real = true;
    std::vector<std::string> w;
    s.realKinds = readRealKinds("[R: Exact]\ndefault = yes\npower = 10\n[D: Hot]\ndefault = yes\namps = 1\nrth = 1500\ntau = 1\n", w);
    Engine eng;
    eng.restart(s);
    CHECK_MSG(eng.error().empty(), eng.error());
    eng.simulate(0.0004);
    const double vCold = eng.pinVoltage("D1", 0) - eng.pinVoltage("D1", 1);
    eng.simulate(0.4);
    const PartStress* d = eng.stressOf("D1");
    const double vHot = eng.pinVoltage("D1", 0) - eng.pinVoltage("D1", 1);
    const double rise = d->temp - 27;
    CHECK_MSG(rise > 30 && vHot < vCold - 0.0010 * rise && vHot > vCold - 0.0030 * rise,
              std::to_string(rise) + " " + std::to_string(vCold) + " " + std::to_string(vHot));
    CHECK(!eng.stressOf("R1")->heats && eng.stressOf("R1")->temp == 27);   // no rth: it stays at the air's
}

TEST(self_heating_cooks) {   // within its power rating, but 1 W at 200 degC/W is too hot for a 155 degC part
    Schematic s = loop(100);
    std::vector<std::string> w;
    s.realKinds = readRealKinds("[R: Tiny]\ndefault = yes\npower = 2\nrth = 200\ntau = 1\ntmax = 155\n", w);
    CHECK(w.empty());
    Engine eng;
    eng.restart(s);
    eng.simulate(0.3);
    const PartStress* r = eng.stressOf("R1");
    CHECK(r != nullptr && r->burnt && r->what == "temperature" && r->value > 155 && r->rating == 155);
    std::vector<PartStress> ev = eng.takeStressEvents();
    CHECK(!ev.empty() && ev.back().burnt && stressText(ev.back()).find("where it survives 155") != std::string::npos);
}

TEST(noise_thermal_and_shot) {   // the live simulation's noise against 4kTR and 2qI over the band 0 .. 1/(2 dt)
    const double k = 1.380649e-23, q = 1.602176634e-19, T = 300.15, dt = 1e-6;
    // A 1 MOhm resistor with 1 nF across: the capacitor's voltage noise is sqrt(kT/C) whatever R is (kT/C noise).
    {
        Circuit c;
        Component r; r.id = "R1"; r.type = "R"; r.nodes = { "a", "0" }; r.set("value", 1e6);
        Component cap; cap.id = "C1"; cap.type = "C"; cap.nodes = { "a", "0" }; cap.set("value", 1e-9);
        c.components = { r, cap };
        Simulator sim(c, dt);
        sim.setNoise(true, 7);
        double sum = 0, sum2 = 0;
        const int n = 200000;
        for (int i = 0; i < 5000; ++i) sim.step();   // settle (RC = 1 ms)
        for (int i = 0; i < n; ++i) { sim.step(); const double v = sim.voltage("a"); sum += v; sum2 += v * v; }
        const double rms = std::sqrt(sum2 / n - (sum / n) * (sum / n)), want = std::sqrt(k * T / 1e-9);
        CHECK_MSG(std::abs(rms / want - 1) < 0.1, std::to_string(rms) + " " + std::to_string(want));
    }
    // 1 mA from a current source through a diode into ground, the diode bypassed by a capacitor big enough to make the
    // band the RC sets (not the step) decide: v noise = sqrt(2 q I * r_d^2 / (4 r_d C)) with r_d = n Vt / I.
    {
        Circuit c;
        Component i1; i1.id = "I1"; i1.type = "I"; i1.nodes = { "0", "a" }; i1.set("offset", 1e-3);
        Component d; d.id = "D1"; d.type = "D"; d.nodes = { "a", "0" }; d.set("is", 1e-14).set("n", 1);
        Component cap; cap.id = "C1"; cap.type = "C"; cap.nodes = { "a", "0" }; cap.set("value", 1e-6);
        c.components = { i1, d, cap };
        Simulator sim(c, dt);
        sim.setNoise(true, 9);
        for (int i = 0; i < 20000; ++i) sim.step();
        double sum = 0, sum2 = 0;
        const int n = 200000;
        const double v0 = sim.voltage("a");   // around it: the squares of 0.6 V would drown the microvolts
        for (int i = 0; i < n; ++i) { sim.step(); const double v = sim.voltage("a") - v0; sum += v; sum2 += v * v; }
        const double rms = std::sqrt(sum2 / n - (sum / n) * (sum / n));
        const double rd = k * T / q / 1e-3, want = std::sqrt(2 * q * 1e-3 * rd * rd / (4 * rd * 1e-6));
        CHECK_MSG(std::abs(rms / want - 1) < 0.15, std::to_string(rms * 1e6) + " uV, want " + std::to_string(want * 1e6));
    }
    // Off: no noise at all; the same seed: the same noise.
    Circuit c;
    Component r; r.id = "R1"; r.type = "R"; r.nodes = { "a", "0" }; r.set("value", 1e3);
    Component cap; cap.id = "C1"; cap.type = "C"; cap.nodes = { "a", "0" }; cap.set("value", 1e-9);
    c.components = { r, cap };
    Simulator quiet(c, dt), a(c, dt), b(c, dt);
    a.setNoise(true, 3);
    b.setNoise(true, 3);
    for (int i = 0; i < 100; ++i) { quiet.step(); a.step(); b.step(); }
    CHECK(quiet.voltage("a") == 0 && a.voltage("a") != 0 && a.voltage("a") == b.voltage("a"));
}

TEST(workers_run_every_task) {   // every index once per batch, batch after batch, with threads and without
    for (int threads : { 0, 3, -1 }) {
        Workers w(threads);
        std::vector<std::atomic<int>> hits(37);
        const std::function<void(int)> task = [&](int i) { hits[static_cast<size_t>(i)]++; };
        for (int round = 0; round < 50; ++round) {
            w.start(37, &task);
            w.wait();
        }
        for (const auto& h : hits) CHECK(h.load() == 50);
    }
}

TEST(ghosts_threads_match_one_by_one) {   // in chunks on the workers, by frames with a budget: the same traces as one long run
    Engine a, b;
    a.restart(rc(true));
    b.restart(rc(true));
    a.simulate(0.03);
    for (int f = 0; f < 400 && b.time() < 0.03 - 1e-12; ++f) b.simulate(std::min(0.0007, 0.03 - b.time()));
    const std::vector<Curve> ca = a.scope(), cb = b.scope();
    CHECK(ca.size() == 1 && cb.size() == 1 && ca[0].ghosts.size() == 8 && cb[0].ghosts.size() == 8);
    double worst = 0;
    for (size_t g = 0; g < 8; ++g)
        for (size_t i = 0; i < ca[0].ghosts[g].size() && i < cb[0].ghosts[g].size(); ++i)
            worst = std::max(worst, std::abs(ca[0].ghosts[g][i].hi - cb[0].ghosts[g][i].hi));
    CHECK_MSG(worst < 1e-9, std::to_string(worst));
}
