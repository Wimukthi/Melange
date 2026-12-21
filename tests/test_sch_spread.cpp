// tests/test_sch_spread.cpp - Monte Carlo and the worst case of a schematic's analyses, against the formulas of dividers
// and RC filters: the ends, the mean and sigma, the seed, parts with their own tolerance, Real mode, many parts, the file.
#include <algorithm>
#include <cmath>
#include "check.h"
#include "../src/core/sch_analysis.h"

using namespace ohm;

namespace {

/// 6 V through `top` resistors of r in series (R1 ...) to the probe P1, and `type` to ground (last).
Schematic ladder(int top, double r, const char* type, double last) {
    Schematic s;
    const auto label = [&](const std::string& name, Pt at) {
        Part p;
        p.type = Part::Type::Label;
        p.comp.id = "N" + std::to_string(s.parts.size());
        p.comp.expr = name;
        p.pos = at;
        s.parts.push_back(p);
    };
    const auto add = [&](const char* t, const std::string& id, double value, const std::string& a, const std::string& b) {
        Part p;
        p.type = Part::Type::Component;
        p.comp.type = t;
        p.comp.id = id;
        p.pos = { static_cast<int>(s.parts.size()) * 10, 0 };
        p.comp.set(std::string(t) == "V" ? "offset" : "value", value);
        s.parts.push_back(p);
        const std::vector<Pt> pins = pinPositions(p);
        label(a, pins[0]);
        label(b, pins[1]);
        return pins[0];
    };
    add("V", "V1", 6, "n0", "0");
    for (int k = 0; k < top; ++k) add("R", "R" + std::to_string(k + 1), r, "n" + std::to_string(k), k + 1 == top ? "out" : "n" + std::to_string(k + 1));
    const Pt at = add(type, std::string(type) + (*type == 'R' ? std::to_string(top + 1) : "1"), last, "out", "0");
    Part p;
    p.type = Part::Type::Probe;
    p.comp.id = "P1";
    p.pos = at;
    s.parts.push_back(p);
    return s;
}

double lowest(const Dataset& d, double sign) {   // of V(P1) over the builds; sign -1: the highest
    double m = 1e9;
    for (const Dataset& one : d.steps) m = std::min(m, sign * one.find("V(P1)")->re[0]);
    return sign * m;
}

}  // namespace

TEST(spread_random_divider) {   // out = 6 R2 / (R1 + R2) with 5 % resistors: mean 3, sigma 6 / 4 * 0.05 / sqrt(3) * sqrt(2)
    const Schematic s = ladder(1, 1000, "R", 1000);
    Analysis a = defaultAnalysis(Analysis::Type::OP, s);
    setStepPart(a, buildNetlist(s).circuit, "Tolerances");
    EQ(a.step.part, "tolerance");
    a.step.tolR = 5, a.step.builds = 1000;
    const Dataset d = runSchematic(s, a);
    CHECK(d.spread == Dataset::Spread::Random && d.steps.size() == 1000);
    NEAR(d.find("V(P1)")->re[0], 3, 1e-6);   // the whole is the circuit as drawn
    double sum = 0, sq = 0;
    for (const Dataset& one : d.steps) {
        const double v = one.find("V(P1)")->re[0];
        sum += v, sq += (v - 3) * (v - 3);
    }
    NEAR(sum / 1000, 3, 0.01);
    NEAR(std::sqrt(sq / 1000), 1.5 * 0.05 / std::sqrt(3.0) * std::sqrt(2.0), 0.004);
    CHECK(lowest(d, 1) > 6 * 0.95 / 2 - 1e-6 && lowest(d, -1) < 6 * 1.05 / 2 + 1e-6);
    const Dataset again = runSchematic(s, a);
    CHECK(again.steps[7].find("V(P1)")->re[0] == d.steps[7].find("V(P1)")->re[0]);
    a.step.seed = 2;
    CHECK(runSchematic(s, a).steps[7].find("V(P1)")->re[0] != d.steps[7].find("V(P1)")->re[0]);
    a.step.pick = StepOver::Pick::Bell;   // sigma a third of the tolerance
    sq = 0;
    for (const Dataset& one : runSchematic(s, a).steps) sq += std::pow(one.find("V(P1)")->re[0] - 3, 2);
    NEAR(std::sqrt(sq / 1000), 1.5 * 0.05 / 3 * std::sqrt(2.0), 0.003);
}

