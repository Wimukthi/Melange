// tests/test_sources.cpp - the PULSE, PWL and delayed, damped SIN waveforms: their values at chosen times, the PWL
// text, the SPICE reader's forms and defaults (PWL FILE= included), writing them back, and a transient that lands on
// every corner.  Against ngspice: tests/reference/src_*.cir.
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include "check.h"
#include "../src/core/spice.h"

using namespace ohm;

namespace {

bool near(double got, double want) { return std::fabs(got - want) <= 1e-12 * (1 + std::fabs(want)); }

Wave pulse() {
    Wave w;
    w.type = Wave::Type::Pulse;
    w.v1 = -1;
    w.v2 = 3;
    w.td = 1e-3;
    w.tr = 1e-4;
    w.tf = 2e-4;
    w.pw = 3e-4;
    w.per = 1e-3;
    return w;
}

}  // namespace

TEST(source_values) {
    const Wave p = pulse();
    CHECK(near(p.at(0), -1) && near(p.at(0.999e-3), -1));
    CHECK(near(p.at(1.05e-3), 1));                 // half way up
    CHECK(near(p.at(1.2e-3), 3) && near(p.at(1.5e-3), 1));   // on top, half way down
    CHECK(near(p.at(1.7e-3), -1) && near(p.at(2.05e-3), 1));   // low, then the next period
    Wave once = p;
    once.per = 0;
    CHECK(near(once.at(2.05e-3), -1));
    Wave s;
    s.type = Wave::Type::Sine;
    s.offset = 1;
    s.amplitude = 2;
    s.freq = 1e3;
    s.td = 1e-3;
    s.theta = 100;
    s.phaseDeg = 30;
    CHECK(near(s.at(0.5e-3), 1 + 2 * 0.5));        // before the delay: offset + amplitude sin(phase)
    CHECK(near(s.at(1.25e-3), 1 + 2 * std::exp(-0.025) * std::sin(3.14159265358979323846 / 2 + 3.14159265358979323846 / 6)));
    Wave l;
    l.type = Wave::Type::Pwl;
    l.points = parsePwl("0 0, 1m 5 2m 5 3m -1");
    l.td = 1e-3;
    CHECK(l.points.size() == 4 && near(l.at(0.5e-3), 0) && near(l.at(1.5e-3), 2.5) && near(l.at(3.5e-3), 2) && near(l.at(4e-3), -1) && near(l.at(9), -1));
    l.repeat = true;
    CHECK(near(l.at(1e-3 + 3e-3 + 0.5e-3), 2.5));  // the second round
    CHECK(parsePwl(formatPwl(l.points)) == l.points);
    THROWS(parsePwl("0 1 2"));
    THROWS(parsePwl("1 0 0 1"));
    THROWS(parsePwl("-1 0"));
    THROWS(parsePwl("0 x"));
}

TEST(source_reader_and_writer) {
    const SpiceDeck d = readSpice("t\nV1 a 0 PULSE(0 5 1u)\nV2 b 0 PULSE(0 5 1u 2n 3n 4u 10u)\nV3 c 0 PWL(0 0 1m 1 2m 0) R=0 TD=0.5m\n"
                                  "V4 d 0 SIN(0 1 1k 1m 50 90)\nV5 e 0 PWL(0 0 1m 1 3m -2)\nR1 a 0 1k\n.tran 10n 20u\n.end\n");
    const Wave p1 = d.circuit.components[0].wave(), p2 = d.circuit.components[1].wave();
    CHECK(p1.type == Wave::Type::Pulse && near(p1.tr, 10e-9) && near(p1.tf, 10e-9) && near(p1.pw, 20e-6) && p1.per == 0);   // ngspice's defaults
    CHECK(p2.type == Wave::Type::Pulse && near(p2.tr, 2e-9) && near(p2.tf, 3e-9) && near(p2.pw, 4e-6) && near(p2.per, 10e-6));
    const Wave l = d.circuit.components[2].wave();
    CHECK(l.type == Wave::Type::Triangle || (l.type == Wave::Type::Pwl && l.repeat && near(l.td, 0.5e-3)));
    CHECK(l.type == Wave::Type::Pwl);   // a delayed triangle stays a PWL
    const Wave s = d.circuit.components[3].wave();
    CHECK(s.type == Wave::Type::Sine && near(s.td, 1e-3) && near(s.theta, 50) && near(s.phaseDeg, 90));
    CHECK(d.circuit.components[4].wave().type == Wave::Type::Pwl && d.circuit.components[4].expr == "0 0 0.001 1 0.003 -2");
    // written and read back, every waveform the same
    const SpiceDeck back = readSpice(writeSpice(d.circuit, d.analyses, "t"));
    for (size_t k = 0; k < 5; ++k) {
        const Wave a = d.circuit.components[k].wave(), b = back.circuit.components[k].wave();
        for (double t : { 0.0, 0.3e-3, 1.1e-3, 1.7e-3, 2.6e-3, 7.3e-6, 13e-6 }) CHECK_MSG(near(a.at(t), b.at(t)), d.circuit.components[k].id);
    }
    // PWL FILE=, relative to the deck's folder
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "melange_pwl_test";
    std::filesystem::create_directories(dir);
    std::ofstream(dir / "w.csv") << "0,0\n1e-3,2\n2e-3,-1\n";
    const SpiceDeck f = readSpice("t\nV1 a 0 PWL FILE=w.csv\nR1 a 0 1\n.end\n", dir.string());
    CHECK(f.circuit.components[0].wave().points.size() == 3 && near(f.circuit.components[0].wave().at(1.5e-3), 0.5));
    std::filesystem::remove_all(dir);
    THROWS(readSpice("t\nV1 a 0 PWL FILE=nowhere.csv\nR1 a 0 1\n.end\n"));
    THROWS(readSpice("t\nV1 a 0 PULSE(0)\nR1 a 0 1\n.end\n"));
    THROWS(readSpice("t\nV1 a 0 PWL(0 0 1m)\nR1 a 0 1\n.end\n"));
    THROWS(readSpice("t\nV1 a 0 PWL(0 0 1m 1) R=1m\nR1 a 0 1\n.end\n"));
    THROWS(readSpice("t\nV1 a 0 PULSE(0 1 0 1u 1u 1m 1u)\nR1 a 0 1\n.end\n"));   // longer than its period
}

TEST(source_transient_corners) {   // a fast pulse through an RC: the result holds every corner of the source exactly
    const SpiceDeck d = readSpice("t\nV1 in 0 PULSE(0 1 13u 1n 1n 7u 50u)\nR1 in out 1k\nC1 out 0 1n\n.tran 1u 100u\n.end\n");
    Analysis a = d.analyses.at(0);
    a.save = { "V(in)" };
    const Dataset r = run(d.circuit, a);
    const Signal* v = r.find("V(in)");
    CHECK(v != nullptr);
    if (v == nullptr) return;
    for (size_t k = 0; k < r.x.size(); ++k) CHECK_MSG(std::fabs(v->re[k] - d.circuit.components[0].wave().at(r.x[k])) < 1e-9,   // a corner sits on the period arithmetic's rounding
                   std::to_string(r.x[k]) + " " + std::to_string(v->re[k]) + " " + std::to_string(d.circuit.components[0].wave().at(r.x[k])));
}
