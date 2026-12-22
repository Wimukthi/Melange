// tests/test_converters.cpp - the switching converters and PWM controllers of lib, each in a circuit of its datasheet: output
// voltage, ripple current, frequency, input current; and how definitions inside definitions are found.
#include <cmath>
#include <future>
#include <set>
#include "../src/core/analysis.h"
#include "../src/core/library.h"
#include "../src/core/sim_spice.h"
#include "check.h"
using namespace ohm;
namespace {
/// A transient of a circuit written as a netlist, the library's parts with it.
struct Run {
    Dataset d;
    std::string error;
    std::vector<double> at(const std::string& n, double from, double to) const {
        std::vector<double> out;
        if (const Signal* s = d.find(n)) for (size_t k = 0; k < s->re.size(); ++k) if (d.x[k] >= from && d.x[k] <= to) out.push_back(s->re[k]);
        return out;
    }
    double mean(const std::string& n, double from, double to) const { double t = 0; const auto v = at(n, from, to); for (double x : v) t += x; return v.empty() ? NAN : t / static_cast<double>(v.size()); }
    double most(const std::string& n, double from, double to) const { double t = -1e9; for (double x : at(n, from, to)) t = std::max(t, x); return t; }
    double swing(const std::string& n, double from, double to) const { double a = 1e9, b = -1e9; for (double x : at(n, from, to)) a = std::min(a, x), b = std::max(b, x); return b - a; }
    /// How often it rises through a level in a second.
    double frequency(const std::string& n, double level, double from, double to) const {
        double first = 0, last = 0; int count = -1;
        const Signal* s = d.find(n);
        if (s == nullptr) return NAN;
        for (size_t k = 1; k < s->re.size(); ++k)
            if (d.x[k] >= from && d.x[k] <= to && s->re[k - 1] < level && s->re[k] >= level) {
                last = d.x[k - 1] + (d.x[k] - d.x[k - 1]) * (level - s->re[k - 1]) / (s->re[k] - s->re[k - 1]);
                if (++count == 0) first = last;
            }
        return count / (last - first);
    }
};
Run run(const std::string& circuit, const std::vector<std::string>& parts, double stop, double step) {
    Run r;
    try {
        std::string deck = "converter\n.model SD D(IS=3u N=1.05 RS=0.03 CJO=300p BV=100)\n.model SW VDMOS(VTO=3 KP=20 RD=30m RS=10m BV=100 CGS=1n CGDMAX=500p CGDMIN=30p CJO=300p IS=1p RB=10m)\n";
        for (const std::string& p : parts) deck += standardLibrary().subckt(p) != nullptr ? standardLibrary().subckt(p)->text + "\n" : "no " + p + "\n";
        const SpiceDeck d = readSpice(deck + circuit + ".end\n");
        Analysis a; a.type = Analysis::Type::Tran; a.tstop = stop; a.tstep = step;
        r.d = ohm::run(d.circuit, a);
    } catch (const std::exception& e) { r.error = e.what(); }
    return r;
}
std::future<Run> start(const std::string& circuit, const std::vector<std::string>& parts, double stop, double step) { return std::async(std::launch::async, run, circuit, parts, stop, step); }
#define WITHIN(got, want, part) CHECK_MSG(std::fabs((got) / (want) - 1) < (part), std::string(#got) + " = " + std::to_string(got) + ", not " + std::to_string(want))
}  // namespace

