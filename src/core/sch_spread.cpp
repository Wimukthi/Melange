// src/core/sch_spread.cpp - an analysis of a schematic over builds of it with every part somewhere in its tolerance:
// Monte Carlo (random builds from a seed) and the worst case (the ends of the tolerances that matter).
#include "sch_spread.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>
#include <thread>
#include "step.h"

namespace ohm {

namespace {

constexpr size_t kMostCorners = 200, kAllCornersUpTo = 7;

bool same(const std::string& a, const std::string& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y)); });
}

double pointsOf(const Analysis& a) {
    if (a.type == Analysis::Type::Tran) return a.tstop / a.tstep + 1;
    if (a.type == Analysis::Type::AC || a.type == Analysis::Type::DC || a.type == Analysis::Type::Noise || (a.type == Analysis::Type::Sens && a.sensAc))
        return static_cast<double>(sweepValues(a.sweep).size());
    return 1;
}

/// The circuit with every varied value at an end of its tolerance: +1, -1, or 0 as drawn.
Circuit cornerCircuit(const Circuit& c, const std::vector<Varied>& v, const std::vector<double>& sign) {
    Circuit out = c;
    for (size_t k = 0; k < v.size(); ++k)
        for (Component& p : out.components)
            if (p.id == v[k].part) p.set(v[k].param, v[k].nominal * (1 + sign[k] * v[k].rel));
    return out;
}

/// The figures the worst case is about: the watched signals (gain for AC) at up to 200 points of the plot, and the totals.
std::vector<double> figures(const Dataset& d, const std::vector<std::string>& watched) {
    std::vector<double> out;
    const size_t stride = std::max<size_t>(1, d.x.size() / 200);
    for (const std::string& name : watched)
        if (const Signal* s = d.find(name))
            for (size_t k = 0; k < s->re.size(); k += stride) out.push_back(s->im.empty() ? s->re[k] : std::hypot(s->re[k], s->im[k]));
    for (const auto& t : d.totals) out.push_back(t.second);
    return out;
}

/// The corners worth running when there are too many: for every figure the one where each part goes the way that raised
/// it, and its opposite; the ones most figures ask for first.
std::vector<std::vector<double>> cornersOf(const std::vector<StepResult>& alone, const std::vector<std::string>& watched, size_t most) {
    const size_t n = alone.size() - 1;
    const std::vector<double> base = figures(alone[0].data, watched);
    std::vector<std::vector<double>> up(n);
    for (size_t k = 0; k < n; ++k)
        if (alone[k + 1].error.empty()) up[k] = figures(alone[k + 1].data, watched);
    std::map<std::vector<double>, int> asked;
    for (size_t f = 0; f < base.size(); ++f) {
        std::vector<double> sign(n, 1.0);
        double largest = 0;
        for (size_t k = 0; k < n; ++k)
            if (f < up[k].size()) largest = std::max(largest, std::abs(up[k][f] - base[f]));
        if (!(largest > 1e-12 * std::abs(base[f]) + 1e-300)) continue;   // nothing moves it
        for (size_t k = 0; k < n; ++k)
            if (f < up[k].size() && up[k][f] - base[f] < -1e-6 * largest) sign[k] = -1;
        if (sign[0] < 0)   // a corner and its opposite go together
            for (double& s : sign) s = -s;
        ++asked[sign];
    }
    std::vector<std::pair<int, std::vector<double>>> order;
    for (const auto& [sign, count] : asked) order.emplace_back(count, sign);
    std::stable_sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    if (order.empty()) order.emplace_back(1, std::vector<double>(n, 1.0));
    std::vector<std::vector<double>> out;
    for (auto& [count, sign] : order) {
        if (out.size() + 2 > most) break;
        out.push_back(sign);
        for (double& s : sign) s = -s;
        out.push_back(sign);
    }
    return out;
}

std::string cornerNote(const std::vector<Varied>& v, const std::vector<double>& sign) {
    std::string t;
    for (size_t k = 0; k < v.size(); ++k)
        if (sign[k] != 0) t += (t.empty() ? "" : " ") + v[k].part + (sign[k] > 0 ? "+" : "\xE2\x88\x92");
    return t;
}

}  // namespace

