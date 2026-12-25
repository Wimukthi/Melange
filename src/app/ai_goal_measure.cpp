// src/app/ai_goal_measure.cpp - ai_goal_check.h: what a circuit does, measured as the live scope measures it.  The run goes on
// until the numbers stay the same when it lasts twice as long, and its time base is made to suit the wave.
#include "ai_goal_bench.h"

#include "../core/sch_net.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace ohm {

namespace {

using By = GoalKind::By;
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

bool named(const GoalCheck& c, const char* key) { return std::string(c.kind->key) == key; }

/// Many slices span much of the whole swing: whole cycles hide in one.
bool aliased(const Curve& c) {
    const double swing = c.m.max - c.m.min;
    const auto n = std::count_if(c.points.begin(), c.points.end(), [&](const Curve::Point& p) { return p.hi - p.lo > 0.35 * swing; });
    return swing > 1e-3 * std::abs(c.m.mean) + 1e-12 && static_cast<double>(n) > 0.25 * static_cast<double>(c.points.size());
}

/// Makes the time base show 2 to 40 cycles of the wave, starting from the one there; the wave then, or without cycles when
/// it does not swing.
Curve tune(GoalBench& b, const std::string& probe) {
    Curve c = b.curve(probe);
    for (int k = 0; k < 7; ++k) {
        const size_t cycles = levelsOf(c, b.perDiv()).rising.size();
        const double swing = c.m.max - c.m.min;
        double next = 0;
        if (swing <= 1e-6 * std::max(std::abs(c.m.max), std::abs(c.m.min)) + 1e-9) {   // steady, or between two edges far apart
            if (k > 0 || b.range(probe) <= 1e-3 * std::max(std::abs(c.m.max), std::abs(c.m.min)) + 1e-6) return c;
            next = b.perDiv() * 10;
        } else if (aliased(c)) next = b.perDiv() / 10;
        else if (cycles < 3) next = b.perDiv() * 4;
        else if (cycles > 40) next = b.perDiv() * 10 / static_cast<double>(cycles);
        next = next > 0 ? goalTimeBase(next) : 0;
        if (next == 0 || next == b.perDiv() || b.late || k == 6) return c;
        const double was = b.perDiv();
        if (next > was && 10 * next / b.dt() > 1.5 * GoalBench::kMostSteps) {
            b.slower = next;
            return c;
        }
        b.base(next);
        b.run(10.5 * next);
        if (b.late && next > was) return c;     // a longer screen was not to be had
        c = b.curve(probe);
    }
    return c;
}

/// The edge itself as large as it can be: the window around it is narrowed until the edge is a good part of it.
double edgeTime(GoalBench& b, const std::string& probe, const std::string& key) {
    double v = measureValue(key, b.curve(probe), nullptr, b.perDiv());
    const double cycle = measureValue("period", b.curve(probe), nullptr, b.perDiv());
    for (int k = 0; k < 6 && v == v && v < 0.02 * 10 * b.perDiv() && !b.late; ++k) {
        // The newest screen has an edge somewhere: smaller screens, one after another, until one has it.
        const double was = b.perDiv(), next = goalTimeBase(std::max(was / 20, v * 0.6));
        if (!(next < was) || !(cycle > 0)) break;
        b.base(next);
        double w = kNaN;
        for (double t = 0; t < 2.2 * cycle && !b.late && w != w; t += 6 * next) {
            b.run(6 * next);
            if (t > 6 * next) w = measureValue(key, b.curve(probe), nullptr, next);
        }
        if (w != w) break;
        v = w;
    }
    return v;
}

struct Look {
    double value = kNaN, swing = 0;
    std::string error;
};

/// One check on the wave as it is now.
Look look(GoalBench& b, const GoalCheck& c, const std::string& probe) {
    Look l;
    if (c.kind->by == By::Wave) {
        const Curve w = tune(b, probe);
        l.swing = w.m.max - w.m.min;
        const bool edge = named(c, "rise") || named(c, "fall");
        if (levelsOf(w, b.perDiv()).rising.size() < 2) l.error = l.swing <= 1e-6 * std::max(std::abs(w.m.max), std::abs(w.m.min)) + 1e-9 ? "it stays steady at " + measureText(w.m.mean, MeasureUnit::Value, c.amps ? "A" : "V") : "it shows no regular wave";
        else l.value = edge ? edgeTime(b, probe, c.kind->scope) : measureValue(c.kind->scope, w, nullptr, b.perDiv());
        if (l.error.empty() && l.value != l.value) l.error = "the wave has no clear " + std::string(c.kind->label);
        return l;
    }
    Curve w = b.curve(probe);
    const std::string key = c.kind->scope;
    if (key == "mean" || key == "rms" || key == "acrms") {
        if (aliased(w)) w = tune(b, probe);
        if (key != "acrms") l.value = measureValue(key == "mean" ? "cmean" : "crms", w, nullptr, b.perDiv());   // whole cycles
    }
    if (l.value != l.value) l.value = measureValue(key, w, nullptr, b.perDiv());
    if (l.value != l.value) l.error = "there is nothing to measure";
    return l;
}

/// The time base a check asks for, 0 when any will do.
double wanted(const GoalCheck& c) {
    if (!(c.target > 0)) return 0;
    if (named(c, "frequency")) return goalTimeBase(0.5 / c.target);
    if (named(c, "period")) return goalTimeBase(0.5 * c.target);
    if (named(c, "hightime") || named(c, "lowtime")) return goalTimeBase(c.target);
    if (named(c, "settle")) return goalTimeBase(0.3 * c.target);
    return 0;
}

bool close(const Look& a, const Look& b, const GoalCheck& c) {
    if (a.value != a.value || b.value != b.value) return a.value != a.value && b.value != b.value;
    if (c.kind->by == By::Wave && std::abs(a.swing - b.swing) > 0.2 * std::max(a.swing, b.swing)) return false;
    return std::abs(a.value - b.value) <= std::max(0.2 * c.within, 1e-9 * std::abs(b.value));
}

/// After it has settled: twice as long until nothing changes.
void steady(const Schematic& s, const std::vector<GoalCheck>& checks, const std::vector<std::string>& probes, const std::vector<size_t>& mine, GoalRun& out, GoalBench& b) {
    double base = 0, wave = 0;
    for (const size_t k : mine)
        if (base == 0) base = wanted(checks[k]);
    if (base == 0) base = s.secondsPerDiv;
    double needs = 0;
    for (int again = 0; again < 5; ++again) {
        b.start(base, needs);
        std::vector<Look> before(checks.size()), now(checks.size());
        std::vector<bool> settled(checks.size(), false);
        double done = 0;
        bool finer = false, dies = false;
        for (double screens = 2; screens <= 16384 && !finer; screens *= 2) {
            b.base(base);
            b.run(std::max(10.5 * base, 10 * base * screens - b.time()));
            if (!b.error().empty()) {
                out.error = b.error();
                return;
            }
            if (b.late && done > 0) break;      // the numbers of before stand
            done = b.time();
            bool all = true;
            for (const size_t k : mine) {
                if (b.perDiv() != base && checks[k].kind->by == By::Level) b.base(base), b.run(10.5 * base);
                now[k] = look(b, checks[k], probes[k]);
                if (b.slower > base && again < 4) {   // begin again with longer steps
                    base = b.slower;
                    finer = true;
                    break;
                }
                if (checks[k].kind->by == By::Wave && now[k].error.empty()) {
                    wave = b.perDiv();
                    const double period = 1 / std::max(1e-12, measureValue("freq", b.curve(probes[k]), nullptr, b.perDiv()));
                    if (again < 4 && needs == 0 && period == period && b.dt() > period / 100) needs = period / 200, finer = true;
                }
                settled[k] = screens > 2 && close(before[k], now[k], checks[k]) && (now[k].error.empty() || screens >= 32);
                dies = dies || (screens > 2 && checks[k].kind->by == By::Wave && now[k].swing < 0.5 * before[k].swing);
                all = all && settled[k];
            }
            before = now;
            if (b.late || (all && !finer)) break;
        }
        if (finer) continue;                    // with steps that suit this wave
        for (const size_t k : mine) {
            out.readings[k].value = now[k].error.empty() ? now[k].value : before[k].value;
            out.readings[k].error = now[k].error;
            if (now[k].error.empty() && dies && !settled[k]) out.readings[k].error = "the wave dies away";
            else if (now[k].error.empty() && !settled[k]) out.readings[k].note = "it was still changing after " + spaced(formatValue(done, "s"));
        }
        out.dt = b.dt();
        out.perDiv = wave > 0 ? wave : base;
        return;
    }
}

/// The first screen after switching on.
void firstScreen(const Schematic& s, const std::vector<GoalCheck>& checks, const std::vector<std::string>& probes, const std::vector<size_t>& mine, GoalRun& out, GoalBench& b) {
    double base = 0;
    for (const size_t k : mine)
        if (base == 0) base = wanted(checks[k]);
    if (base == 0) base = s.secondsPerDiv;
    for (int k = 0; k < 4; ++k, base = goalTimeBase(base * 5)) {
        b.start(base);
        b.run(10 * base);
        if (!b.error().empty()) {
            out.error = b.error();
            return;
        }
        bool longer = false;
        for (const size_t n : mine) {
            const GoalCheck& c = checks[n];
            GoalReading& r = out.readings[n];
            r = {};
            const Curve w = b.curve(probes[n]);
            if (w.points.empty()) {
                r.error = "there is nothing to measure";
                continue;
            }
            const bool rise = named(c, "rise"), over = named(c, "overshoot"), settle = named(c, "settle");
            if (!rise && !over && !settle) {
                r.value = measureValue(c.kind->scope, w, nullptr, b.perDiv());
                if (r.value != r.value) r.error = "the first screen shows no regular wave";
                continue;
            }
            // From where it starts to where it stays: the mean of the last twentieth.
            const auto mid = [](const Curve::Point& p) { return 0.5 * (p.lo + p.hi); };
            const size_t tail = std::max<size_t>(1, w.points.size() / 20);
            double end = 0;
            for (size_t i = w.points.size() - tail; i < w.points.size(); ++i) end += mid(w.points[i]) / static_cast<double>(tail);
            double earlier = 0;                 // still on its way: the mean of a tenth before that is another
            for (size_t i = w.points.size() - 4 * tail; i < w.points.size() - 3 * tail && w.points.size() > 40; ++i) earlier += mid(w.points[i]) / static_cast<double>(tail);
            const double from = mid(w.points.front()), step = end - from;
            const bool moving = w.points.size() > 40 && std::abs(end - earlier) > 2e-3 * std::abs(step);
            const auto way = [&](const Curve::Point& p, bool far) { return (((step > 0) == far ? p.hi : p.lo) - from) / step; };
            double in = 0, top = 1, ten = -1, ninety = -1;
            for (const Curve::Point& p : w.points) {
                const double far = way(p, true), near = way(p, false);
                if (far > 1.02 || near < 0.98) in = p.x;
                top = std::max(top, far);
                if (ten < 0 && far >= 0.1) ten = p.x;
                if (ninety < 0 && far >= 0.9) ninety = p.x;
            }
            if (!(std::abs(step) > 1e-9)) r.error = "it does not change after switching on";
            else if (in > 9 || moving) r.error = "it has not settled after " + spaced(formatValue(10 * base, "s")), longer = true;
            else r.value = (settle ? in : rise ? ninety - ten : 0) * b.perDiv();
            if (over && r.error.empty()) r.value = 100 * (top - 1);
        }
        out.perDiv = base;
        out.dt = b.dt();
        if (!longer || b.late || base >= 1) return;
    }
}

/// Probes for what has none: at a pin of the net, or for a part's current.
std::string probeFor(Schematic& s, const GoalCheck& c, size_t k) {
    if (c.probe.size() < 4 || c.probe[1] != '(') return c.probe;
    const std::string of = c.probe.substr(2, c.probe.size() - 3);
    Part p;
    p.type = Part::Type::Probe;
    p.comp.id = "goal" + std::to_string(k + 1);
    if (c.amps) {
        p.comp.model = of;
        for (const Part& q : s.parts)
            if (q.comp.id == of) p.pos = q.pos;
    } else {
        const Netlist n = buildNetlist(s);
        for (const Part& q : s.parts) {
            const auto it = n.pinNodes.find(q.comp.id);
            if (it == n.pinNodes.end()) continue;
            const std::vector<Pt> at = pinPositions(q);
            for (size_t i = 0; i < at.size() && i < it->second.size(); ++i)
                if (it->second[i] == of) p.pos = at[i];
        }
    }
    s.parts.push_back(p);
    return p.comp.id;
}

/// A gain by AC is for a tiny signal: with the drawing's own sine the live wave must show it too, or it clips.
bool liveGain(const Schematic& s, const GoalCheck& c, double& amplitude) {
    if (!named(c, "gain") && !named(c, "gaindb")) return false;
    int waves = 0;
    bool own = false;
    for (const Part& p : s.parts) {
        if (p.type != Part::Type::Component || (p.comp.type != "V" && p.comp.type != "I") || p.comp.get("wave") == 0) continue;
        ++waves;
        if (p.comp.id != c.source || p.comp.get("wave") != 1 || std::abs(p.comp.get("freq") - c.at) > 0.01 * c.at) continue;
        own = p.comp.get("amplitude") != 0;
        amplitude = std::abs(p.comp.get("amplitude"));
    }
    return own && waves == 1;
}

}  // namespace

