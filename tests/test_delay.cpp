// tests/test_delay.cpp - the transmission line and the transfer function: the reader of H(s), reflections, delays and
// filters against their formulas, SPICE's and LTspice's spellings, writing them back, the live simulator.  Lines against
// ngspice: tests/reference/line_*.cir.
#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

#include "check.h"
#include "../src/core/sim_transfer.h"
#include "../src/core/spice.h"

using namespace ohm;
using C = std::complex<double>;

namespace {

Dataset runDeck(const std::string& deck) {
    const SpiceDeck d = readSpice("t\n" + deck + ".end\n");
    return run(d.circuit, d.analyses.at(0));
}
double at(const Dataset& d, const std::string& signal, double x) {
    const Signal* s = d.find(signal);
    if (s == nullptr) throw CircuitError("no signal " + signal);
    if (s->re.size() < 2) return s->re.at(0);   // an operating point
    size_t k = 1;
    while (k + 1 < d.x.size() && d.x[k] < x) ++k;
    return s->re[k - 1] + (s->re[k] - s->re[k - 1]) * (x - d.x[k - 1]) / (d.x[k] - d.x[k - 1]);
}
C acAt(const Dataset& d, const std::string& signal, size_t k) {
    const Signal* s = d.find(signal);
    if (s == nullptr) throw CircuitError("no signal " + signal);
    return { s->re[k], s->im[k] };
}
std::string refusal(const std::string& text) {
    try {
        (void) sim::parseTransfer(text);
    } catch (const CircuitError& e) {
        return e.what();
    }
    return "";
}

}  // namespace

TEST(transfer_reader) {
    const C s(300, 700);
    const auto same = [&](const char* text, C want) {
        const C got = sim::parseTransfer(text).at(s);
        CHECK_MSG(std::abs(got - want) <= 1e-12 * std::abs(want), text);
    };
    same("1/(1+s*1m)", 1.0 / (1.0 + s * 1e-3));
    same("1./(1+.0005*S)**3", 1.0 / std::pow(1.0 + 0.0005 * s, 3));
    same("exp(-.001*s)/(1+.001*s)^2", std::exp(-0.001 * s) / std::pow(1.0 + 0.001 * s, 2));
    same("2+100/s", 2.0 + 100.0 / s);
    same("-s*1m/(1+s*1m) + 1", 1.0 / (1.0 + s * 1e-3));
    same("(s+2k)/(s^2 + 2*0.3*1k*s + 1k^2) * sqrt(4) * 2^-1", (s + 2000.0) / (s * s + 600.0 * s + 1e6));
    same("(1+s*1u)^-2", 1.0 / std::pow(1.0 + s * 1e-6, 2));
    same("1/(1+s/(2*pi*1k))", 1.0 / (1.0 + s / (2000 * std::numbers::pi)));
    same("1/(s*(1+s*1m))*s", 1.0 / (1.0 + s * 1e-3));   // a common s goes
    CHECK(sim::parseTransfer("exp(-s*2u)*exp(-3u*s)").delay > 4.99e-6);
    for (const auto& [text, word] : { std::pair<const char*, const char*>{ "", "empty" }, { "s", "1n" }, { "1/sqrt(1+s)", "sqrt" }, { "1+exp(-s*1m)", "different delays" }, { "exp(s*1m)", "future" },
                                      { "1/(1+s", "')'" }, { "1/(1+x)", "knows no x" }, { "s^0.5", "whole number" }, { "1/0", "divides by 0" }, { "1 2", "not expected" }, { "1/s^21", "20" } })
        CHECK_MSG(refusal(text).find(word) != std::string::npos, std::string(text) + ": " + refusal(text));
}

TEST(line_reflections) {
    // A 1 V step through Rs into 50 ohms and RL: the bounce diagram, exactly.
    for (const auto& [rs, rl] : { std::pair<double, double>{ 50, 50 }, { 50, 1e9 }, { 20, 200 }, { 100, 1e-3 }, { 10, 25 } }) {
        const Dataset d = runDeck("V1 s 0 PULSE(0 1 0 1p 1p 1 2)\nRS s a " + std::to_string(rs) + "\nT1 a 0 b 0 Z0=50 TD=10n\nRL b 0 " + std::to_string(rl) + "\n.tran 0.1n 100n uic\n");
        const double gs = (rs - 50) / (rs + 50), gl = (rl - 50) / (rl + 50);
        double wave = 50 / (rs + 50), va = wave, vb = 0;
        for (int trip = 0; trip < 9; ++trip) {
            const double t = 10e-9 * trip + 5e-9;
            NEAR(at(d, "V(a)", t), va, 2e-5);
            NEAR(at(d, "V(b)", t), vb, 2e-5);
            NEAR(at(d, "V(b)", 10e-9 * trip + 9.5e-9), vb, 2e-5);   // to just before the next arrival
            if (trip % 2 == 0) vb += wave * (1 + gl), wave *= gl;
            else va += wave * (1 + gs), wave *= gs;
        }
    }
}