TEST(converters_regulate) {
    auto buck = start("V1 in 0 12\nX1 in 0 sw out 0 LM2596-5\nD1 0 sw SD\nL1 sw out 33u\nCo out o 220u\nRe o 0 60m\nIL out 0 PWL(0 0 3.5m 0 3.6m 1)\n", { "LM2596-5" }, 7e-3, 4e-7);
    auto boost = start("V1 in 0 12\nX1 in 0 sw fb in XL6009\nL1 in sw 33u\nD1 sw out SD\nCo out o 220u\nRe o 0 5m\nRa out fb 18.2k\nRb fb 0 1k\nRL out 0 48\n", { "XL6009" }, 6e-3, 4e-7);
    auto inverting = start("V1 in 0 PWL(0 0 1m 12)\nX1 in out sw 0 out LM2596-5\nD1 out sw SD\nL1 sw 0 33u\nCo out o 470u\nRe o 0 50m\nC2 in out 100u\nRL out 0 10\n", { "LM2596-5" }, 1e-2, 1e-6);   // its GND pin at the output, on a rising supply
    auto shorted = start("V1 in 0 12\nX1 in 0 sw out 0 LM2596-5\nD1 0 sw SD\nL1 sw out 33u\nCo out o 220u\nRe o 0 60m\nRL out 0 10m\n", { "LM2596-5" }, 3e-3, 1e-6);
    auto modules = start("V1 a 0 PWL(0 0 2m 48)\nX1 a 0 p n URB4805\nR1 p n 2.5\nRg n 0 1meg\nV3 c 0 24\nX3 c 0 r R-78E5.0-0.5\nR3 r 0 10\nX4 a 0 pp 0 nn DCDC-DUAL params: vo=15 io=0.2 vin=48 vmin=18\nR4 pp 0 75\nR5 nn 0 750\n", { "URB4805", "R-78E5.0-0.5", "DCDC-DUAL" }, 4e-2, 2e-5);
    const Run b = buck.get(), u = boost.get(), i = inverting.get(), s = shorted.get(), m = modules.get();
    for (const Run* r : { &b, &u, &i, &s, &m }) EQ(r->error, "");
    WITHIN(b.mean("V(out)", 6.4e-3, 7e-3), 5.0, 0.004);
    WITHIN(b.swing("I(l1)", 6.4e-3, 7e-3), 5.45 * (1 - 5.45 / 11.3) / (33e-6 * 150e3), 0.06);   // volts x time off / L, the diode's 0.45 V included
    CHECK_MSG(b.swing("V(out)", 3.5e-3, 6e-3) < 0.4, "a load step moves it " + std::to_string(b.swing("V(out)", 3.5e-3, 6e-3)));
    WITHIN(u.mean("V(out)", 5.4e-3, 6e-3), 1.25 * 19.2, 0.004);
    WITHIN(i.mean("V(out)", 9e-3, 1e-2), -5.0, 0.004);
    CHECK_MSG(s.most("I(l1)", 1e-3, 3e-3) < 4.5 * 1.35 && s.most("I(l1)", 1e-3, 3e-3) > 3.6, "shorted: " + std::to_string(s.most("I(l1)", 1e-3, 3e-3)) + " A");
    CHECK_MSG(std::fabs(m.mean("V(p)", 0.035, 0.04) - m.mean("V(n)", 0.035, 0.04) - 5) < 0.05, "URB4805 " + std::to_string(m.mean("V(p)", 0.035, 0.04)));
    WITHIN(-m.mean("I(v1)", 0.035, 0.04), 10 / 0.83 / 48 + (3 + 0.3) / 0.85 / 48, 0.12);   // the two on that supply, by their efficiencies
    WITHIN(m.mean("V(r)", 0.035, 0.04), 5.0, 0.01);
    WITHIN(m.mean("V(pp)", 0.035, 0.04), 15.0, 0.02);
    WITHIN(m.mean("V(nn)", 0.035, 0.04), -15.0, 0.02);
}

