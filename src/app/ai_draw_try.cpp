// src/app/ai_draw_try.cpp - ai_draw.h: a drawn circuit tried out, on a worker thread.  It runs until what is measured no
// longer changes.  A coupling capacitor may take a thousand screens to charge, which nobody waits for: then the coils and
// capacitors start with what they have once it is settled.  And its step is made smaller while that makes a difference.
#include "ai_draw.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace ohm {

namespace {

constexpr double kFirst = 25;                   ///< divisions until the first look

struct Ran {
    AiTrial t;
    double settled = 0;                         ///< the divisions after which nothing changed any more; 0: it still did
    std::vector<std::pair<std::string, double>> stored;   ///< the volts of each capacitor and the amperes of each coil then
};

/// What two looks have measured is the same: to 3 % of a signal's size, or 0.3 % of a steady value.
bool alike(const AiTrial& x, const AiTrial& y) {
    if (!x.error.empty() || !y.error.empty() || x.readings.size() != y.readings.size()) return false;
    for (size_t k = 0; k < x.readings.size(); ++k) {
        const Measurement &p = x.readings[k].m, &q = y.readings[k].m;
        const double room = std::max({ 0.03 * (q.max - q.min), 0.003 * std::max(std::abs(q.max), std::abs(q.min)), x.readings[k].of.empty() ? 1e-6 : 1e-9 });
        if (std::abs(p.max - q.max) > room || std::abs(p.min - q.min) > room) return false;
    }
    return true;
}

bool storing(const Part& p) { return p.type == Part::Type::Component && (p.comp.type == "C" || p.comp.type == "L"); }

/// Runs it from the start, looking after 25 divisions, 50, 100 ... until two looks are alike or `seconds` of computing are over.
Ran go(const Schematic& s, double seconds, const std::atomic<bool>* cancel) {
    Ran r;
    Engine g;
    g.restart(s);
    g.setTrigger(s.trigger);
    g.setSecondsPerDiv(s.secondsPerDiv);
    g.setRunning(true);
    const auto began = std::chrono::steady_clock::now();
    AiTrial before;
    double look = kFirst;
    const auto late = [&] { return std::chrono::steady_clock::now() - began > std::chrono::duration<double>(seconds); };
    const double tenthOf = s.secondsPerDiv / 10, piece = std::clamp(16 * s.dt, tenthOf / 1000, tenthOf);   // short: Stop and the clock are looked at between
    for (int tenth = 1; g.error().empty(); ++tenth) {
        if (cancel != nullptr && *cancel) throw Cancelled();
        const int pieces = static_cast<int>(std::ceil(tenthOf / piece - 1e-9));
        for (int k = 0; k < pieces && !late() && g.error().empty() && (cancel == nullptr || !*cancel); ++k) g.simulate(tenthOf / pieces);
        const bool over = late();
        if (tenth < look * 10 && !over) continue;
        AiTrial now;
        for (const Curve& c : g.scope()) {
            const auto of = g.netlist().probeParts.find(c.probe);
            now.readings.push_back({ c.probe, of == g.netlist().probeParts.end() ? "" : of->second, c.m });
        }
        r.t = now;
        if (alike(before, now)) {
            r.settled = look / 2;
            break;
        }
        if (over) break;
        before = std::move(now);
        look *= 2;
    }
    r.t.error = g.error();
    r.t.warnings = g.warnings();
    r.t.seconds = g.time();
    for (const Part& p : s.parts) {
        if (!storing(p)) continue;
        const auto at = g.netlist().pinNodes.find(p.comp.id);
        if (p.comp.type == "L") r.stored.emplace_back(p.comp.id, g.current(p.comp.id));
        else if (at != g.netlist().pinNodes.end() && at->second.size() == 2) r.stored.emplace_back(p.comp.id, g.nodeVoltage(at->second[0]) - g.nodeVoltage(at->second[1]));
    }
    return r;
}

/// The same at the operating point.
std::vector<std::pair<std::string, double>> atRest(const Schematic& s, const std::atomic<bool>* cancel) {
    std::vector<std::pair<std::string, double>> out;
    const Netlist n = buildNetlist(s);
    RunControl control;
    control.cancel = cancel;
    const Dataset d = run(n.circuit, Analysis{}, control);
    const auto of = [&](const std::string& name) { const Signal* x = d.find(name); return x == nullptr || x->re.empty() ? 0.0 : x->re[0]; };
    for (const Part& p : s.parts) {
        if (!storing(p)) continue;
        const auto at = n.pinNodes.find(p.comp.id);
        if (p.comp.type == "L") out.emplace_back(p.comp.id, of("I(" + p.comp.id + ")"));
        else if (at != n.pinNodes.end() && at->second.size() == 2) out.emplace_back(p.comp.id, of("V(" + at->second[0] + ")") - of("V(" + at->second[1] + ")"));
    }
    return out;
}

Schematic charged(Schematic s, const std::vector<std::pair<std::string, double>>& stored) {
    for (Part& p : s.parts)
        for (const auto& [id, v] : stored)
            if (storing(p) && p.comp.id == id && std::isfinite(v)) {
                char three[40];
                std::snprintf(three, sizeof three, "%.3g", std::abs(v) < 1e-9 ? 0.0 : v);
                p.comp.set("ic", std::atof(three));
            }
    return s;
}

bool moves(const AiTrial& t) {
    return std::any_of(t.readings.begin(), t.readings.end(), [](const AiReading& r) { return r.m.max - r.m.min > 0.002 * std::max(std::abs(r.m.max), std::abs(r.m.min)); });
}

/// Is `b` to be taken instead of `a`: it settles sooner, and has not gone to sleep.
bool sooner(const Ran& a, const Ran& b) { return b.t.error.empty() && b.settled > 0 && (a.settled == 0 || b.settled < a.settled) && (moves(b.t) || !moves(a.t)); }

}  // namespace