TEST(spread_worst_divider) {   // the ends exactly: 6 * 1.05 / (1.05 + 0.95) and 6 * 0.95 / 2
    const Schematic s = ladder(1, 1000, "R", 1000);
    Analysis a = defaultAnalysis(Analysis::Type::OP, s);
    a.step.part = "tolerance", a.step.pick = StepOver::Pick::Worst, a.step.tolR = 5;
    Dataset d = runSchematic(s, a);
    CHECK(d.spread == Dataset::Spread::Corners && d.steps.size() == 4);
    NEAR(lowest(d, -1), 3.15, 1e-6);
    NEAR(lowest(d, 1), 2.85, 1e-6);
    CHECK(std::any_of(d.steps.begin(), d.steps.end(), [](const Dataset& o) { return o.stepNote == "R1\xE2\x88\x92 R2+" && std::abs(o.find("V(P1)")->re[0] - 3.15) < 1e-6; }));
    a.step.own = "r1 0, R2 Resistance 10%";   // a part's own goes first; the source varies only when it is named
    d = runSchematic(s, a);
    CHECK(d.steps.size() == 2);
    NEAR(lowest(d, -1), 6 * 1.1 / 2.1, 1e-6);
    a.step.own = "V1 10";
    d = runSchematic(s, a);
    CHECK(d.steps.size() == 8);
    NEAR(lowest(d, -1), 3.15 * 1.1, 1e-6);
    a.type = Analysis::Type::TF, a.source = "V1", a.output = "P1", a.step.own.clear();
    d = runSchematic(s, a);
    double top = 0;
    for (const Dataset& one : d.steps)
        for (const auto& [name, v] : one.totals)
            if (name == "transfer_function") top = std::max(top, v);
    NEAR(top, 0.525, 1e-9);
}

TEST(spread_worst_with_many_parts) {   // 12 parts: 2^12 corners, but each part alone and two corners are enough
    const Schematic s = ladder(11, 100, "R", 1000);
    Analysis a = defaultAnalysis(Analysis::Type::OP, s);
    a.step.part = "tolerance", a.step.pick = StepOver::Pick::Worst, a.step.tolR = 10;
    const Dataset d = runSchematic(s, a);
    CHECK_MSG(d.steps.size() == 14, std::to_string(d.steps.size()));
    NEAR(lowest(d, -1), 6 * 1100 / (1100 + 990.0), 1e-6);
    NEAR(lowest(d, 1), 6 * 900 / (900 + 1210.0), 1e-6);
}

TEST(spread_ac_worst_corner) {   // |H| at every frequency between the curves of RC (1 + r)(1 + c) and (1 - r)(1 - c)
    const Schematic s = ladder(1, 1000, "C", 100e-9);
    Analysis a = defaultAnalysis(Analysis::Type::AC, s);
    a.step.part = "tolerance", a.step.pick = StepOver::Pick::Worst, a.step.tolR = 5, a.step.tolC = 20;
    const Dataset d = runSchematic(s, a);
    for (size_t k = 0; k < d.x.size(); k += 9) {
        double lo = 1e9, hi = 0;
        for (const Dataset& one : d.steps) {
            const Signal* v = one.find("V(P1)");
            lo = std::min(lo, std::hypot(v->re[k], v->im[k])), hi = std::max(hi, std::hypot(v->re[k], v->im[k]));
        }
        const double w = 2 * 3.14159265358979 * d.x[k] * 1e-4;
        NEAR(lo, 1 / std::hypot(1.0, w * 1.05 * 1.2), 1e-6);
        NEAR(hi, 1 / std::hypot(1.0, w * 0.95 * 0.8), 1e-6);
    }
}

TEST(spread_real_mode_takes_the_kind) {   // a 2 % kind instead of the panel's percent
    Schematic s = ladder(1, 1000, "R", 1000);
    std::vector<std::string> w;
    s.realKinds = readRealKinds("[R: Two]\ndefault = yes\ntol = 0.02\n", w);
    s.real = true;
    Analysis a = defaultAnalysis(Analysis::Type::OP, s);
    a.step.part = "tolerance", a.step.pick = StepOver::Pick::Worst, a.step.tolR = 5;
    NEAR(lowest(runSchematic(s, a), -1), 6 * 1.02 / 2, 1e-4);
}

TEST(spread_settings) {
    const Schematic s = ladder(1, 1000, "C", 100e-9);
    Analysis a = defaultAnalysis(Analysis::Type::Tran, s);
    CHECK(formatAnalysis(a).find("tol") == std::string::npos);
    a.step.part = "tolerance", a.step.own = "V1 5, R1 0.1", a.step.seed = 4, a.step.pick = StepOver::Pick::Bell;
    CHECK(analysisSummary(a).find(", 100 builds") != std::string::npos);
    const std::string line = formatAnalysis(a);
    EQ(formatAnalysis(parseAnalysis(line)), line);
    CHECK(parseAnalysis(line).step.seed == 4 && parseAnalysis(line).step.pick == StepOver::Pick::Bell);
    setAnalysisText(a, "tolC", "20 %");
    CHECK(a.step.tolC == 20);
    EQ(ownText(ownTolerances("Q1 beta 50 %; R2=0.1%")), "Q1 beta 50, R2 0.1");
    const auto bad = [&](auto change) {
        Analysis b = a;
        change(b);
        try {
            (void) runSchematic(s, b);
        } catch (const CircuitError&) {
            return true;
        }
        return false;
    };
    CHECK(bad([](Analysis& b) { b.step.own = "R9 5"; }));
    CHECK(bad([](Analysis& b) { b.step.own = "R1"; }));
    CHECK(bad([](Analysis& b) { b.step.own = "R1 colour 5"; }));
    CHECK(bad([](Analysis& b) { b.step.tolC = 100; }));
    CHECK(bad([](Analysis& b) { b.step.builds = 1; }));
    CHECK(bad([](Analysis& b) { b.step.own.clear(), b.step.tolR = b.step.tolC = 0; }));
    CHECK(bad([](Analysis& b) { b.tstep = b.tstop / 1e6; }));   // too many steps in all
}
