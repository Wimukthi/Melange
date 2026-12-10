// src/core/sim_montecarlo.cpp - montecarlo.h: tolerances resolved per part, Monte Carlo circuits drawn from
// splitmix64, statistics, and the worst-case corners.
#include "montecarlo.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <numbers>

namespace ohm {
namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

uint64_t mix(uint64_t x) {   // splitmix64
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}

double unit(uint64_t h) { return static_cast<double>(h >> 11) * 0x1.0p-53; }   // [0, 1)

/// The circuit with every varied parameter at nominal * factor[k].
Circuit withFactors(const Circuit& c, const std::vector<Varied>& v, const std::vector<double>& factor) {
    Circuit out = c;
    for (size_t k = 0; k < v.size(); ++k)
        for (Component& comp : out.components)
            if (comp.id == v[k].part) comp.set(v[k].param, v[k].nominal * factor[k]);
    return out;
}

const MeasureResult* findMeasure(const StepResult& r, const std::string& name) {
    for (const MeasureResult& m : r.measures)
        if (m.name == name) return &m;
    return nullptr;
}

/// The value of a measurement in a run, or the reason it has none.
bool valueOf(const StepResult& r, const std::string& name, double& v, std::string& why) {
    if (!r.error.empty()) {
        why = r.error;
        return false;
    }
    const MeasureResult* m = findMeasure(r, name);
    if (m == nullptr || !m->error.empty()) {
        why = m == nullptr ? name + " was not measured" : m->error;
        return false;
    }
    v = m->value;
    return true;
}

}  // namespace

std::vector<Tolerance> defaultTolerances() {
    return { { "", "R", "value", 0.01, Tolerance::Dist::Uniform },
             { "", "C", "value", 0.10, Tolerance::Dist::Uniform },
             { "", "L", "value", 0.10, Tolerance::Dist::Uniform } };
}

std::vector<Varied> resolveTolerances(const Circuit& c, const std::vector<Tolerance>& tols) {
    for (const Tolerance& t : tols) {
        if (!(t.rel >= 0 && t.rel < 1)) throw CircuitError("A tolerance must be at least 0 and below 1 (100 %)");
        if (t.part.empty() == t.type.empty()) throw CircuitError("A tolerance names a part or a part type, not both");
        if (!t.part.empty() && std::none_of(c.components.begin(), c.components.end(),
                                            [&](const Component& p) { return lower(p.id) == lower(t.part); }))
            throw CircuitError("There is no part named " + t.part + " for its tolerance");
    }
    std::vector<Varied> out;
    for (const Component& comp : c.components) {
        std::vector<const Tolerance*> mine;   // by parameter: the type's entry, replaced by the part's own
        for (int pass = 0; pass < 2; ++pass)
            for (const Tolerance& t : tols) {
                const bool match = pass == 0 ? t.part.empty() && t.type == comp.type : lower(t.part) == lower(comp.id);
                if (!match) continue;
                const auto same = std::find_if(mine.begin(), mine.end(), [&](const Tolerance* m) { return m->param == t.param; });
                if (same != mine.end()) *same = &t;
                else mine.push_back(&t);
            }
        for (const Tolerance* t : mine) {
            if (t->rel == 0) continue;
            Varied v;
            v.part = comp.id;
            v.param = t->param;
            v.nominal = comp.get(t->param);   // throws when the type has no such parameter
            v.rel = t->rel;
            v.dist = t->dist;
            out.push_back(v);
        }
    }
    return out;
}

Circuit monteCarloCircuit(const Circuit& c, const std::vector<Varied>& v, uint64_t seed, int run) {
    std::vector<double> factor(v.size());
    for (size_t k = 0; k < v.size(); ++k) {
        const uint64_t h = mix(mix(mix(seed) ^ static_cast<uint64_t>(run)) ^ static_cast<uint64_t>(k));
        const double u1 = unit(h), u2 = unit(mix(h));
        if (v[k].dist == Tolerance::Dist::Uniform) {
            factor[k] = 1 + v[k].rel * (2 * u1 - 1);
        } else {
            const double z = std::sqrt(-2 * std::log(1 - u1)) * std::cos(2 * std::numbers::pi * u2);
            factor[k] = 1 + v[k].rel / 3 * z;
        }
    }
    return withFactors(c, v, factor);
}

std::vector<StepResult> runMonteCarlo(const Circuit& c, const Analysis& a, const std::vector<Tolerance>& tols, int runs,
                                      uint64_t seed, const std::vector<Measure>& measures, JobPool* pool, const RunControl& control) {
    if (runs < 1 || runs > 100000) throw CircuitError("Monte Carlo needs 1 to 100,000 runs");
    const std::vector<Varied> v = resolveTolerances(c, tols);
    std::vector<std::vector<double>> points;
    for (int k = 0; k < runs; ++k) points.push_back({ static_cast<double>(k) });
    return runPoints([c, v, seed](const std::vector<double>& at) { return monteCarloCircuit(c, v, seed, static_cast<int>(at[0])); },
                     points, a, measures, pool, control);
}

