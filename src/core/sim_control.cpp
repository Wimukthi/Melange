// src/core/sim_control.cpp - the transient step control of sim_control.h.
#include "sim_control.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace ohm::sim {

namespace {

constexpr double kLteRel = 1e-4;                   ///< the truncation error allowed per step: relative,
constexpr double kLteVolts = 1e-5, kLteAmps = 1e-7;  ///< and absolute for a node voltage and a branch current
constexpr double kRestart = 1e-2;                  ///< the first step after the start or a breakpoint, of the largest step
constexpr double kMinStep = 1e-9;                  ///< the smallest step, of the largest step
/// ... but not below 0.1 ps, unless the largest step is that short itself (1e-6 of it then).  In a step of 1e-16 s the
/// current of a capacitor is C / h times a rounded voltage: rounding alone is more than Newton's tolerance.
constexpr double kShortest = 1e-13, kShortestOf = 1e-6;
constexpr int kCrawl = 40;                         ///< that many steps on end within 10 of the smallest: see advance()
double smallestStep(double hmax) { return std::max(hmax * kMinStep, std::min(kShortest, hmax * kShortestOf)); }

/// The first of the corners `at` (times within one repetition) after t (strictly), the repetitions starting at
/// `start` every `period` (0: only once).
double nextOf(const std::vector<double>& at, double start, double period, double t) {
    double best = std::numeric_limits<double>::infinity();
    const double m = period > 0 ? std::max(0.0, std::floor((t - start) / period)) : 0.0;
    for (double base = std::max(0.0, m - 1); base <= m + 1; base += 1) {
        for (double f : at) {
            const double c = start + base * period + f;
            if (c > t * (1 + 1e-12) + 1e-300 && c < best) best = c;
        }
        if (!(period > 0)) break;
    }
    return best;
}

/// The first corner of a source waveform after time t (strictly), or +infinity.  Square: the start of each period
/// and the end of its first `duty`.  Triangle: its peaks, at a quarter and three quarters of each period.  Pulse: the
/// ends of its edges.  Pwl: its points.  Sine: the end of its delay.
double nextCorner(const Wave& w, double t) {
    if (w.type == Wave::Type::Pulse) return nextOf({ 0.0, w.tr, w.tr + w.pw, w.tr + w.pw + w.tf }, w.td, w.per, t);
    if (w.type == Wave::Type::Pwl) {
        std::vector<double> at;
        for (const auto& p : w.points) at.push_back(p.first);
        return nextOf(at, w.td, w.repeat && !w.points.empty() ? w.points.back().first : 0.0, t);
    }
    if (w.type == Wave::Type::Sine) return w.td > t * (1 + 1e-12) + 1e-300 ? w.td : std::numeric_limits<double>::infinity();
    if (!(w.freq > 0)) return std::numeric_limits<double>::infinity();
    std::vector<double> at;   // fractions of a period, in [0, 1)
    if (w.type == Wave::Type::Square) {
        at = { 0.0, w.duty };
    } else if (w.type == Wave::Type::Triangle) {
        double shift = w.phaseDeg / 360.0;
        shift -= std::floor(shift);
        for (double q : { 0.25, 0.75 }) {
            double f = q - shift;
            f -= std::floor(f);
            at.push_back(f);
        }
    } else {
        return std::numeric_limits<double>::infinity();
    }
    const double period = 1.0 / w.freq, m = std::floor(t * w.freq);
    double best = std::numeric_limits<double>::infinity();
    for (double base = m - 1; base <= m + 1; base += 1)
        for (double f : at) {
            const double c = (base + f) * period;
            if (c > t * (1 + 1e-12) + 1e-300 && c < best) best = c;
        }
    return best;
}

}  // namespace

void StepControl::History::push(const std::vector<double>& now, double time) {
    std::swap(x[2], x[1]);
    std::swap(x[1], x[0]);
    std::copy(now.begin(), now.begin() + static_cast<std::ptrdiff_t>(x[0].size()), x[0].begin());
    t[2] = t[1]; t[1] = t[0]; t[0] = time;
    count = std::min(count + 1, 3);
}

StepControl::StepControl(const Stepper& st, double hmax)
    : delays_(st.delays), gear_(st.gear), nodes_(static_cast<size_t>(st.sys.nodeCount())), whole_(hmax), hmax_(hmax), hmin_(smallestStep(hmax)), h_(hmax * kRestart), lastH_(h_) {
    for (const auto& dev : st.sys.devices)
        if (dev->comp.type == "V" || dev->comp.type == "I") {
            const Wave w = dev->comp.wave();
            if (w.type != Wave::Type::DC && (w.type != Wave::Type::Sine || w.td > 0)) waves_.push_back(w);
        }
    setStepCap(0);
    for (auto& v : hist_.x) v.assign(static_cast<size_t>(st.sys.dim()), 0.0);
    if (st.sys.digital) quiet_ = st.sys.digital->quiet;
    hist_.restart(st.x, st.time);
    brk_ = nextBreak(st.time);
}

