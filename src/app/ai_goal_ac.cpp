// src/app/ai_goal_ac.cpp - ai_goal_check.h: gain, cutoff and resonance of a circuit, from AC analyses: one wide sweep to find
// the place, then finer ones around it.
#include "ai_goal_check.h"

#include "../core/sch_analysis.h"

#include <algorithm>
#include <cmath>

namespace ohm {

namespace {

constexpr double kFrom = 1e-3, kTo = 1e9;       ///< Hz, of the wide sweep
constexpr int kDecade = 40;                     ///< its points a decade

struct Response {
    std::vector<double> f, db;
};

/// Runs the AC analysis; the signal's name in its result: a node with several probes has the first one's.
Dataset sweep(const Schematic& s, const GoalCheck& c, const Sweep& w, const std::atomic<bool>* cancel) {
    Analysis a;
    a.type = Analysis::Type::AC;
    a.source = c.source;
    a.sweep = w;
    RunControl control;
    control.cancel = cancel;
    return runSchematic(s, a, control);
}

const Signal& signalOf(const Dataset& d, const Schematic& s, const GoalCheck& c) {
    std::vector<std::string> names = { c.probe };
    if (c.probe.size() < 3 || c.probe[1] != '(') {
        names = { "V(" + c.probe + ")" };
        const Netlist n = buildNetlist(s);
        if (const auto part = n.probeParts.find(c.probe); part != n.probeParts.end()) {
            names = { "I(" + part->second + ")" };
        } else if (const auto node = n.probes.find(c.probe); node != n.probes.end()) {
            for (const auto& [id, at] : n.probes)
                if (at == node->second) names.push_back("V(" + id + ")");
        }
    } else if (!c.amps) {
        const Netlist n = buildNetlist(s);
        for (const auto& [id, at] : n.probes)
            if ("V(" + at + ")" == c.probe) names.push_back("V(" + id + ")");
    }
    for (const std::string& name : names)
        if (const Signal* g = d.find(name); g != nullptr && !g->re.empty()) return *g;
    throw CircuitError("the AC analysis does not show " + c.probe);
}

Response response(const Schematic& s, const GoalCheck& c, const Sweep& w, const std::atomic<bool>* cancel) {
    const Dataset d = sweep(s, c, w, cancel);
    const Signal& g = signalOf(d, s, c);
    Response r;
    r.f = d.x;
    for (size_t k = 0; k < d.x.size(); ++k) r.db.push_back(std::max(-400.0, magnitudeDb(g, k)));
    return r;
}

/// Where the response passes `level` between two points of the wide sweep.
double crossing(const Schematic& s, const GoalCheck& c, double f0, double f1, double level, const std::atomic<bool>* cancel) {
    const Response r = response(s, c, { Sweep::Scale::Linear, f0, f1, 41 }, cancel);
    for (size_t k = 1; k < r.f.size(); ++k) {
        const double a = r.db[k - 1] - level, b = r.db[k] - level;
        if ((a >= 0) != (b >= 0)) return r.f[k - 1] + a / (a - b) * (r.f[k] - r.f[k - 1]);
    }
    return std::sqrt(f0 * f1);
}

void one(const Schematic& s, const GoalCheck& c, const Response& r, GoalReading& out, const std::atomic<bool>* cancel) {
    const std::string k = c.kind->key;
    if (k == "gain" || k == "gaindb" || k == "phase") {
        const Dataset d = sweep(s, c, { Sweep::Scale::Linear, c.at, c.at, 1 }, cancel);
        const Signal& g = signalOf(d, s, c);
        const double db = magnitudeDb(g, 0);
        out.value = k == "phase" ? phaseDeg(g, 0) : k == "gaindb" ? std::max(-400.0, db) : std::pow(10.0, db / 20);
        if (k == "phase" && std::abs(c.target - out.value) > 180) out.value += c.target > out.value ? 360 : -360;   // -180 is 180
        return;
    }
    const size_t n = r.db.size(), top = static_cast<size_t>(std::max_element(r.db.begin(), r.db.end()) - r.db.begin());
    const double most = r.db[top];
    if (most < -200) {
        out.error = "nothing of " + c.source + " arrives there";
        return;
    }
    // An end counts as flat when its last decade is; the pass band is a flat end, else it is a band around the top.
    const bool flatLow = std::abs(r.db[0] - r.db[kDecade]) < 0.3 && r.db[0] > most - 40;
    const bool flatHigh = std::abs(r.db[n - 1] - r.db[n - 1 - kDecade]) < 0.3 && r.db[n - 1] > most - 40;
    if (k == "peak" || k == "peakgain") {
        if (k == "peak" && ((flatLow && most < r.db[0] + 0.05) || (flatHigh && most < r.db[n - 1] + 0.05) || top == 0 || top == n - 1)) {
            out.error = "no frequency stands out";
            return;
        }
        double lo = r.f[top > 0 ? top - 1 : 0], hi = r.f[std::min(top + 1, n - 1)], at = r.f[top], best = most;
        for (int pass = 0; pass < 3 && hi > lo; ++pass) {
            const Response z = response(s, c, { Sweep::Scale::Linear, lo, hi, 81 }, cancel);
            const size_t m = static_cast<size_t>(std::max_element(z.db.begin(), z.db.end()) - z.db.begin());
            at = z.f[m], best = z.db[m];
            lo = z.f[m > 0 ? m - 1 : 0], hi = z.f[std::min(m + 1, z.f.size() - 1)];
        }
        out.value = k == "peak" ? at : best;
        return;
    }
    const bool lowPass = flatLow && (!flatHigh || r.db[0] >= r.db[n - 1]), highPass = !lowPass && flatHigh;
    const double level = (lowPass ? r.db[0] : highPass ? r.db[n - 1] : most) - 10 * std::log10(2.0);
    double low = std::numeric_limits<double>::quiet_NaN(), high = low;
    const size_t upFrom = lowPass ? 0 : top, downFrom = highPass ? n - 1 : top;
    for (size_t i = upFrom; i + 1 < n && high != high; ++i)
        if (r.db[i] >= level && r.db[i + 1] < level) high = crossing(s, c, r.f[i], r.f[i + 1], level, cancel);
    for (size_t i = downFrom; i > 0 && low != low; --i)
        if (r.db[i] >= level && r.db[i - 1] < level) low = crossing(s, c, r.f[i - 1], r.f[i], level, cancel);
    if (k == "cutoff") out.value = highPass ? low : high;
    if (k == "highcut") out.value = highPass ? std::numeric_limits<double>::quiet_NaN() : high;
    if (k == "lowcut") out.value = lowPass ? std::numeric_limits<double>::quiet_NaN() : low;
    if (k == "bandwidth") out.value = lowPass ? high : high - low;
    if (out.value != out.value) out.error = "the gain never falls by 3 dB" + std::string(k == "highcut" ? " above" : k == "lowcut" ? " below" : "");
    else if (k == "cutoff" && !lowPass && !highPass) out.note = "it passes a band: this is its upper end";
}

}  // namespace

void goalMeasureAc(const Schematic& s, const std::vector<GoalCheck>& checks, GoalRun& run, const std::atomic<bool>* cancel) {
    for (size_t k = 0; k < checks.size(); ++k) {
        if (checks[k].kind->by != GoalKind::By::Ac) continue;
        try {
            Response wide;
            const std::string key = checks[k].kind->key;
            if (key != "gain" && key != "gaindb" && key != "phase") wide = response(s, checks[k], { Sweep::Scale::Decade, kFrom, kTo, kDecade }, cancel);
            one(s, checks[k], wide, run.readings[k], cancel);
        } catch (const Cancelled&) {
            throw;
        } catch (const CircuitError& e) {
            run.readings[k].error = e.what();
        }
    }
}

}  // namespace ohm