std::vector<OwnTolerance> ownTolerances(const std::string& text) {
    std::vector<OwnTolerance> out;
    std::vector<std::string> words;
    for (const char c : text + ",") {
        if (c == ' ' || c == '\t' || c == '%' || c == '=') {
            if (!words.empty() && !words.back().empty()) words.emplace_back();
            continue;
        }
        if (c != ',' && c != ';') {
            if (words.empty()) words.emplace_back();
            words.back() += c;
            continue;
        }
        if (!words.empty() && words.back().empty()) words.pop_back();
        if (words.empty()) continue;
        OwnTolerance o;
        o.part = words.front();
        if (words.size() < 2 || !parseValue(words.back(), o.percent) || !(o.percent >= 0 && o.percent < 100))
            throw CircuitError("Write a part and its tolerance in percent (0 to under 100), such as R1 0.1, Q1 beta 50");
        for (size_t k = 1; k + 1 < words.size(); ++k) o.param += (k > 1 ? " " : "") + words[k];
        out.push_back(o);
        words.clear();
    }
    return out;
}

std::string ownText(const std::vector<OwnTolerance>& own) {
    std::string t;
    for (const OwnTolerance& o : own) {
        char n[32];
        std::snprintf(n, sizeof n, "%.9g", o.percent);
        t += (t.empty() ? "" : ", ") + o.part + (o.param.empty() ? "" : " " + o.param) + " " + n;
    }
    return t;
}

std::vector<Varied> spreadParts(const Schematic& s, const Circuit& c, const StepOver& st) {
    const Tolerance::Dist dist = st.pick == StepOver::Pick::Bell ? Tolerance::Dist::Gauss : Tolerance::Dist::Uniform;
    std::vector<Tolerance> tols;
    Circuit drawn = c;   // without what Real mode adds to the parts
    std::erase_if(drawn.components, [](const Component& p) { return p.id.find('#') != std::string::npos; });
    const auto type = [&](const char* t, double percent) { tols.push_back({ "", t, "value", percent / 100, dist }); };
    type("R", st.tolR), type("C", st.tolC), type("L", st.tolL);
    if (s.real)
        for (const Component& p : drawn.components)
            if (p.type == "R" || p.type == "C" || p.type == "L")
                if (const RealKind* k = realKindOf(p, s.realKinds)) tols.push_back({ p.id, "", "value", std::min(realValues(*k, p).at("tol"), 0.9), dist });
    for (const OwnTolerance& o : ownTolerances(st.own)) {
        const auto p = std::find_if(drawn.components.begin(), drawn.components.end(), [&](const Component& q) { return same(q.id, o.part); });
        if (p == drawn.components.end()) throw CircuitError("There is no part named " + o.part + " for its tolerance");
        const std::vector<const ParamDef*> all = stepParams(*p);
        std::string param = all.empty() || !o.param.empty() ? "" : all.front()->name, names;
        for (const ParamDef* d : all) {
            if (same(d->name, o.param) || same(d->label, o.param)) param = d->name;
            names += (names.empty() ? "" : ", ") + d->label;
        }
        if (param.empty()) throw CircuitError(p->id + (all.empty() ? " has no value that can vary" : " has no value named " + o.param + ". It has: " + names));
        tols.push_back({ p->id, "", param, o.percent / 100, dist });
    }
    std::vector<Varied> v = resolveTolerances(drawn, tols);
    std::erase_if(v, [](const Varied& x) { return x.nominal == 0; });
    if (v.empty()) throw CircuitError("No part varies: give the resistors, capacitors or inductors a tolerance, or name a part under Other parts");
    return v;
}

