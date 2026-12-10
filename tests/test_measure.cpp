// tests/test_measure.cpp - measure.h on results made by hand, where every answer is exact: the parts ngspice does not
// have (DERIV, v(a,b), MAX_AT, MIN_AT), counting crossings, ranges, PARAM, and the errors.
#include <cmath>
#include "check.h"
#include "../src/core/spice.h"

using namespace ohm;

namespace {

/// x = 0..10; V(up) = x, V(down) = 10 - x, V(tri) = |x - 5|, V(sq) = x^2, I(v1) = 2.
Dataset sample() {
    Dataset d;
    d.type = Analysis::Type::Tran;
    for (int k = 0; k <= 10; ++k) d.x.push_back(k);
    Signal up{ "V(up)", "V", {}, {} }, down{ "V(down)", "V", {}, {} }, tri{ "V(tri)", "V", {}, {} }, sq{ "V(sq)", "V", {}, {} }, i{ "I(v1)", "A", {}, {} };
    for (double x : d.x) {
        up.re.push_back(x);
        down.re.push_back(10 - x);
        tri.re.push_back(std::fabs(x - 5));
        sq.re.push_back(x * x);
        i.re.push_back(2);
    }
    d.signals = { i, down, sq, tri, up };
    return d;
}

double meas(const std::string& line, const Dataset& d = sample()) {
    const SpiceDeck deck = readSpice("t\nR1 a 0 1\n.tran 1 10\n" + line + "\n.end\n");
    return measure(deck.measures.at(0), d);
}

bool fails(const std::string& line, const Dataset& d = sample()) {
    try {
        meas(line, d);
    } catch (const CircuitError&) {
        return true;
    }
    return false;
}

}  // namespace

TEST(measure_points_and_crossings) {
    NEAR(meas(".meas tran a FIND v(sq) AT=2.5"), 6.5, 1e-12);          // between 4 and 9
    NEAR(meas(".meas tran a WHEN v(up)=v(down)"), 5, 1e-12);
    NEAR(meas(".meas tran a WHEN v(tri)=2 FALL=1"), 3, 1e-12);
    NEAR(meas(".meas tran a WHEN v(tri)=2 RISE=1"), 7, 1e-12);
    NEAR(meas(".meas tran a WHEN v(tri)=2 CROSS=2"), 7, 1e-12);
    NEAR(meas(".meas tran a WHEN v(tri)=2 CROSS=LAST"), 7, 1e-12);
    NEAR(meas(".meas tran a WHEN v(tri)=2 CROSS=1 TD=4"), 7, 1e-12);
    NEAR(meas(".meas tran a WHEN v(tri) VAL=4.5 FALL=1"), 0.5, 1e-12);
    NEAR(meas(".meas tran a FIND v(up) WHEN v(sq)=50"), 7 + 1.0 / 15, 1e-12);
    NEAR(meas(".meas tran a TRIG v(up) VAL=2 RISE=1 TARG v(down) VAL=2 FALL=1"), 6, 1e-12);
    NEAR(meas(".meas tran a TRIG AT=1.5 TARG v(up)=4"), 2.5, 1e-12);
    NEAR(meas(".meas tran a DERIV v(sq) AT=2.5"), 5, 1e-12);            // the segment 2..3
    NEAR(meas(".meas tran a DERIV v(sq) AT=3"), 6, 1e-12);              // the mean of 5 and 7
    NEAR(meas(".meas tran a DERIV v(up) WHEN v(down)=3"), 1, 1e-12);
    NEAR(meas(".meas tran a FIND v(up,down) AT=1"), -8, 1e-12);
    NEAR(meas(".meas tran a FIND i(v1) AT=4"), 2, 1e-12);
}

