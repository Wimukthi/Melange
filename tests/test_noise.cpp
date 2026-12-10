// tests/test_noise.cpp - the noise analysis on circuits whose answer is exact: a resistor's thermal noise, an output
// between two nodes, the totals, the reader's .noise line, writing it back, cancelling and the errors.  The device
// noise against ngspice is in tests/reference/noise_*.cir.
#include <atomic>
#include <cmath>
#include "check.h"
#include "../src/core/spice.h"

using namespace ohm;

namespace {

constexpr double kT4 = 4 * 1.38064852e-23 * 300.15;   // 4kT at 27 C

Dataset noiseOf(const std::string& body, const std::string& line, const RunControl& control = {}) {
    const SpiceDeck deck = readSpice("t\n" + body + line + "\n.end\n");
    return run(deck.circuit, deck.analyses.at(0), control);
}

bool near(double got, double want) { return std::fabs(got - want) <= 1e-9 * std::fabs(want); }

double total(const Dataset& d, const std::string& name) {
    for (const auto& [n, v] : d.totals)
        if (n == name) return v;
    return -1;
}

bool fails(const std::string& body, const std::string& line) {
    try {
        noiseOf(body, line);
    } catch (const CircuitError&) {
        return true;
    }
    return false;
}

}  // namespace

TEST(noise_resistor) {   // 1k fed by a current source: sqrt(4kTR) at the output, sqrt(4kT/R) at the input
    const Dataset d = noiseOf("I1 0 a DC 0 AC 1\nR1 a 0 1k\n", ".noise v(a) i1 lin 3 1k 3k");
    CHECK(d.type == Analysis::Type::Noise && d.x.size() == 3 && d.xName == "frequency");
    const Signal* on = d.find("onoise");
    const Signal* in = d.find("inoise");
    const Signal* r1 = d.find("onoise(r1)");
    CHECK(on != nullptr && in != nullptr && r1 != nullptr);
    if (on == nullptr || in == nullptr || r1 == nullptr) return;
    CHECK(in->unit == "A/sqrt(Hz)" && on->unit == "V/sqrt(Hz)");
    for (size_t k = 0; k < d.x.size(); ++k) {
        CHECK(near(on->re[k], std::sqrt(kT4 * 1e3)));
        CHECK(near(in->re[k], std::sqrt(kT4 / 1e3)));
        CHECK(near(r1->re[k], on->re[k]));
    }
    // flat over 1k..3k; the power-law integration (ngspice's) rounds to about 1e-7
    CHECK(std::fabs(total(d, "onoise_total") / std::sqrt(kT4 * 1e3 * 2e3) - 1) < 1e-6);
    CHECK(std::fabs(total(d, "inoise_total") / std::sqrt(kT4 / 1e3 * 2e3) - 1) < 1e-6);
}

TEST(noise_between_nodes) {   // across R1 only R1's noise shows: R2's current cannot leave R2
    const Dataset d = noiseOf("I1 0 a DC 0 AC 1\nR1 a b 1k\nR2 b 0 3k\n", ".noise v(a,b) i1 dec 2 10 1k");
    const Signal* on = d.find("onoise");
    const Signal* r2 = d.find("onoise(r2)");
    CHECK(on != nullptr && r2 != nullptr && d.x.size() == 5);
    if (on == nullptr || r2 == nullptr) return;
    for (size_t k = 0; k < d.x.size(); ++k) {
        CHECK(near(on->re[k], std::sqrt(kT4 * 1e3)));
        CHECK_MSG(r2->re[k] < 1e-6 * on->re[k], std::to_string(r2->re[k] / on->re[k]));   // gmin only
    }
    // an RC: the output density is sqrt(4kTR) / |1 + j w R C|, and the input-referred one is R's own sqrt(4kTR)
    const Dataset rc = noiseOf("V1 in 0 DC 0 AC 1\nR1 in out 1k\nC1 out 0 1u\n", ".noise v(out) v1 dec 1 10 1k");
    for (size_t k = 0; k < rc.x.size(); ++k) {
        const double wrc = 2 * 3.14159265358979323846 * rc.x[k] * 1e-3;
        CHECK(near(rc.find("onoise")->re[k], std::sqrt(kT4 * 1e3 / (1 + wrc * wrc))));
        CHECK(near(rc.find("inoise")->re[k], std::sqrt(kT4 * 1e3)));
    }
}

TEST(noise_reader_and_export) {
    const SpiceDeck deck = readSpice("t\nV1 in 0 DC 0 AC 1\nR1 in out 1k\nR2 out ref 1k\nR3 ref 0 1k\n.noise v(out, ref) V1 oct 4 100 1600 2\n.end\n");
    CHECK(deck.analyses.size() == 1);
    const Analysis& a = deck.analyses[0];
    CHECK(a.type == Analysis::Type::Noise && a.output == "out" && a.outputRef == "ref" && a.source == "v1");
    CHECK(a.sweep.scale == Sweep::Scale::Octave && a.sweep.points == 4 && a.sweep.start == 100 && a.sweep.stop == 1600);
    CHECK(readSpice("t\nV1 a 0 AC 1\nR1 a 0 1\n.noise v(a,0) v1 lin 2 1 2\n.end\n").analyses[0].outputRef.empty());
    const std::string text = writeSpice(deck.circuit, { a }, "noise");
    CHECK_MSG(text.find(".noise v(out,ref) v1 oct 4 100 1600") != std::string::npos, text);
    const SpiceDeck back = readSpice(text);
    CHECK(back.analyses.size() == 1 && back.analyses[0].type == Analysis::Type::Noise && back.analyses[0].outputRef == "ref");
}

TEST(noise_errors_and_cancel) {
    const std::string body = "V1 a 0 DC 0 AC 1\nR1 a b 1k\nR2 b 0 1k\n";
    CHECK(!fails(body, ".noise v(b) v1 dec 5 1 1k"));
    CHECK(fails(body, ".noise v(b) r1 dec 5 1 1k"));        // not a source
    CHECK(fails(body, ".noise v(b) v9 dec 5 1 1k"));        // not a part
    CHECK(fails(body, ".noise v(zz) v1 dec 5 1 1k"));       // not a node
    CHECK(fails(body, ".noise i(b) v1 dec 5 1 1k"));        // not v(...)
    CHECK(fails(body, ".noise v(b) v1 log 5 1 1k"));        // not a scale
    CHECK(fails(body, ".noise v(b) v1 dec 5 1"));           // too short
    CHECK(fails(body, ".noise v(b) v1 lin 3 0 1k"));        // from 0 Hz
    CHECK(!fails("V1 a 0 DC 1\nR1 a 0 1k\n", ".noise v(a) v1 dec 5 1 1k"));   // as ngspice: the input is 1 V AC anyway
    std::atomic<bool> cancel{ true };
    RunControl control;
    control.cancel = &cancel;
    THROWS(noiseOf(body, ".noise v(b) v1 dec 5 1 1k", control));
}
