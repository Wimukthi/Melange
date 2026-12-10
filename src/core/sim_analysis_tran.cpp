// src/core/sim_analysis_tran.cpp - the transient of run(): from the operating point, or from the ic values with uic,
// to tstop with the devices and the integration of the Simulator (sim_stepper.h), the step chosen by the truncation
// error.  One output point per tstep; the internal steps land exactly on every output point, so nothing is
// interpolated.
//
// Step control (SPEC.md, "Simulator method"):
//   - The local truncation error of every unknown is estimated from divided differences of the last accepted
//     points: trapezoidal h^3/12 |v'''|, backward Euler h^2/2 |v''|.  A step whose error is above
//     kLteRel * |x| + 1e-5 V (a node) or 1e-7 A (a branch current) on some unknown is taken again, shorter; after a
//     step the next one is h * 0.9 * (tolerance / error)^(1 / (order + 1)), at most twice as long and at most tmax.
//   - Every corner of a square or triangle source is a breakpoint: a step ends on it, and after it, as at t = 0, the
//     history starts again with a short backward Euler step (kRestart of the largest step).
//   - A step that does not converge is taken again 8 times shorter.  Below the smallest step (kMinStep of the largest)
//     a step is accepted whatever its error, and the history starts again: an ideal switch (an op-amp that snaps to a
//     rail) has no finite step that meets the tolerance.
#include "sim_analysis.h"
#include "sim_stepper.h"
#include "sim_wave.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

