// tests/test_tf.cpp - .tf and the AC impedances on circuits whose answer is exact: a divider's gain and resistances,
// a current output, the impedance a source sees and the one at a port over frequency, the reader's .tf line, writing
// it back and the errors.  The transistor stages against ngspice are tests/reference/tf_*.cir.
#include <cmath>
#include <cstdio>
#include <complex>
#include <numbers>
#include "check.h"
#include "../src/core/spice.h"

using namespace ohm;

namespace {

double total(const Dataset& d, const std::string& name) {
    for (const auto& [n, v] : d.totals)
        if (n == name) return v;
    return std::nan("");
}

// gmin (1e-12 S on every node) moves the results by about 1e-8
bool near(double got, double want) {
    if (std::fabs(got - want) <= 1e-7 * std::fabs(want) + 1e-12) return true;
    std::printf("    got %.12g want %.12g\n", got, want);
    return false;
}
bool nearZ(std::complex<double> got, std::complex<double> want) { if (std::abs(got - want) <= 1e-7 * std::abs(want)) return true; std::printf("    got %.12g%+.12gj want %.12g%+.12gj\n", got.real(), got.imag(), want.real(), want.imag()); return false; }

Dataset tfOf(const std::string& text) {
    const SpiceDeck deck = readSpice("t\n" + text + "\n.end\n");
    return run(deck.circuit, deck.analyses.at(0));
}

bool fails(const std::string& text) {
    try {
        tfOf(text);
    } catch (const CircuitError&) {
        return true;
    }
    return false;
}

std::complex<double> at(const Signal& s, size_t k) { return { s.re[k], s.im[k] }; }

/// An AC sweep of deck text with the port out[,ref].
Dataset acPort(const std::string& text, const std::string& source, const std::string& out, const std::string& ref = "") {
    const SpiceDeck deck = readSpice("t\n" + text + "\n.end\n");
    Analysis a;
    a.type = Analysis::Type::AC;
    a.source = source;
    a.sweep = { Sweep::Scale::Decade, 10, 1e5, 3 };
    a.output = out;
    a.outputRef = ref;
    return run(deck.circuit, a);
}

}  // namespace

TEST(tf_divider) {   // 1k over 3k: gain 3/4, 4k seen by the source, 1k || 3k at the output
    const Dataset d = tfOf("V1 in 0 DC 5\nR1 in out 1k\nR2 out 0 3k\nC1 out 0 1u\n.tf v(out) v1");
    CHECK(d.type == Analysis::Type::TF && d.signals.empty() && d.x.size() == 1);
    CHECK(near(total(d, "transfer_function"), 0.75));
    CHECK(near(total(d, "input_impedance"), 4000));
    CHECK(near(total(d, "output_impedance"), 750));
    // driven by a current: transimpedance and the resistance the source sees, 1k || (1k + 3k) and 3k || 2k
    const Dataset i = tfOf("I1 0 in DC 1m\nR0 in 0 1k\nR1 in out 1k\nR2 out 0 3k\n.tf v(out) i1");
    CHECK(near(total(i, "transfer_function"), 600) && near(total(i, "input_impedance"), 800) && near(total(i, "output_impedance"), 1200));
    // a current output: I(VM) per volt, and no output impedance
    const Dataset c = tfOf("V1 in 0 DC 1\nR1 in m 2k\nVM m 0 DC 0\n.tf i(vm) v1");
    CHECK(near(total(c, "transfer_function"), 1.0 / 2000) && std::isnan(total(c, "output_impedance")));
}

TEST(ac_impedances) {
    // series RC from a V source: Zin = R + 1 / (jwC); at the port the source is shorted, Zout = R || 1 / (jwC)
    const Dataset d = acPort("V1 in 0 DC 0 AC 1\nR1 in out 1k\nC1 out 0 1u", "v1", "out");
    const Signal* zin = d.find("Zin(v1)");
    const Signal* zout = d.find("Zout(out)");
    CHECK(zin != nullptr && zout != nullptr && d.find("V(out)") != nullptr);
    if (zin == nullptr || zout == nullptr) return;
    CHECK(zin->unit == "Ohm");
    for (size_t k = 0; k < d.x.size(); ++k) {
        const std::complex<double> zc(0.0, -1.0 / (2 * std::numbers::pi * d.x[k] * 1e-6));
        CHECK(nearZ(at(*zin, k), 1000.0 + zc));
        CHECK(nearZ(at(*zout, k), 1000.0 * zc / (1000.0 + zc)));
    }
    // R || L from a current source: it sees R || jwL; the port between a and b sees L1 alone in parallel with R1 + R2
    const Dataset e = acPort("I1 0 a DC 0 AC 1\nR1 a b 1k\nR2 b 0 1k\nL1 a 0 10m", "i1", "a", "b");
    const Signal* ezin = e.find("Zin(i1)");
    const Signal* ezout = e.find("Zout(a,b)");
    CHECK(ezin != nullptr && ezout != nullptr);
    if (ezin == nullptr || ezout == nullptr) return;
    for (size_t k = 0; k < e.x.size(); ++k) {
        const std::complex<double> zl(0.0, 2 * std::numbers::pi * e.x[k] * 10e-3);
        CHECK(nearZ(at(*ezin, k), 2000.0 * zl / (2000.0 + zl)));
        CHECK(nearZ(at(*ezout, k), 1000.0 * (1000.0 + zl) / (2000.0 + zl)));   // R1 || (R2 + L1)
    }
    THROWS(acPort("V1 in 0 AC 1\nR1 in 0 1k", "v1", "nowhere"));
}

TEST(tf_reader_export_and_errors) {
    const SpiceDeck deck = readSpice("t\nV1 in 0 DC 1\nR1 in out 1k\nR2 out x 1k\nR3 x 0 1k\nVM x 0 DC 0\n.tf V(out,x) V1\n.end\n");
    const Analysis& a = deck.analyses.at(0);
    CHECK(a.type == Analysis::Type::TF && a.output == "out" && a.outputRef == "x" && a.source == "v1" && !a.outputCurrent);
    const std::string text = writeSpice(deck.circuit, { a }, "tf");
    CHECK_MSG(text.find(".tf v(out,x) v1") != std::string::npos, text);
    Analysis ai = a;
    ai.outputCurrent = true;
    ai.output = "vm";
    ai.outputRef.clear();
    const std::string texti = writeSpice(deck.circuit, { ai }, "tf");
    CHECK_MSG(texti.find(".tf i(vm) v1") != std::string::npos, texti);
    const SpiceDeck back = readSpice(texti);
    CHECK(back.analyses.at(0).outputCurrent && back.analyses[0].output == "vm");

    const std::string body = "V1 in 0 DC 1\nR1 in out 1k\nR2 out 0 1k\n";
    CHECK(!fails(body + ".tf v(out) v1"));
    CHECK(fails(body + ".tf v(out)"));            // no source
    CHECK(fails(body + ".tf v(out) r1"));         // not a source
    CHECK(fails(body + ".tf v(out) v9"));         // not a part
    CHECK(fails(body + ".tf v(zz) v1"));          // not a node
    CHECK(fails(body + ".tf i(r9) v1"));          // not a part
    CHECK(fails(body + ".tf i(r1,r2) v1"));       // one part
    CHECK(fails(body + ".tf out v1"));            // not v( ) or i( )
}