TEST(line_smooth_and_long_steps) {
    // A sine through a matched line is the sine, later; steps far longer than the delay keep it right as well.
    const Dataset d = runDeck("V1 s 0 SIN(0 1 10Meg)\nRS s a 50\nT1 a 0 b 0 Z0=50 TD=30n\nRL b 0 50\n.tran 1n 500n\n");
    for (double t = 100e-9; t < 490e-9; t += 7e-9) NEAR(at(d, "V(b)", t), 0.5 * std::sin(2 * std::numbers::pi * 10e6 * (t - 30e-9)), 3e-3);
    const Dataset slow = runDeck("V1 s 0 SIN(0 1 50)\nRS s a 1\nT1 a 0 b 0 Z0=50 TD=1n\nRL b 0 100\nC1 b 0 1u\n.tran 0.1m 40m\n");
    const Dataset none = runDeck("V1 s 0 SIN(0 1 50)\nRS s b 1\nRL b 0 100\nC1 b 0 1u\n.tran 0.1m 40m\n");
    for (double t = 1e-3; t < 40e-3; t += 1.3e-3) NEAR(at(slow, "V(b)", t), at(none, "V(b)", t), 1e-4);
    const Dataset op = runDeck("V1 s 0 6\nRS s a 1\nO1 a 0 b 0 M\n.model M LTRA(R=2 L=1u C=100p LEN=1)\nRL b 0 3\n.op\n");
    NEAR(at(op, "V(b)", 0), 3, 1e-6);
    NEAR(at(op, "V(a)", 0), 5, 1e-6);
}

TEST(line_frequency_response) {
    // The input impedance of an open quarter-wave line is a short; a lossy matched line against the chain of its parts.
    const Dataset d = runDeck("V1 s 0 AC 1\nRS s a 50\nT1 a 0 b 0 Z0=75 F=100Meg\nRL b 0 200\n.ac lin 21 10Meg 210Meg\n");
    for (size_t k = 0; k < d.x.size(); ++k) {
        const double th = 2 * std::numbers::pi * d.x[k] * 2.5e-9;
        const C zin = 75.0 * C(200, 75 * std::tan(th)) / C(75, 200 * std::tan(th)), va = zin / (zin + 50.0), vb = va / C(std::cos(th), 75 * std::sin(th) / 200);
        CHECK_MSG(std::abs(acAt(d, "V(a)", k) - va) < 1e-6 && std::abs(acAt(d, "V(b)", k) - vb) < 1e-6, std::to_string(d.x[k]));
    }
}

TEST(transfer_filters) {
    // Each H(s) against the circuit it describes, in time and frequency, and its operating point.
    const std::string src = "V1 in 0 DC 0.5 AC 1 PULSE(0.5 2 1m 10u 10u 5m 10m)\n";
    const Dataset d = runDeck(src + "R1 in a 1k\nC1 a 0 1u\nE1 b 0 in 0 Laplace=1/(1+s*1m)\nRb b 0 1k\nG1 0 c in 0 Laplace=1m/(1+s*1m)\nRc c 0 1k\n"
                                    "L2 in x 100m\nR2 x y 20\nC2 y 0 1u\nE2 z 0 in 0 Laplace=1/(1+s*20u+s^2*0.1u)\nR3 z 0 1k\n"
                                    "E3 h 0 LAPLACE {V(in)} = {s*1m/(1+s*1m)}\nR4 h 0 1k\n.tran 10u 20m\n");
    for (double t = 0; t < 20e-3; t += 0.13e-3) {
        NEAR(at(d, "V(b)", t), at(d, "V(a)", t), 3e-4);
        NEAR(at(d, "V(c)", t), at(d, "V(a)", t), 3e-4);
        NEAR(at(d, "V(z)", t), at(d, "V(y)", t), 1e-2);
        NEAR(at(d, "V(h)", t), at(d, "V(in)", t) - at(d, "V(a)", t), 3e-4);
    }
    NEAR(at(d, "I(e1)", 0), -0.5e-3, 1e-9);
    const Dataset f = runDeck(src + "E1 b 0 in 0 Laplace=exp(-s*.1m)*(s+1k)/(s*s+300*s+4Meg)*1k window=1 nfft=1k\nRb b 0 1k\nB2 0 c I=2*V(in)+1 Laplace=1m/(1+s*1m)\nRc c 0 1k\n.ac dec 10 1 100k\n");
    for (size_t k = 0; k < f.x.size(); ++k) {
        const C s(0, 2 * std::numbers::pi * f.x[k]), b = std::exp(-s * 1e-4) * (s + 1e3) / (s * s + 300.0 * s + 4e6) * 1e3, c = 2.0 / (1.0 + s * 1e-3);
        CHECK_MSG(std::abs(acAt(f, "V(b)", k) - b) < 1e-9 * (1 + std::abs(b)) && std::abs(acAt(f, "V(c)", k) - c) < 1e-8, std::to_string(f.x[k]));
    }
}

