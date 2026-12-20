// src/app/engine_scope.cpp - scope() with its trigger and measurements, and computeBode.
#include "engine_internal.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace ohm {

namespace {

/// The voltage a slice stands for: its middle.
double midOf(const EngineSlice& s) { return 0.5 * (s.lo + s.hi); }

}  // namespace

void Engine::setTrigger(const ScopeTrigger& t) {
    const Hold hold(*this);
    p->trig = t;
}
const ScopeTrigger& Engine::trigger() const { return p->trig; }

std::vector<Curve> curvesOf(const ScopeCapture& cap, double t0, double span) {
    std::vector<Curve> out;
    const double perDiv = span / 10.0;
    for (size_t k = 0; k < cap.probes.size() && k < cap.data.size(); ++k) {
        Curve curve;
        curve.probe = cap.probes[k];
        // The window's slices, at most 2000 points, each the extremes of its group, x in divisions.
        const auto thin = [&](const std::vector<Curve::Point>& d) {
            std::vector<Curve::Point> out;
            const auto from = std::lower_bound(d.begin(), d.end(), t0, [](const Curve::Point& p, double t) { return p.x < t; });
            const auto to = std::lower_bound(from, d.end(), t0 + span, [](const Curve::Point& p, double t) { return p.x < t; });
            const size_t n = static_cast<size_t>(to - from);
            const size_t stride = n > 2000 ? (n + 1999) / 2000 : 1;
            out.reserve(n / stride + 1);
            for (size_t j = 0; j < n; j += stride) {
                Curve::Point pt{std::clamp((from[static_cast<std::ptrdiff_t>(j)].x - t0) / perDiv, 0.0, 10.0), from[static_cast<std::ptrdiff_t>(j)].lo,
                                from[static_cast<std::ptrdiff_t>(j)].hi};
                for (size_t q = j + 1; q < std::min(n, j + stride); ++q) {
                    pt.lo = std::min(pt.lo, from[static_cast<std::ptrdiff_t>(q)].lo);
                    pt.hi = std::max(pt.hi, from[static_cast<std::ptrdiff_t>(q)].hi);
                }
                out.push_back(pt);
            }
            return out;
        };
        curve.points = thin(cap.data[k]);
        if (k < cap.ghosts.size())
            for (const std::vector<Curve::Point>& g : cap.ghosts[k]) curve.ghosts.push_back(thin(g));
        if (!curve.points.empty()) {
            double lo = std::numeric_limits<double>::max(), hi = -lo, sum = 0;
            for (const Curve::Point& pt : curve.points) {
                lo = std::min(lo, pt.lo);
                hi = std::max(hi, pt.hi);
                sum += 0.5 * (pt.lo + pt.hi);
            }
            curve.m.min = lo;
            curve.m.max = hi;
            curve.m.mean = sum / static_cast<double>(curve.points.size());
            // The frequency: rising crossings of the middle level with 10 % hysteresis, interpolated.
            const double vspan = hi - lo;
            const double mid = 0.5 * (lo + hi);
            const double hyst = 0.1 * vspan;
            bool armed = 0.5 * (curve.points.front().lo + curve.points.front().hi) < mid;
            double first = 0, last = 0;
            int count = 0;
            for (size_t i = 1; i < curve.points.size(); ++i) {
                const double v0 = 0.5 * (curve.points[i - 1].lo + curve.points[i - 1].hi);
                const double v1 = 0.5 * (curve.points[i].lo + curve.points[i].hi);
                if (v0 < mid && v1 >= mid && armed) {
                    const double tc = t0 + (curve.points[i - 1].x + (mid - v0) / (v1 - v0) * (curve.points[i].x - curve.points[i - 1].x)) * perDiv;
                    if (count == 0) first = tc;
                    last = tc;
                    ++count;
                    armed = false;
                }
                if (v1 < mid - hyst) armed = true;
            }
            if (count >= 2 && last > first) {
                curve.m.freq = static_cast<double>(count - 1) / (last - first);
                curve.m.hasFreq = true;
            }
            // The 1-2-5 step that shows the curve in at most 7 divisions, around 0 when it fits.  Not finer than
            // 1 uV or 1 uA a division, nor than a ten-thousandth of its level: a flat line stays flat, not numerical noise.
            double vpd = 1;
            if (vspan > 0) {
                const double fitSpan = std::max({vspan, 7e-6, 1e-4 * std::max(std::abs(lo), std::abs(hi))});
                const double e = std::pow(10.0, std::floor(std::log10(fitSpan / 7.0)));
                vpd = 10.0 * e;
                for (const double s : {1.0, 2.0, 5.0})
                    if (fitSpan / (s * e) <= 7.0) {
                        vpd = s * e;
                        break;
                    }
            }
            curve.voltsPerDiv = vpd;
            curve.centre = std::max(std::abs(lo), std::abs(hi)) <= 3.5 * vpd ? 0.0 : 0.5 * (lo + hi);
        }
        out.push_back(std::move(curve));
    }
    return out;
}