namespace ohm {

namespace {

constexpr double kLteRel = 1e-4;                   ///< the truncation error allowed per step: relative,
constexpr double kLteVolts = 1e-5, kLteAmps = 1e-7;  ///< and absolute for a node voltage and a branch current
constexpr double kRestart = 1e-2;                  ///< the first step after t = 0 or a breakpoint, of the largest step
constexpr double kMinStep = 1e-9;                  ///< the smallest step, of the largest step

/// The pass of the present time point for System::current: as Simulator::current builds it.
sim::Pass currentPass(double time, double h) {
    sim::Pass p;
    p.mode = sim::Pass::Mode::Transient;
    p.t = time;
    p.h = h;
    p.trapezoidal = true;
    p.gmin = sim::kGmin;
    p.sourceScale = 1;
    return p;
}

/// The first corner of a source waveform after time t (strictly), or +infinity.  Square: the start of each period
/// and the end of its first `duty`.  Triangle: its peaks, at a quarter and three quarters of each period.
double nextCorner(const Wave& w, double t) {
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

/// The last accepted solutions (node voltages and branch currents) and their times, newest first, for the divided
/// differences.
struct History {
    explicit History(size_t dim) { for (auto& v : x) v.assign(dim, 0.0); }
    std::vector<double> x[3];
    double t[3] = { 0, 0, 0 };
    int count = 0;   ///< points since the last restart, at most 3

    void restart(const std::vector<double>& now, double time) { count = 0; push(now, time); }
    void push(const std::vector<double>& now, double time) {
        std::swap(x[2], x[1]);
        std::swap(x[1], x[0]);
        std::copy(now.begin(), now.begin() + static_cast<std::ptrdiff_t>(x[0].size()), x[0].begin());
        t[2] = t[1]; t[1] = t[0]; t[0] = time;
        count = std::min(count + 1, 3);
    }
};

/// The largest ratio of the estimated truncation error to the allowed one over the unknowns (the first `nodes` are
/// node voltages, the rest branch currents), for a step of order `order` (1 backward Euler, 2 trapezoidal) that
/// ended at time t with solution x.  0 when the history is too short.
double errorRatio(const History& h, const std::vector<double>& x, double t, int order, size_t nodes) {
    if (h.count < order + 1) return 0.0;
    const double step = t - h.t[0];
    double worst = 0.0;
    for (size_t k = 0; k < h.x[0].size(); ++k) {
        // Divided differences over (t, x), (t0, x0), (t1, x1) [, (t2, x2)].
        const double d01 = (x[k] - h.x[0][k]) / (t - h.t[0]);
        const double d12 = (h.x[0][k] - h.x[1][k]) / (h.t[0] - h.t[1]);
        const double dd2 = (d01 - d12) / (t - h.t[1]);
        double lte;
        if (order == 1) {
            lte = step * step * std::fabs(dd2);   // h^2 / 2 * |v''|, v'' = 2 dd2
        } else {
            const double d23 = (h.x[1][k] - h.x[2][k]) / (h.t[1] - h.t[2]);
            const double dd2b = (d12 - d23) / (h.t[0] - h.t[2]);
            const double dd3 = (dd2 - dd2b) / (t - h.t[2]);
            lte = step * step * step * 0.5 * std::fabs(dd3);   // h^3 / 12 * |v'''|, v''' = 6 dd3
        }
        worst = std::max(worst, lte / (kLteRel * std::fabs(x[k]) + (k < nodes ? kLteVolts : kLteAmps)));
    }
    return worst;
}

}  // namespace

Dataset sim::runTran(const Circuit& c, const Analysis& a, const std::vector<SavedSignal>& signals,
                     const RunControl& control) {
    const long long steps = std::llround(a.tstop / a.tstep);  // run() has checked tstep, tstop and tmax
    const double hmax = a.tmax > 0 ? std::min(a.tmax, a.tstep) : a.tstep, hmin = hmax * kMinStep;
    sim::Stepper st(c);
    if (!a.uic) st.startFromOperatingPoint();
    const sim::System& sys = st.sys;

    std::vector<const Wave*> waves;   // the sources whose waveform has corners
    std::vector<Wave> waveStore;
    for (const auto& dev : sys.devices)
        if (dev->comp.type == "V" || dev->comp.type == "I") {
            const Wave w = dev->comp.wave();
            if (w.type == Wave::Type::Square || w.type == Wave::Type::Triangle) waveStore.push_back(w);
        }
    for (const Wave& w : waveStore) waves.push_back(&w);
    const auto nextBreak = [&](double t) {
        double b = std::numeric_limits<double>::infinity();
        for (const Wave* w : waves) b = std::min(b, nextCorner(*w, t));
        return b;
    };

    Dataset d;
    d.type = Analysis::Type::Tran;
    d.xName = "time";
    d.xUnit = "s";
    d.x.resize(static_cast<size_t>(steps) + 1);
    d.x[0] = 0;
    for (long long k = 1; k <= steps; ++k)
        d.x[static_cast<size_t>(k)] = static_cast<double>(k) * a.tstep;
    d.signals.resize(signals.size());
    for (size_t k = 0; k < signals.size(); ++k) {
        d.signals[k].name = signals[k].name;
        d.signals[k].unit = signals[k].current ? "A" : "V";
        d.signals[k].re.resize(static_cast<size_t>(steps) + 1);
    }

    // One point of every signal at the present time.
    const auto record = [&](size_t k, double h) {
        const sim::Pass p = currentPass(d.x[k], h);
        for (size_t j = 0; j < signals.size(); ++j) d.signals[j].re[k] = signalValue(sys, signals[j], st.x, p);
    };

    History hist(static_cast<size_t>(sys.dim()));
    hist.restart(st.x, 0.0);
    st.beNext = true;
    double h = hmax * kRestart, lastH = h, brk = nextBreak(0.0);
    record(0, h);
    for (long long k = 1; k <= steps; ++k) {
        if (control.cancel && control.cancel->load()) throw Cancelled();
        if (control.progress && (k & 15) == 0)
            control.progress->store(static_cast<double>(k) / static_cast<double>(steps));

        const double target = static_cast<double>(k) * a.tstep;
        while (st.time < target - 1e-9 * hmin) {
            // The step: never past the output point or the next corner, and no sliver left before either.
            double end = std::min(target, brk);
            double step = std::min(h, end - st.time);
            if (end - (st.time + step) < 0.1 * step) step = end - st.time;
            else if (end - (st.time + step) < step) step = 0.5 * (end - st.time);
            const bool landsOnBreak = std::isfinite(brk) && std::fabs(st.time + step - brk) <= 1e-9 * hmin + 1e-12 * brk;
            const bool landsOnTarget = std::fabs(st.time + step - target) <= 1e-9 * hmin + 1e-12 * target;

            const bool be = st.beNext;
            const double t0 = st.time;
            st.save();
            st.beNext = false;
            // A step that ends on a corner sees the source just before it: the source changes at the corner, and the
            // trapezoidal rule would otherwise spread the new value over half of this step.
            if (!st.runStep(landsOnBreak ? step * (1 - 1e-9) : step, be)) {
                st.restore();
                st.beNext = be;
                if (step <= hmin) {   // the old fallback: substeps of backward Euler, then an error
                    bool ok = st.runSubsteps(step, 8, true);
                    if (!ok) { st.restore(); ok = st.runSubsteps(step, 64, true); }
                    if (!ok) { st.restore(); throw CircuitError("The simulation step did not converge; try a smaller time step"); }
                    hist.restart(st.x, st.time);
                    st.beNext = true;
                    h = hmax * kRestart;
                    continue;
                }
                h = std::max(step / 8, hmin);
                continue;
            }
            const int order = be ? 1 : 2;
            const double tEnd = landsOnTarget ? target : (landsOnBreak ? brk : t0 + step);
            const double ratio = errorRatio(hist, st.x, tEnd, order, static_cast<size_t>(sys.nodeCount()));
            if (ratio > 1.0 && step > hmin) {   // too large an error: the same step again, shorter
                st.restore();
                st.beNext = be;
                h = std::max(hmin, step * std::max(0.1, 0.9 * std::pow(ratio, -1.0 / (order + 1))));
                continue;
            }
            st.time = tEnd;   // exactly the output point or the corner, no sum of small numbers
            lastH = step;
            if (ratio > 1.0 || landsOnBreak) {   // an accepted jump, or a corner: the history starts again
                hist.restart(st.x, st.time);
                st.beNext = true;
                h = hmax * kRestart;
                if (landsOnBreak) brk = nextBreak(st.time);
                continue;
            }
            hist.push(st.x, st.time);
            const double grow = ratio > 0 ? 0.9 * std::pow(ratio, -1.0 / (order + 1)) : 2.0;
            h = std::min(hmax, step * std::min(2.0, std::max(0.1, grow)));
        }
        st.time = target;
        record(static_cast<size_t>(k), lastH);
    }
    return d;
}

}  // namespace ohm