Dataset runSpread(const Schematic& s, const Circuit& c, const Analysis& a, const Analysis& once,
                  const std::function<void(Dataset&)>& named, const RunControl& control) {
    checkAnalysis(a);
    const StepOver& st = a.step;
    const std::vector<Varied> v = spreadParts(s, c, st);
    const size_t n = v.size();
    const bool worst = st.pick == StepOver::Pick::Worst;
    const bool every = n <= kAllCornersUpTo;
    std::vector<std::vector<double>> points;   // random: the build's number, 0 as drawn; worst case: a sign for each part
    if (!worst) {
        for (int k = 0; k <= st.builds; ++k) points.push_back({ static_cast<double>(k) });
    } else if (every) {
        points.emplace_back(n, 0.0);
        for (size_t mask = 0; mask < (size_t{ 1 } << n); ++mask) {
            std::vector<double>& p = points.emplace_back(n, -1.0);
            for (size_t k = 0; k < n; ++k)
                if ((mask >> k) & 1) p[k] = 1;
        }
    } else {
        if (n + 3 > kMostCorners)
            throw CircuitError("The worst case takes at most " + std::to_string(kMostCorners - 3) + " parts that vary; this circuit has " + std::to_string(n) + ". Random builds have no such limit");
        points.assign(n + 1, std::vector<double>(n, 0.0));
        for (size_t k = 0; k < n; ++k) points[k + 1][k] = 1;
    }
    const double runs = static_cast<double>(worst && !every ? kMostCorners : points.size());
    if (a.type == Analysis::Type::Tran && a.tstop / a.tstep * runs > 1.02e7)
        throw CircuitError("The builds together have more than 10,000,000 steps: use fewer builds or a longer output step");

    // The probes' signals: what the worst case is about, and all that is kept when everything would take too much memory.
    std::vector<std::string> watched, save;   // as the results name them, as the circuit does
    Analysis b = once;
    for (const auto& [id, node] : buildNetlist(s).probes) {
        if (node == "0") continue;
        save.push_back("V(" + node + ")");
        watched.push_back("V(" + id + ")");
    }
    for (const Part& p : s.parts)
        if (p.type == Part::Type::Probe && !p.comp.model.empty() &&
            std::any_of(c.components.begin(), c.components.end(), [&](const Component& q) { return q.id == p.comp.model; })) {
            save.push_back("I(" + p.comp.model + ")");
            watched.push_back(save.back());
        }
    std::sort(save.begin(), save.end());
    save.erase(std::unique(save.begin(), save.end()), save.end());
    if (b.save.empty() && pointsOf(a) * runs * static_cast<double>(c.components.size() * 2) > 6e7) b.save = save;
    if (a.type == Analysis::Type::Noise) watched = { "onoise" };

    const CircuitAt at = [&](const std::vector<double>& p) {
        return worst ? cornerCircuit(c, v, p) : p[0] == 0 ? c : monteCarloCircuit(c, v, static_cast<uint64_t>(st.seed), static_cast<int>(p[0]));
    };
    // Its own threads, as a stepped run has (sch_step.cpp).
    JobPool pool(std::min(std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 1), static_cast<int>(points.size())));
    const auto go = [&](const std::vector<std::vector<double>>& list, const RunControl& rc) {
        std::vector<StepResult> r = runPoints(at, list, b, {}, &pool, rc);
        for (StepResult& one : r) named(one.data);
        return r;
    };
    std::vector<StepResult> done = go(points, worst && !every ? RunControl{ control.cancel, nullptr } : control);
    if (!done[0].error.empty()) throw CircuitError(done[0].error);
    if (worst && !every) {
        if (watched.empty())
            for (const Signal& sg : done[0].data.signals)
                if (sg.name.rfind("V(", 0) == 0 && watched.size() < 8) watched.push_back(sg.name);
        for (StepResult& r : go(cornersOf(done, watched, kMostCorners - points.size()), control)) done.push_back(std::move(r));
    }
    Dataset d = std::move(done[0].data);
    size_t worked = 0;
    for (size_t k = 1; k < done.size(); ++k) {
        Dataset& one = d.steps.emplace_back(std::move(done[k].data));
        one.stepValue = static_cast<double>(k);
        one.stepError = done[k].error;
        if (worst) one.stepNote = cornerNote(v, done[k].at);
        worked += one.stepError.empty() ? 1 : 0;
    }
    if (worked == 0) throw CircuitError("No build works. The first: " + d.steps.front().stepError);
    d.stepName = "Build";
    d.spread = worst ? Dataset::Spread::Corners : Dataset::Spread::Random;
    return d;
}

}  // namespace ohm