/// Where scope()'s screen starts, as the trigger says; the state filled in.  Reads the rings in place.
double Engine::Impl::screenStart(const Impl& I, ScopeState* state) {
    const Ring first{I.probes[0]};
    const double screen = 10.0 * I.spDiv;
    const double tFirst = first[0].t;
    const double tEnd = first[first.size() - 1].t + I.sliceW;
    size_t src = 0;   // the probe the trigger names, else the first
    for (size_t k = 0; k < I.probes.size(); ++k)
        if (I.probes[k].id == I.trig.source) src = k;
    const Ring sd{I.probes[src]};
    double level = I.trig.level;
    if (I.trig.autoLevel) {   // the middle of what the source did in the last three screens
        double lo = std::numeric_limits<double>::max(), hi = -lo;
        for (int i = sd.lower(tEnd - 3 * screen); i < sd.size(); ++i) {
            lo = std::min(lo, sd[i].lo);
            hi = std::max(hi, sd[i].hi);
        }
        level = sd.size() == 0 ? 0.0 : 0.5 * (lo + hi);
    }
    if (state != nullptr) {
        state->level = level;
        state->source = I.probes[src].id;
    }
    if (I.trig.mode == ScopeTrigger::Mode::Roll) return tEnd - screen;   // the newest at the right edge, also before a screen has passed
    if (tEnd - tFirst < screen) return tFirst;                         // before one screen has passed: the newest data
    // The newest edge through the level whose screen - `pos` of it before the edge, the rest after - is all kept.
    const double before = I.trig.pos * screen;
    const bool up = I.trig.slope != ScopeTrigger::Slope::Falling, down = I.trig.slope != ScopeTrigger::Slope::Rising;
    for (int i = sd.size() - 1; i >= 1; --i) {
        const EngineSlice& s0 = sd[i - 1];
        const EngineSlice& s1 = sd[i];
        const double v0 = midOf(s0), v1 = midOf(s1);
        if ((up && v0 < level && v1 >= level) || (down && v0 > level && v1 <= level)) {
            const double tc = s0.t + (level - v0) / (v1 - v0) * (s1.t - s0.t);
            if (tc - before + screen <= tEnd && tc - before >= tFirst) {
                if (state != nullptr) {
                    state->triggered = true;
                    state->edge = tc;
                }
                return tc - before;
            }
            if (tc - before < tFirst) break;   // older edges have even less history before them
        }
    }
    return tEnd - screen;
}

/// The capture of [from, to) of every probe, with the screen that starts at t0.
ScopeCapture Engine::Impl::captureOf(const Impl& I, double from, double to, double t0) {
    ScopeCapture cap;
    cap.t0 = t0;
    cap.span = 10.0 * I.spDiv;
    const Ring first{I.probes[0]};
    cap.first = first[0].t;
    cap.end = first[first.size() - 1].t + I.sliceW;
    for (const Probe& pr : I.probes) {
        const Ring r{pr};
        cap.probes.push_back(pr.id);
        std::vector<Curve::Point>& d = cap.data.emplace_back();
        const int b = r.lower(from), e = r.lower(to);
        d.reserve(static_cast<size_t>(std::max(0, e - b)));
        for (int i = b; i < e; ++i) d.push_back({r[i].t, r[i].lo, r[i].hi});
        // The same probe in each tolerance ghost that still runs (its ring is filled slice for slice with this one).
        std::vector<std::vector<Curve::Point>>& gs = cap.ghosts.emplace_back();
        const size_t k = cap.data.size() - 1;
        for (const Ghost& g : I.ghosts) {
            if (!g.sim || k >= g.probes.size()) continue;
            const Ring gr{g.probes[k]};
            std::vector<Curve::Point>& gd = gs.emplace_back();
            const int gb = gr.lower(from), ge = gr.lower(to);
            gd.reserve(static_cast<size_t>(std::max(0, ge - gb)));
            for (int i = gb; i < ge; ++i) gd.push_back({gr[i].t, gr[i].lo, gr[i].hi});
        }
    }
    return cap;
}

std::vector<Curve> Engine::scope(ScopeState* state) const {
    const Hold hold(*this);
    const Impl& I = *p;
    if (state != nullptr) *state = ScopeState{};
    if (!I.sim || !I.err.empty() || I.probes.empty() || I.probes[0].count == 0) return {};
    const double t0 = Impl::screenStart(I, state), screen = 10.0 * I.spDiv;
    if (state != nullptr) state->t0 = t0;
    return curvesOf(Impl::captureOf(I, t0, t0 + screen, t0), t0, screen);
}

ScopeCapture Engine::capture(ScopeState* state) const {
    const Hold hold(*this);
    const Impl& I = *p;
    if (state != nullptr) *state = ScopeState{};
    if (!I.sim || !I.err.empty() || I.probes.empty() || I.probes[0].count == 0) return {};
    const double t0 = Impl::screenStart(I, state);
    return Impl::captureOf(I, -std::numeric_limits<double>::max(), std::numeric_limits<double>::max(), t0);
}

BodeData computeBode(const Schematic& s, const RunControl& control) {
    if (control.cancel != nullptr && control.cancel->load()) throw Cancelled();
    BodeData b;
    try {
        const Netlist net = buildNetlist(s);
        std::string source;
        for (const Part& part : s.parts)
            if (part.type == Part::Type::Component && (part.comp.type == "V" || part.comp.type == "I") &&
                part.comp.wave().type != Wave::Type::DC) {
                source = part.comp.id;
                break;
            }
        if (source.empty()) {
            b.error = "There is no source to sweep: every V and I source is DC";
            return b;
        }
        std::vector<double> freqs(200);
        for (int i = 0; i < 200; ++i) freqs[static_cast<size_t>(i)] = std::pow(10.0, 1.0 + 5.0 * i / 199.0);
        const AcResult ac = solveAC(net.circuit, source, freqs);
        b.source = source;
        b.freqs = std::move(freqs);
        for (const auto& [probe, node] : net.probes) {
            if (net.probeParts.count(probe) != 0) continue;   // a current probe: the Bode plot shows voltages
            const auto it = ac.db.find(node);
            const auto phase = ac.phaseDeg.find(node);
            if (it == ac.db.end() || phase == ac.phaseDeg.end()) continue;
            b.db[probe] = it->second;
            b.phaseDeg[probe] = phase->second;
        }
    } catch (const CircuitError& e) {
        b.error = e.what();
    }
    return b;
}

}  // namespace ohm