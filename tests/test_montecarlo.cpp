// tests/test_montecarlo.cpp - montecarlo.h: tolerances per part and type, the draws (reproducible, in the band, the
// Gaussian's spread), Monte Carlo on a pool and alone, statistics, and the worst case by all corners and by
// sensitivities, both against the exact limits of a divider.
#include <cmath>
#include "check.h"
#include "../src/core/montecarlo.h"

using namespace ohm;

namespace {

Component part(const std::string& id, const std::string& type, std::vector<std::string> nodes, double value) {
    Component c;
    c.id = id;
    c.type = type;
    c.nodes = std::move(nodes);
    c.set(type == "V" ? "offset" : "value", value);
    return c;
}

/// 10 V into R1 (top) and R2 (bottom), 1 k each, out between them; and a capacitor that does nothing at DC.
Circuit divider() {
    Circuit c;
    c.components = { part("V1", "V", { "in", "0" }, 10), part("R1", "R", { "in", "out" }, 1e3), part("R2", "R", { "out", "0" }, 1e3),
                     part("C1", "C", { "out", "0" }, 1e-9) };
    return c;
}

Analysis op() { return Analysis{}; }

std::vector<Measure> vout() { return { parseMeasure(Analysis::Type::OP, "vo", { "find", "v(out)", "at=0" }, "") }; }

}  // namespace

TEST(mc_tolerances) {
    const Circuit c = divider();
    auto v = resolveTolerances(c, defaultTolerances());
    CHECK(v.size() == 3 && v[0].part == "R1" && v[0].rel == 0.01 && v[2].part == "C1" && v[2].rel == 0.1 && v[1].nominal == 1e3);
    v = resolveTolerances(c, { { "", "R", "value", 0.01 }, { "r1", "", "value", 0.05, Tolerance::Dist::Gauss }, { "C1", "", "value", 0 } });
    CHECK(v.size() == 2 && v[0].part == "R1" && v[0].rel == 0.05 && v[0].dist == Tolerance::Dist::Gauss && v[1].rel == 0.01);
    THROWS(resolveTolerances(c, { { "R9", "", "value", 0.01 } }));
    THROWS(resolveTolerances(c, { { "R1", "", "gain", 0.01 } }));
    THROWS(resolveTolerances(c, { { "R1", "", "value", 1.5 } }));
    THROWS(resolveTolerances(c, { { "R1", "R", "value", 0.1 } }));
    THROWS(resolveTolerances(c, { { "", "", "value", 0.1 } }));
}

TEST(mc_draws) {
    const Circuit c = divider();
    const std::vector<Varied> u{ { "R1", "value", 1e3, 0.05, Tolerance::Dist::Uniform } };
    const std::vector<Varied> g{ { "R1", "value", 1e3, 0.03, Tolerance::Dist::Gauss } };
    CHECK(monteCarloCircuit(c, u, 7, 3).components[1].get("value") == monteCarloCircuit(c, u, 7, 3).components[1].get("value"));
    CHECK(monteCarloCircuit(c, u, 7, 3).components[1].get("value") != monteCarloCircuit(c, u, 7, 4).components[1].get("value"));
    CHECK(monteCarloCircuit(c, u, 7, 3).components[1].get("value") != monteCarloCircuit(c, u, 8, 3).components[1].get("value"));
    double lo = 2e3, hi = 0, sum = 0, sq = 0;
    const int n = 20000;
    for (int k = 0; k < n; ++k) {
        const double r = monteCarloCircuit(c, u, 1, k).components[1].get("value");
        lo = std::min(lo, r);
        hi = std::max(hi, r);
        const double x = monteCarloCircuit(c, g, 1, k).components[1].get("value") / 1e3 - 1;
        sum += x;
        sq += x * x;
    }
    CHECK(lo >= 950 && hi <= 1050 && lo < 951 && hi > 1049);   // fills the band, never leaves it
    const double mean = sum / n, sigma = std::sqrt(sq / n - mean * mean);
    NEAR(mean, 0, 0.0005);
    NEAR(sigma, 0.01, 0.0003);   // rel / 3
    CHECK(monteCarloCircuit(c, u, 1, 0).components[2].get("value") == 1e3);   // R2 does not vary
}