GoalRun goalMeasure(const Schematic& drawn, const std::vector<GoalCheck>& checks, const std::atomic<bool>* cancel, double wall) {
    GoalRun out;
    out.readings.resize(checks.size());
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(static_cast<long long>(wall * 1000));
    try {
        Schematic s = drawn;
        s.ghosts = false;
        std::vector<std::string> probes;
        for (size_t k = 0; k < checks.size(); ++k) probes.push_back(probeFor(s, checks[k], k));
        std::vector<GoalCheck> all = checks;    // and, behind them, the swing of the live wave beside each gain
        std::vector<std::pair<size_t, double>> gains;
        for (size_t k = 0; k < checks.size(); ++k) {
            double amplitude = 0;
            if (!liveGain(s, checks[k], amplitude)) continue;
            GoalCheck c = checks[k];
            c.kind = &*std::find_if(goalKinds().begin(), goalKinds().end(), [](const GoalKind& q) { return std::string(q.key) == "pkpk"; });
            c.within = 0.1 * amplitude;
            c.op = '<';
            all.push_back(c);
            probes.push_back(probes[k]);
            gains.push_back({ k, amplitude });
        }
        out.readings.resize(all.size());
        std::vector<size_t> late, first;
        bool ac = false;
        for (size_t k = 0; k < all.size(); ++k) {
            if (all[k].kind->by == By::Ac) ac = true;
            else (all[k].first ? first : late).push_back(k);
        }
        GoalBench b(s, cancel, end);
        if (!first.empty()) firstScreen(s, all, probes, first, out, b);
        if (!late.empty() && out.error.empty()) {
            const double perDiv = out.perDiv, dt = out.dt;
            steady(s, all, probes, late, out, b);
            if (!first.empty()) out.perDiv = perDiv, out.dt = dt;
        }
        if (first.empty() && late.size() == gains.size()) out.perDiv = out.dt = 0;   // only gains: the drawing's own time base
        if (ac && out.error.empty()) goalMeasureAc(s, checks, out, cancel);
        for (size_t g = 0; g < gains.size(); ++g) {
            GoalReading& r = out.readings[gains[g].first];
            const GoalReading& live = out.readings[checks.size() + g];
            if (!r.error.empty() || !live.error.empty() || live.value != live.value) continue;
            const double shown = live.value / (2 * gains[g].second), gain = all[gains[g].first].db ? std::pow(10.0, r.value / 20) : r.value;
            if (gain > 0 && std::abs(shown - gain) > 0.1 * gain)
                r.note = "the live wave shows only " + formatValue(shown) + " times: it is clipped, or not a clean sine";
        }
    } catch (const Cancelled&) {
        throw;
    } catch (const CircuitError& e) {
        out.error = e.what();
    }
    out.readings.resize(checks.size());
    for (size_t k = 0; k < checks.size(); ++k) {
        goalJudge(checks[k], out.readings[k]);
        if (out.readings[k].reached && out.readings[k].note.find("clipped") != std::string::npos) out.readings[k].reached = false, out.readings[k].miss = 2;
    }
    return out;
}

}  // namespace ohm