AiTrial tryDrawing(DrawTried& d, const std::atomic<bool>* cancel) {
    Schematic& s = d.sheet;
    Ran best = go(s, 1.5, cancel);
    for (int k = 0; k < 2 && !best.t.error.empty(); ++k) {   // it may only need smaller steps
        Schematic fine = s;
        fine.dt = s.dt / (k == 0 ? 5 : 25);
        Ran r = go(fine, 1.5, cancel);
        if (r.t.error.empty()) s = std::move(fine), best = std::move(r);
    }
    if (!best.t.error.empty()) return best.t;
    {
        const bool given = std::any_of(s.parts.begin(), s.parts.end(), [](const Part& p) { return storing(p) && p.comp.get("ic") != 0; });
        std::vector<std::vector<std::pair<std::string, double>>> starts;
        try {
            if (!given) starts.push_back(atRest(s, cancel));   // an oscillator with a push would sleep there
        } catch (const Cancelled&) {
            throw;
        } catch (const CircuitError&) {}   // without one, there is the other way
        const bool rest = !starts.empty();
        starts.push_back(best.stored);
        const Schematic plain = s;
        for (size_t k = 0; k < starts.size(); ++k) {
            const auto& start = starts[k];
            if (best.settled == kFirst && !(k == 0 && rest)) break;
            Schematic warm = charged(plain, start);
            Ran r = go(warm, 1.0, cancel);
            // A capacitor that takes a thousand screens to charge looks settled too: then the way from rest ends elsewhere.
            const bool crept = k == 0 && rest && r.t.error.empty() && r.settled > 0 && moves(r.t) && !alike(best.t, r.t);
            if (!crept && !sooner(best, r)) continue;
            s = std::move(warm);
            best = std::move(r);
            d.charged = true;
        }
    }
    bool same = false;
    for (int k = 0; k < 3 && !same; ++k) {
        Schematic fine = s;
        fine.dt = s.dt / 5;
        Ran r = go(fine, 1.5, cancel);
        same = r.t.error.empty() && alike(best.t, r.t);
        if (k == 2 || same || !r.t.error.empty() || r.t.seconds < 0.4 * best.t.seconds) break;   // the same, no better, or too slow
        s = std::move(fine);
        best = std::move(r);
    }
    d.sure = same && best.settled > 0;
    return best.t;
}

}  // namespace ohm