double StepControl::nextBreak(double t) const {
    double b = std::numeric_limits<double>::infinity();
    for (const Wave& w : waves_) b = std::min(b, nextCorner(w, t));
    for (const Device* d : delays_) b = std::min(b, d->nextArrival(t));
    return b;
}

void StepControl::cornerAt(double t) {
    for (Device* d : delays_) d->corner(t, hmax_);
}

void StepControl::setStepCap(int steps) {
    cap_ = steps;
    double delay = whole_;
    for (const Device* d : delays_) delay = std::min(delay, d->longestStep());
    hmax_ = delay * (steps > 0 ? 0.5 * steps : 1000.0) >= whole_ ? delay : whole_;   // a line too short to be seen is no reason to crawl
    hmin_ = smallestStep(hmax_);
    h_ = lastH_ = hmax_ * kRestart;
}

void StepControl::restart(Stepper& st) {
    setStepCap(cap_);   // a changed line has another delay
    hist_.restart(st.x, st.time);
    st.beNext = true;
    h_ = hmax_ * kRestart;
    brk_ = nextBreak(st.time);   // a changed source has other corners
}

/// The largest ratio of the estimated truncation error to the allowed one over the unknowns (the first `nodes` are
/// node voltages, the rest branch currents), for a step of order `order` (1 backward Euler, 2 trapezoidal) that
/// ended at time t with solution x.  0 when the history is too short.
double StepControl::errorRatio(const std::vector<double>& x, double t, int order) const {
    const History& h = hist_;
    const size_t nodes = nodes_;
    if (h.count < order + 1) return 0.0;
    const double step = t - h.t[0];
    // The divisions by the time spans, once: the loop is then multiplications only and vectorises.
    const double r01 = 1.0 / (t - h.t[0]), r12 = 1.0 / (h.t[0] - h.t[1]), r2 = 1.0 / (t - h.t[1]);
    const double* x0 = h.x[0].data();
    const double* x1 = h.x[1].data();
    const size_t count = h.x[0].size();
    const bool quiet = !quiet_.empty();
    double worst = 0.0;
    if (order == 1) {
        const double c = step * step;   // h^2 / 2 * |v''|, v'' = 2 dd2
        for (size_t k = 0; k < count; ++k) {
            if (quiet && quiet_[k] != 0) continue;
            // Divided differences over (t, x), (t0, x0), (t1, x1).
            const double d01 = (x[k] - x0[k]) * r01, d12 = (x0[k] - x1[k]) * r12, dd2 = (d01 - d12) * r2;
            const double lte = c * std::fabs(dd2);
            worst = std::max(worst, lte / (kLteRel * std::fabs(x[k]) + (k < nodes ? kLteVolts : kLteAmps)));
        }
        return worst;
    }
    // trapezoidal h^3 / 12 |v'''|, Gear-2 2/9 h^3 |v'''|; v''' = 6 dd3
    const double r23 = 1.0 / (h.t[1] - h.t[2]), r02 = 1.0 / (h.t[0] - h.t[2]), r3 = 1.0 / (t - h.t[2]);
    const double c = step * step * step * (gear_ ? 4.0 / 3.0 : 0.5);
    const double* x2 = h.x[2].data();
    for (size_t k = 0; k < count; ++k) {
        if (quiet && quiet_[k] != 0) continue;
        // Divided differences over (t, x), (t0, x0), (t1, x1), (t2, x2).
        const double d01 = (x[k] - x0[k]) * r01, d12 = (x0[k] - x1[k]) * r12, dd2 = (d01 - d12) * r2;
        const double d23 = (x1[k] - x2[k]) * r23, dd2b = (d12 - d23) * r02, dd3 = (dd2 - dd2b) * r3;
        const double lte = c * std::fabs(dd3);
        worst = std::max(worst, lte / (kLteRel * std::fabs(x[k]) + (k < nodes ? kLteVolts : kLteAmps)));
    }
    return worst;
}