std::vector<MeasureStats> measureStats(const std::vector<StepResult>& runs) {
    std::vector<MeasureStats> out;
    std::vector<std::string> names;
    for (const StepResult& r : runs)
        for (const MeasureResult& m : r.measures)
            if (std::find(names.begin(), names.end(), m.name) == names.end()) names.push_back(m.name);
    for (const std::string& n : names) {
        MeasureStats s;
        s.name = n;
        std::vector<double> vals;
        for (const StepResult& r : runs) {
            double v = 0;
            std::string why;
            if (valueOf(r, n, v, why)) vals.push_back(v);
            else ++s.failed;
        }
        s.count = static_cast<int>(vals.size());
        if (!vals.empty()) {
            double sum = 0;
            for (double v : vals) sum += v;
            s.mean = sum / static_cast<double>(vals.size());
            double sq = 0;
            for (double v : vals) sq += (v - s.mean) * (v - s.mean);
            s.sigma = vals.size() > 1 ? std::sqrt(sq / static_cast<double>(vals.size() - 1)) : 0.0;
            s.min = *std::min_element(vals.begin(), vals.end());
            s.max = *std::max_element(vals.begin(), vals.end());
        }
        out.push_back(s);
    }
    return out;
}

WorstCase runWorstCase(const Circuit& c, const Analysis& a, const std::vector<Tolerance>& tols, const std::vector<Measure>& measures,
                       JobPool* pool, const RunControl& control, int allCornersUpTo) {
    WorstCase w;
    w.varied = resolveTolerances(c, tols);
    const size_t n = w.varied.size();
    std::vector<std::string> names;
    for (const Measure& m : measures)
        if (m.analysis == a.type) names.push_back(m.name);
    if (names.empty()) throw CircuitError("The worst case needs a measurement of the analysis");
    // a point is one sign per varied parameter (+1, -1, 0 = nominal)
    const std::vector<Varied> v = w.varied;
    const CircuitAt at = [c, v](const std::vector<double>& signs) {
        std::vector<double> f(v.size());
        for (size_t k = 0; k < v.size(); ++k) f[k] = 1 + signs[k] * v[k].rel;
        return withFactors(c, v, f);
    };
    std::vector<std::vector<double>> points{ std::vector<double>(n, 0.0) };
    w.allCorners = static_cast<int>(n) <= allCornersUpTo;
    if (w.allCorners) {
        for (size_t mask = 0; mask < (size_t{ 1 } << n); ++mask) {
            std::vector<double> s(n);
            for (size_t k = 0; k < n; ++k) s[k] = (mask >> k) & 1 ? 1.0 : -1.0;
            points.push_back(s);
        }
    } else {
        for (size_t k = 0; k < n; ++k) {
            std::vector<double> s(n, 0.0);
            s[k] = 1;
            points.push_back(s);
        }
    }
    std::vector<StepResult> runs = runPoints(at, points, a, measures, pool, control);
    if (!w.allCorners) {   // the two corners of each measurement from the signs of its changes
        std::vector<std::vector<double>> corners;
        for (const std::string& name : names) {
            std::vector<double> up(n, 1.0);
            double base = 0;
            std::string why;
            if (valueOf(runs[0], name, base, why))
                for (size_t k = 0; k < n; ++k) {
                    double v1 = 0;
                    if (valueOf(runs[k + 1], name, v1, why) && v1 < base) up[k] = -1;
                }
            std::vector<double> down(n);
            for (size_t k = 0; k < n; ++k) down[k] = -up[k];
            corners.push_back(up);
            corners.push_back(down);
        }
        std::vector<StepResult> more = runPoints(at, corners, a, measures, pool, control);
        for (StepResult& r : more) runs.push_back(std::move(r));
    }
    w.runs = static_cast<int>(runs.size());
    for (size_t mi = 0; mi < names.size(); ++mi) {
        WorstRange r;
        r.name = names[mi];
        std::string why;
        if (!valueOf(runs[0], r.name, r.nominal, why)) {
            r.error = why;
            w.ranges.push_back(r);
            continue;
        }
        r.low = r.high = r.nominal;   // without varied parameters the only circuit is the nominal one
        // the runs that decide: every corner, or the two chosen for this measurement
        size_t from = 1, to = runs.size();
        if (!w.allCorners) {
            from = 1 + n + 2 * mi;
            to = from + 2;
        }
        bool first = true;
        for (size_t k = from; k < to; ++k) {
            double val = 0;
            if (!valueOf(runs[k], r.name, val, why)) {
                r.error = why;
                break;
            }
            std::vector<int> corner;
            for (double s : runs[k].at) corner.push_back(static_cast<int>(s));
            if (first || val < r.low) {
                r.low = val;
                r.lowCorner = corner;
            }
            if (first || val > r.high) {
                r.high = val;
                r.highCorner = corner;
            }
            first = false;
        }
        w.ranges.push_back(r);
    }
    return w;
}

}  // namespace ohm