TEST(transfer_integrator_delay_and_order) {
    // An integrator in a loop settles where its input is 0; a delay moves a ramp; a 12th-order filter with fast poles stays exact.
    const Dataset d = runDeck("V1 r 0 PWL(0 1 1m 1 1.01m 3)\nE1 y 0 r y Laplace=1k/s\nR1 y 0 1k\nE2 z 0 r 0 Laplace=exp(-s*1m)\nR2 z 0 1k\n.tran 10u 10m\n");
    NEAR(at(d, "V(y)", 0), 1, 1e-6);
    for (double t = 2e-3; t < 10e-3; t += 0.7e-3) NEAR(at(d, "V(y)", t), 3 - 2 * std::exp(-(t - 1.005e-3) / 1e-3), 3e-4);
    NEAR(at(d, "V(z)", 1.99e-3), 1, 1e-6);
    NEAR(at(d, "V(z)", 2.005e-3), 2, 2e-3);
    NEAR(at(d, "V(z)", 2.02e-3), 3, 1e-6);
    const Dataset n = runDeck("V1 in 0 PULSE(0 1 0 1n 1n 1 2)\nE1 b 0 in 0 Laplace=1/(1+s*1u)^12\nR1 b 0 1k\n.tran 0.1u 40u\n");
    for (double t = 2e-6; t < 40e-6; t += 1.7e-6) {   // 1 - the first 12 terms of a Poisson sum
        double term = std::exp(-(t - 0.5e-9) / 1e-6), sum = 0;
        for (int k = 0; k < 12; ++k) sum += term, term *= (t - 0.5e-9) / 1e-6 / (k + 1);
        NEAR(at(n, "V(b)", t), 1 - sum, 2e-3);
    }
}

TEST(delay_parts_spice) {
    const std::string deck = "t\n.param w0=6k q=5\n.subckt box a b\nT1 a 0 m 0 Z0=75 TD=2n\nE1 b 0 m 0 Laplace={w0/q}*s /(s*s + {w0/q}*s + {w0*w0})\n.ends\nV1 in 0 1\nX1 in out box\nR1 out 0 1k\n"
                             "O1 in 0 e 0 L1\n.model L1 LTRA(R=10 L=250n G=0 C=100p LEN=2 NOCONTROL REL=1)\nR2 e 0 1k\nG1 out 0 in e Laplace=2/(1+s*1m)\n.tran 1n 1u\n.end\n";
    const SpiceDeck d = readSpice(deck), back = readSpice(writeSpice(d.circuit, d.analyses, "t"));
    CHECK(d.circuit.components.size() == back.circuit.components.size());
    int lines = 0, blocks = 0;
    for (const SpiceDeck* one : { &d, &back })
        for (const Component& c : one->circuit.components) {
            if (c.type == "T" && c.get("r") > 0) {
                ++lines;
                NEAR(c.get("z0"), 50, 1e-9);
                NEAR(c.get("td"), 10e-9, 1e-17);
                NEAR(c.get("r"), 20, 1e-9);
            }
            if (c.type == "Laplace" && c.get("output") == 0) {
                ++blocks;
                const C s(0, 5e3);
                CHECK(std::abs(sim::parseTransfer(c.expr).at(s) * c.get("gain") - 1200.0 * s / (s * s + 1200.0 * s + 36e6)) < 1e-9);
            }
        }
    CHECK(lines == 2 && blocks == 2);
    THROWS(readSpice("t\nT1 a 0 b 0 Z0=50\nR1 a b 1\n.end\n"));
    THROWS(readSpice("t\nO1 a 0 b 0 M\n.model M LTRA(R=1 C=1p LEN=1)\nR1 a b 1\n.end\n"));
    THROWS(readSpice("t\nE1 a 0 b 0 Laplace=1/sqrt(1+s)\nR1 a b 1\n.end\n"));
}

TEST(delay_parts_live) {
    // The live simulator: the same bounce, a changed load and delay on the run, and many steps per frame without growing slow.
    SpiceDeck d = readSpice("t\nV1 s 0 PULSE(0 1 0 1p 1p 1 2)\nRS s a 50\nT1 a 0 b 0 Z0=50 TD=10n\nRL b 0 1Meg\n.end\n");
    Simulator sim(d.circuit, 1e-9);
    for (int k = 0; k < 15; ++k) sim.step();
    NEAR(sim.voltage("a"), 0.5, 1e-3);
    NEAR(sim.voltage("b"), 1, 1e-3);
    for (int k = 0; k < 15; ++k) sim.step();
    NEAR(sim.voltage("a"), 1, 1e-3);
    Component load = d.circuit.components[3];
    load.set("value", 50);
    sim.update(load);
    for (int k = 0; k < 60; ++k) sim.step();
    NEAR(sim.voltage("a"), 0.5, 1e-3);
    Component line = d.circuit.components[2];
    line.set("td", 3e-9);
    sim.update(line);
    for (int k = 0; k < 20000; ++k) sim.step();
    NEAR(sim.voltage("b"), 0.5, 1e-3);
}