TEST(measure_ranges_and_param) {
    NEAR(meas(".meas tran a MAX v(tri)"), 5, 1e-12);
    NEAR(meas(".meas tran a MIN v(tri) FROM=1.5 TO=4.5"), 0.5, 1e-12);   // the interpolated end
    NEAR(meas(".meas tran a PP v(up) FROM=2 TO=7"), 5, 1e-12);
    NEAR(meas(".meas tran a MAX_AT v(tri) FROM=2 TO=9"), 9, 1e-12);
    NEAR(meas(".meas tran a MIN_AT v(tri)"), 5, 1e-12);
    NEAR(meas(".meas tran a AVG v(up)"), 5, 1e-12);
    NEAR(meas(".meas tran a AVG v(up) FROM=2 TO=4"), 3, 1e-12);
    NEAR(meas(".meas tran a INTEG v(up) FROM=0 TO=4"), 8, 1e-12);
    NEAR(meas(".meas tran a RMS i(v1) FROM=1 TO=9"), 2, 1e-12);
    NEAR(meas(".meas tran a RMS v(up) FROM=0 TO=1"), std::sqrt(0.5), 1e-12);   // trapezoid of x^2 on one segment
    const SpiceDeck deck = readSpice("t\nR1 a 0 1\n.param k=3\n.tran 1 10\n.meas tran pk MAX v(up)\n.meas tran lo MIN v(up)\n"
                                     ".meas tran half PARAM='(pk-lo)/2+k'\n.meas tran none WHEN v(up)=20\n.meas tran bad PARAM='none*2'\n"
                                     ".meas ac other MAX vdb(up)\n.end\n");
    const std::vector<MeasureResult> r = measureAll(deck.measures, sample());
    CHECK(r.size() == 5 && r[2].name == "half" && r[2].error.empty());
    NEAR(r[2].value, 8, 1e-12);
    CHECK(!r[3].error.empty() && !r[4].error.empty());
    CHECK(measureSignals(deck.measures[0]) == std::vector<std::string>{ "V(up)" });
    const SpiceDeck two = readSpice("t\nR1 a 0 1\n.tran 1 10\n.meas tran t TRIG v(a,b)=1 TARG i(v1)=v(c)\n.end\n");
    CHECK((measureSignals(two.measures[0]) == std::vector<std::string>{ "I(v1)", "V(a)", "V(b)", "V(c)" }));
}

TEST(measure_ac) {
    Dataset d;
    d.type = Analysis::Type::AC;
    d.x = { 100, 1000 };
    d.signals = { { "V(o)", "V", { 0, 3 }, { 1, 4 } } };   // j at 100 Hz, 3+4j at 1 kHz
    NEAR(meas(".meas ac a FIND vdb(o) AT=1000", d), 20 * std::log10(5.0), 1e-12);
    NEAR(meas(".meas ac a FIND vm(o) AT=100", d), 1, 1e-12);
    NEAR(meas(".meas ac a FIND v(o) AT=1000", d), 5, 1e-12);
    NEAR(meas(".meas ac a FIND vp(o) AT=100", d), std::acos(0.0), 1e-12);   // radians
    NEAR(meas(".meas ac a FIND vr(o) AT=1000", d), 3, 1e-12);
    NEAR(meas(".meas ac a FIND vi(o) AT=550", d), 2.5, 1e-12);
    CHECK(fails(".meas tran a FIND vdb(up) AT=1"));   // vdb of a transient
}

TEST(measure_errors) {
    CHECK(fails(".meas tran a FIND v(nope) AT=1"));
    CHECK(fails(".meas tran a FIND v(up) AT=11"));
    CHECK(fails(".meas tran a WHEN v(up)=3 RISE=2"));
    CHECK(fails(".meas tran a WHEN v(up)=3 FALL=1"));
    CHECK(fails(".meas tran a AVG v(up) FROM=3 TO=3"));
    CHECK(fails(".meas tran a PARAM='v(up)*2'"));
    for (const char* line : { ".meas tran a", ".meas tran a FIND v(up)", ".meas tran a FIND v(up) AT=x", ".meas tran a WHEN v(up)",
                              ".meas tran a WHEN v(up)=1 RISE=0", ".meas tran a WHEN v(up)=1 RISE=1.5", ".meas tran a TRIG v(up)=1",
                              ".meas tran a MAX v(up) FROM=5 TO=4", ".meas tran a MAX v(up) junk", ".meas tran a SLOPE v(up)",
                              ".meas tran a MAX up", ".meas tran a MAX i(a,b)", ".meas noise a MAX v(up)", ".meas tran",
                              ".meas tran a FIND v(up) AT=1\n.meas tran a FIND v(up) AT=2" })
        THROWS(readSpice(std::string("t\nR1 a 0 1\n.tran 1 10\n") + line + "\n.end\n"));
}
