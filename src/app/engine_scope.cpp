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

void Engine::setTrigger(const ScopeTrigger& t) { p->trig = t; }
const ScopeTrigger& Engine::trigger() const { return p->trig; }

std::vector<Curve> Engine::scope(ScopeState* state) const {
    const Impl& I = *p;
    std::vector<Curve> out;
    if (state != nullptr) *state = ScopeState{};
    if (!I.sim || !I.err.empty() || I.probes.empty()) return out;
    // The slices of every probe, in time order.
    std::vector<std::vector<EngineSlice>> data(I.probes.size());
    for (size_t k = 0; k < I.probes.size(); ++k) {
        const Impl::Probe& pr = I.probes[k];
        data[k].reserve(static_cast<size_t>(pr.count));
        for (int i = 0; i < pr.count; ++i)
            data[k].push_back(pr.ring[static_cast<size_t>((pr.head + i) % kRingSize)]);
    }
    if (data[0].empty()) return out;
    const double screen = 10.0 * I.spDiv;
    const double tFirst = data[0].front().t;
    const double tEnd = data[0].back().t + I.sliceW;
    // The source: the probe the trigger names, else the first.
    size_t src = 0;
    for (size_t k = 0; k < I.probes.size(); ++k)
        if (I.probes[k].id == I.trig.source) src = k;
    const std::vector<EngineSlice>& sd = data[src];
    double level = I.trig.level;
    if (I.trig.autoLevel) {   // the middle of what the source did in the history kept
        double lo = std::numeric_limits<double>::max(), hi = -lo;
        for (const EngineSlice& s : sd) {
            lo = std::min(lo, s.lo);
            hi = std::max(hi, s.hi);
        }
        level = sd.empty() ? 0.0 : 0.5 * (lo + hi);
    }
    if (state != nullptr) {
        state->level = level;
        state->source = I.probes[src].id;
    }
    double t0 = tEnd - screen;
    if (tEnd - tFirst < screen) {
        t0 = tFirst;  // before one screen has passed: the newest data
    } else {
        // The newest edge through the level whose screen - `pos` of it before the edge, the rest after - is all kept.
        const double before = I.trig.pos * screen;
        const bool up = I.trig.slope != ScopeTrigger::Slope::Falling, down = I.trig.slope != ScopeTrigger::Slope::Rising;
        for (int i = static_cast<int>(sd.size()) - 1; i >= 1; --i) {
            const EngineSlice& s0 = sd[static_cast<size_t>(i - 1)];
            const EngineSlice& s1 = sd[static_cast<size_t>(i)];
            const double v0 = midOf(s0), v1 = midOf(s1);
            if ((up && v0 < level && v1 >= level) || (down && v0 > level && v1 <= level)) {
                const double tc = s0.t + (level - v0) / (v1 - v0) * (s1.t - s0.t);
                if (tc - before + screen <= tEnd && tc - before >= tFirst) {
                    t0 = tc - before;
                    if (state != nullptr) {
                        state->triggered = true;
                        state->edge = tc;
                    }
                    break;
                }
                if (tc - before < tFirst) break;   // older edges have even less history before them
            }
        }
    }
    // One curve per probe over the window [t0, t0 + screen).
    for (size_t k = 0; k < I.probes.size(); ++k) {
        Curve curve;
        curve.probe = I.probes[k].id;
        std::vector<size_t> idx;
        for (size_t i = 0; i < data[k].size(); ++i)
            if (data[k][i].t >= t0 && data[k][i].t < t0 + screen) idx.push_back(i);
        size_t stride = 1;
        if (idx.size() > 2000) stride = (idx.size() + 1999) / 2000;  // at most 2000 points
        for (size_t j = 0; j < idx.size(); j += stride) {
            const EngineSlice& s = data[k][idx[j]];
            Curve::Point pt;
            pt.x = std::clamp((s.t - t0) / I.spDiv, 0.0, 10.0);
            pt.lo = s.lo;
            pt.hi = s.hi;
            curve.points.push_back(pt);
        }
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
            const double span = hi - lo;
            const double mid = 0.5 * (lo + hi);
            const double hyst = 0.1 * span;
            bool armed = 0.5 * (curve.points.front().lo + curve.points.front().hi) < mid;
            double first = 0, last = 0;
            int count = 0;
            for (size_t i = 1; i < curve.points.size(); ++i) {
                const double v0 = 0.5 * (curve.points[i - 1].lo + curve.points[i - 1].hi);
                const double v1 = 0.5 * (curve.points[i].lo + curve.points[i].hi);
                if (v0 < mid && v1 >= mid && armed) {
                    const double tc = t0 + (curve.points[i - 1].x + (mid - v0) / (v1 - v0) *
                                                          (curve.points[i].x - curve.points[i - 1].x)) *
                                              I.spDiv;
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
            // The 1-2-5 step that shows the curve in at most 7 divisions, around 0 when it fits.
            double vpd = 1;
            if (span > 0) {
                const double e = std::pow(10.0, std::floor(std::log10(span / 7.0)));
                vpd = 10.0 * e;
                for (const double s : {1.0, 2.0, 5.0})
                    if (span / (s * e) <= 7.0) {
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