TEST(converters_controllers) {   // the frequency that the datasheet's formula gives, and the regulated output
    auto mc = start("V1 in 0 25\nRsc in ipk 0.33\nX1 ipk sw tc 0 fb in ipk ipk MC34063\nCt tc 0 470p\nD1 0 sw SD\nL1 sw out 220u\nCo out o 470u\nRe o 0 50m\nR1 fb 0 1.2k\nR2 out fb 3.6k\nRL out 0 20\n", { "MC34063" }, 1.2e-2, 1e-6);
    auto osc = start("V1 in 0 5\nX1 c 0 tc 0 0 in in c MC34063\nRc in c 5\nCt tc 0 1n\n", { "MC34063" }, 1e-3, 1e-7);
    auto uc = start("V1 in 0 PWL(0 0 100u 12)\nX1 comp fb cs rt 0 g in ref UC3843\nRt ref rt 10k\nCt rt 0 3.3n\nL1 in sw 47u\nM1 sw gg s SW\nRg g gg 10\nRs s 0 50m\nRf s cs 1k\nCf cs 0 470p\nD1 sw out SD\nCo out o 220u\nRe o 0 30m\nR1 out fb 21.5k\nR2 fb 0 2.5k\nRc comp x 15k\nCc x fb 22n\nCp comp fb 220p\nRL out 0 48\n", { "UC3843" }, 8e-3, 4e-7);
    auto half = start("V1 in 0 PWL(0 0 100u 18)\nX1 comp 0 0 rt 0 g in ref UC3844\nRt ref rt 10k\nCt rt 0 3.3n\nRg g 0 1k\n", { "UC3844" }, 1e-3, 1e-7);
    auto tl = start("V1 in 0 15\nX1 0 ref fb 0 ct rt 0 in e1 e2 in in 0 ref ref 0 TL494\nR1 e1 0 1k\nR2 e2 0 1k\nRt rt 0 10k\nCt ct 0 1n\nVf fb 0 1.7\n", { "TL494" }, 5e-4, 1e-7);
    const Run m = mc.get(), o = osc.get(), u = uc.get(), h = half.get(), t = tl.get();
    for (const Run* r : { &m, &o, &u, &h, &t }) EQ(r->error, "");
    WITHIN(m.mean("V(out)", 1e-2, 1.2e-2), 5.0, 0.02);
    WITHIN(o.frequency("V(tc)", 1.0, 2e-4, 1e-3), 33e3, 0.05);
    WITHIN(u.mean("V(out)", 7e-3, 8e-3), 24.0, 0.01);
    WITHIN(u.frequency("V(rt)", 2.0, 2e-3, 8e-3), 52e3, 0.06);                  // the typical value at 10k and 3.3 nF
    WITHIN(h.frequency("V(g)", 5.0, 3e-4, 1e-3), 26e3, 0.06);                    // the '844 leaves out every second pulse
    WITHIN(t.frequency("V(e1)", 5.0, 1e-4, 5e-4), 1.1 / (10e3 * 1e-9), 0.06);
    WITHIN(t.mean("V(e1)", 1e-4, 5e-4), 14.0 * 2.0 / 3.0, 0.08);                 // on while ct (0 to 3 V) is above 1.7 - 0.7 V
}

TEST(converters_nested_definitions) {   // two parts that share an inner one, a definition inside another, one name at two levels
    const Library a = readLibrary("* the inner one\n.subckt CORE x y params: r=1k\nR1 x y {r}\n.ends\n* one\n.subckt P1 x y\nXa x y CORE params: r=2k\n.ends\n* two\n.subckt P2 x y\nXa x y P1\nXb x y CORE\n.ends\n");
    CHECK_MSG(a.warnings.empty(), a.warnings.empty() ? "" : a.warnings[0]);
    CHECK(a.subckt("P2") != nullptr);
    if (a.subckt("P2") == nullptr) return;
    const auto ohms = [](const std::string& deck) { return 1 / -solveDC(readSpice(deck).circuit).currents.at("v1"); };
    NEAR(ohms("t\nV1 a 0 1\n" + a.subckt("P2")->text + "\nX1 a 0 P2\n.end\n"), 1 / (1 / 2e3 + 1 / 1e3), 1e-3);
    NEAR(ohms("t\nV1 a 0 1\n" + a.subckt("P2")->text + "\n" + a.subckt("P1")->text + "\nX1 a 0 P2\nX2 a 0 P1\n.end\n"), 1 / (2 / 2e3 + 1 / 1e3), 1e-3);
    const std::string two = "t\nV1 a 0 1\n.subckt IN x y\nR1 x y 1k\n.ends\n.subckt OUT x y\n.subckt IN x y\nR1 x y 3k\n.ends\nX1 x y IN\n.ends\nX1 a 0 OUT\nX2 a 0 IN\n.end\n";
    NEAR(ohms(two), 1 / (1 / 3e3 + 1 / 1e3), 1e-3);   // the nearest definition of that name counts
}