TEST(mc_runs_and_stats) {
    const Circuit c = divider();
    JobPool pool(4);
    const std::vector<Tolerance> t{ { "", "R", "value", 0.01 } };
    const auto runs = runMonteCarlo(c, op(), t, 200, 42, vout(), &pool);
    const auto alone = runMonteCarlo(c, op(), t, 200, 42, vout(), nullptr);
    CHECK(runs.size() == 200 && runs[17].at == std::vector<double>{ 17 });
    for (size_t k = 0; k < runs.size(); ++k) CHECK(runs[k].measures[0].value == alone[k].measures[0].value);
    const auto s = measureStats(runs);
    CHECK(s.size() == 1 && s[0].name == "vo" && s[0].count == 200 && s[0].failed == 0);
    NEAR(s[0].mean, 5, 0.005);
    CHECK(s[0].min >= 4.95 - 1e-12 && s[0].max <= 5.05 + 1e-12 && s[0].sigma > 0.005 && s[0].sigma < 0.03);
    THROWS(runMonteCarlo(c, op(), t, 0, 1, vout(), nullptr));
}

TEST(mc_worst_case) {   // the divider's limits: 10 * 0.99 / 2 and 10 * 1.01 / 2
    const Circuit c = divider();
    JobPool pool(4);
    const std::vector<Tolerance> t{ { "", "R", "value", 0.01 } };
    const WorstCase w = runWorstCase(c, op(), t, vout(), &pool);
    CHECK(w.allCorners && w.runs == 5 && w.ranges.size() == 1 && w.ranges[0].error.empty());
    NEAR(w.ranges[0].nominal, 5, 1e-6);
    NEAR(w.ranges[0].low, 4.95, 1e-6);
    NEAR(w.ranges[0].high, 5.05, 1e-6);
    CHECK((w.ranges[0].highCorner == std::vector<int>{ -1, 1 }) && (w.ranges[0].lowCorner == std::vector<int>{ 1, -1 }));
    const WorstCase s = runWorstCase(c, op(), t, vout(), &pool, {}, 0);   // by the sensitivities
    CHECK(!s.allCorners && s.runs == 1 + 2 + 2);
    NEAR(s.ranges[0].low, 4.95, 1e-6);
    NEAR(s.ranges[0].high, 5.05, 1e-6);
    THROWS(runWorstCase(c, op(), t, {}, &pool));
}

TEST(mc_worst_case_ladder) {   // eleven resistors: the sensitivities find the same corners as all 2048
    Circuit c;
    c.components.push_back(part("V1", "V", { "n0", "0" }, 1));
    for (int k = 0; k < 11; ++k) {
        const std::string a = "n" + std::to_string(k), b = "n" + std::to_string(k + 1);
        c.components.push_back(part("RS" + std::to_string(k), "R", { a, k == 10 ? "out" : b }, 1e3 * (k + 1)));
        if (k < 10) c.components.push_back(part("RP" + std::to_string(k), "R", { b, "0" }, 5e3));
    }
    c.components.push_back(part("RL", "R", { "out", "0" }, 2e3));
    std::vector<Tolerance> some;
    for (int k = 0; k < 11; ++k) some.push_back({ "RS" + std::to_string(k), "", "value", 0.05 });
    JobPool pool(4);
    const WorstCase all = runWorstCase(c, op(), some, vout(), &pool, {}, 11);
    const WorstCase sens = runWorstCase(c, op(), some, vout(), &pool);
    CHECK(all.allCorners && all.runs == 2049 && !sens.allCorners && sens.runs == 1 + 11 + 2);
    NEAR(sens.ranges[0].low, all.ranges[0].low, 1e-12);
    NEAR(sens.ranges[0].high, all.ranges[0].high, 1e-12);
    CHECK(sens.ranges[0].highCorner == all.ranges[0].highCorner && all.ranges[0].low < all.ranges[0].nominal);
}
