// tests/test_sens.cpp - .sens on circuits whose answer is exact (a divider at DC, an RC low-pass over frequency), a
// model parameter against moving it and solving again, the reader's .sens line, writing it back, cancelling and the
// errors.  Element sensitivities against ngspice are tests/reference/sens_*.cir.
#include <atomic>
#include <cmath>
#include <complex>
#include <numbers>
#include "check.h"
#include "../src/core/spice.h"

using namespace ohm;

namespace {

double sens(const Dataset& d, const std::string& name) {
    for (const auto& [n, v] : d.totals)
        if (n == name) return v;
    return std::nan("");
}

bool near(double got, double want, double rel) { return std::fabs(got - want) <= rel * std::fabs(want) + 1e-15; }

Dataset runDeck(const std::string& text, const RunControl& control = {}) {
    const SpiceDeck deck = readSpice("t\n" + text + "\n.end\n");
    return run(deck.circuit, deck.analyses.at(0), control);
}

bool fails(const std::string& text) {
    try {
        runDeck(text);
    } catch (const CircuitError&) {
        return true;
    }
    return false;
}

}  // namespace

TEST(sens_dc_divider) {   // out = V R2 / (R1 + R2) with 10 V, 1k and 3k
    const Dataset d = runDeck("V1 in 0 DC 10\nR1 in out 1k\nR2 out 0 3k\n.sens v(out)");
    CHECK(d.type == Analysis::Type::Sens && d.signals.empty());
    CHECK(near(sens(d, "r1:value"), -10.0 * 3000 / 16e6, 1e-7));
    CHECK(near(sens(d, "r2:value"), 10.0 * 1000 / 16e6, 1e-7));
    CHECK(near(sens(d, "v1:offset"), 0.75, 1e-9));
    // a source at 0 V still has its sensitivity; the current of an ammeter source, per volt of V1
    const Dataset z = runDeck("V1 in 0 DC 0\nR1 in m 2k\nVM m 0 DC 0\n.sens i(vm)");
    CHECK(near(sens(z, "v1:offset"), 1.0 / 2000, 1e-9) && near(sens(z, "r1:value"), 0, 1));
}

TEST(sens_dc_model_parameter) {   // a diode's IS: against solving again with IS moved 0.1 % either way
    const std::string body = "V1 in 0 DC 5\nR1 in a 1k\nD1 a 0 dn\n.model dn D(IS=1e-14 N=1.3 RS=2)\n";
    const Dataset d = runDeck(body + ".sens v(a)");
    auto va = [&](double is) {
        SpiceDeck deck = readSpice("t\n" + body + ".op\n.end\n");
        for (Component& c : deck.circuit.components)
            if (c.id == "d1") c.set("is", is);
        return run(deck.circuit, deck.analyses.at(0)).find("V(a)")->re.at(0);
    };
    const double fd = (va(1e-14 * 1.001) - va(1e-14 * 0.999)) / (2e-17);
    CHECK_MSG(near(sens(d, "d1:is"), fd, 1e-3), std::to_string(sens(d, "d1:is")) + " " + std::to_string(fd));
    CHECK(!std::isnan(sens(d, "d1:rs")) && sens(d, "d1:rs") > 0);   // more RS, more drop across the diode
}

TEST(sens_ac_lowpass) {   // H = 1 / (1 + jwRC): dH/dR = -jwC / (1 + jwRC)^2, dH/dC = -jwR / (1 + jwRC)^2
    const Dataset d = runDeck("V1 in 0 DC 0 AC 1\nR1 in out 1k\nC1 out 0 1u\n.sens v(out) ac dec 2 10 10k");
    const Signal* r = d.find("r1:value");
    const Signal* c = d.find("c1:value");
    CHECK(r != nullptr && c != nullptr && d.x.size() == 7);
    if (r == nullptr || c == nullptr) return;
    CHECK(r->unit == "V/Ohm");
    for (size_t k = 0; k < d.x.size(); ++k) {
        const std::complex<double> jw(0.0, 2 * std::numbers::pi * d.x[k]), den = (1.0 + jw * 1e-3) * (1.0 + jw * 1e-3);
        const std::complex<double> wantR = -jw * 1e-6 / den, wantC = -jw * 1e3 / den;
        CHECK_MSG(std::abs(std::complex<double>(r->re[k], r->im[k]) - wantR) <= 1e-6 * std::abs(wantR), std::to_string(d.x[k]));
        CHECK(std::abs(std::complex<double>(c->re[k], c->im[k]) - wantC) <= 1e-6 * std::abs(wantC));
    }
}

TEST(sens_reader_export_and_errors) {
    const SpiceDeck deck = readSpice("t\nV1 in 0 DC 1 AC 1\nR1 in out 1k\nR2 out x 1k\nVM x 0 DC 0\n.sens v(out,x) ac oct 3 100 800\n.end\n");
    const Analysis& a = deck.analyses.at(0);
    CHECK(a.type == Analysis::Type::Sens && a.sensAc && a.source == "v1" && a.outputRef == "x" && a.sweep.points == 3);
    const std::string text = writeSpice(deck.circuit, { a }, "sens");
    CHECK_MSG(text.find(".sens v(out,x) ac oct 3 100 800") != std::string::npos, text);
    Analysis dc = a;
    dc.sensAc = false;
    dc.outputCurrent = true;
    dc.output = "vm";
    dc.outputRef.clear();
    const std::string textDc = writeSpice(deck.circuit, { dc }, "sens");
    CHECK_MSG(textDc.find(".sens i(vm)\n") != std::string::npos, textDc);
    CHECK(readSpice(textDc).analyses.at(0).outputCurrent);

    const std::string body = "V1 in 0 DC 1\nR1 in out 1k\nR2 out 0 1k\n";
    CHECK(!fails(body + ".sens v(out)"));
    CHECK(fails(body + ".sens"));
    CHECK(fails(body + ".sens out"));
    CHECK(fails(body + ".sens v(zz)"));
    CHECK(fails(body + ".sens i(r1)"));                      // not a voltage source
    CHECK(fails(body + ".sens v(out) ac log 1 1 10"));
    CHECK(fails(body + ".sens v(out) dc dec 1 1 10"));
    CHECK(fails(body + ".sens v(out) ac dec 1 1 10"));        // no source with AC
    std::atomic<bool> cancel{ true };
    RunControl control;
    control.cancel = &cancel;
    THROWS(runDeck(body + ".sens v(out)", control));
}