void StepControl::advance(Stepper& st, double target) {
    int taken = 0, failed = 0, cuts = 0, crawled = 0;
    for (Device* d : delays_) d->forget(st.time);
    double cut = Digital::kNever;   // where a step has to end because of a gate that it makes change
    while (st.time < target - 1e-9 * hmin_) {
        // Past the cap the rest is taken in whole steps, whatever their error (see setStepCap).
        const bool forced = cap_ > 0 && ++taken > cap_;
        // The step: never past the output point or the next corner, and no sliver left before either.
        double end = std::min(target, brk_), logic = Digital::kNever;
        if (st.sys.digital && !forced) {
            logic = std::min({ cut, st.sys.digital->nextDrive(std::min(end, st.time + 2.5 * h_)), st.sys.digital->nextCorner(st.time) });
            logic = std::max(logic, st.time + hmin_);
            end = std::min(end, logic);
        }
        double step = std::min(h_, end - st.time);
        if (forced || end - (st.time + step) < 0.1 * step) step = end - st.time;
        else if (end - (st.time + step) < step) step = 0.5 * (end - st.time);
        const bool landsOnBreak = std::isfinite(brk_) && std::fabs(st.time + step - brk_) <= 1e-9 * hmin_ + 1e-12 * brk_;
        const bool landsOnTarget = std::fabs(st.time + step - target) <= 1e-9 * hmin_ + 1e-12 * target;

        const bool landsOnLogic = !landsOnBreak && st.time + step >= logic - 1e-9 * hmin_;
        const bool be = st.beNext;
        const double t0 = st.time;
        st.save();
        st.beNext = false;
        // A step that ends on a corner sees the source just before it: the source changes at the corner, and the
        // trapezoidal rule would otherwise spread the new value over half of this step.
        const double runH = landsOnBreak ? step * (1 - 1e-9) : step;
        const bool force = forced || cuts >= 20 || step <= 2 * hmin_;
        bool ok = st.runStep(runH, be, false, force);
        if (!ok && st.cutAt != Digital::kNever) {   // the same step again, to where the gate begins to change
            cut = st.cutAt;
            ++cuts;
            st.restore();
            st.beNext = be;
            continue;
        }
        if (!ok && st.opAmps) {   // an op-amp at a rail may have to jump to the other one (sim_settle.h)
            st.restore();
            ok = st.runStep(runH, true, true);
        }
        if (!ok) {
            st.restore();
            st.beNext = be;
            // The fallback below jumps over whatever happens within its substeps (a pulse of a switching converter), so
            // an analysis comes to it only when no step is short enough; the live Simulator has no time for that.
            if (step <= hmin_ || forced || (++failed >= 4 && cap_ > 0)) {
                // The old fallback: the whole way to the output point or the corner in backward Euler substeps that may
                // flip the circuit to a far state (sim_settle.h), then an error.  A flip needs a step of some length:
                // two transistors of an astable change over within one step, never within a sliver.
                const double span = end - st.time;
                bool done = st.runSubsteps(span, 8, true);
                if (!done) { st.restore(); done = st.runSubsteps(span, 64, true); }
                // At last with the search of Newton (Pass::search), which a source with sharp corners needs.
                st.search = true;
                for (int count : { 8, 64 })
                    if (!done) { st.restore(); done = st.runSubsteps(span, count, false); }
                st.search = false;
                if (!done) {
                    st.restore();
                    if (step <= hmin_ || forced) throw CircuitError("The simulation step did not converge; try a smaller time step");
                    // There are shorter steps than those: a switching edge needs them when the output points are far apart.
                    st.beNext = be;
                    failed = 0;
                    h_ = std::max(step / 8, hmin_);
                    continue;
                }
                st.time = end;
                lastH_ = span / 8;
                failed = 0;
                cornerAt(st.time);
                if (std::isfinite(brk_) && end >= brk_) brk_ = nextBreak(st.time);
                hist_.restart(st.x, st.time);
                st.beNext = true;
                h_ = hmax_ * kRestart;
                continue;
            }
            h_ = std::max(step / 8, hmin_);
            continue;
        }
        const int order = be ? 1 : 2;
        const double tEnd = landsOnTarget ? target : (landsOnBreak ? brk_ : t0 + step);
        const double ratio = errorRatio(st.x, tEnd, order);
        if (ratio > 1.0 && step > hmin_ && !forced) {   // too large an error: the same step again, shorter
            st.restore();
            st.beNext = be;
            h_ = std::max(hmin_, step * std::max(0.1, 0.9 * std::pow(ratio, -1.0 / (order + 1))));
            continue;
        }
        cut = Digital::kNever;
        cuts = 0;
        st.time = tEnd;   // exactly the output point or the corner, no sum of small numbers
        lastH_ = step;
        // After an ideal edge into a capacitor its current is rounding and ringing whose error never comes down, however
        // short the step.  When step after step stays that short, the jump is over: go on as after any other.
        crawled = step <= 10 * hmin_ ? crawled + 1 : 0;
        const bool crawls = crawled >= kCrawl;
        if (crawls) crawled = 0;
        if (ratio > 1.0 || crawls || landsOnBreak || landsOnLogic) {   // an accepted jump, or a corner: the history starts again
            hist_.restart(st.x, st.time);
            st.beNext = true;
            h_ = hmax_ * kRestart;
            cornerAt(st.time);
            if (landsOnBreak) brk_ = nextBreak(st.time);
            continue;
        }
        hist_.push(st.x, st.time);
        if (!delays_.empty()) brk_ = nextBreak(st.time);   // the step after a corner may have found one that arrives later
        const double grow = ratio > 0 ? 0.9 * std::pow(ratio, -1.0 / (order + 1)) : 2.0;
        h_ = std::min(hmax_, step * std::min(2.0, std::max(0.1, grow)));
    }
    st.time = target;
}

}  // namespace ohm::sim
