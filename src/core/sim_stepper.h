// src/core/sim_stepper.h - the transient stepping shared by the Simulator and the transient
// analysis: one System, the solution and state copies for the retries, and runStep/runSubsteps.
// Internal to the simulator core.
#pragma once
#include "sim_digital.h"
#include "sim_settle.h"
#include "sim_snap.h"
#include "sim_system.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace ohm::sim {

/// The state of a fixed-step transient run: the System, the solution and the device state at the
/// last accepted point, and the buffers of the retries.  Both Simulator and the transient analysis
/// of analysis.h step with this, so that there is one stepping implementation.  A run starts from
/// the parts' ic values; startFromOperatingPoint() replaces that with the operating point.
struct Stepper {
    explicit Stepper(const Circuit& c)
        : sys(c),
          x(static_cast<size_t>(sys.dim()), 0.0),
          saveX(x),
          stepX(x),
          saveNow(sys.now),
          savePrev(sys.prev),
          savePrev2(sys.prev),
          stepNow(sys.now),
          stepPrev(sys.prev) {
        lastDelta.assign(static_cast<size_t>(sys.nodeCount()), 0.0);
        flipped.assign(static_cast<size_t>(sys.nodeCount()), 0);
        settleBuffers.anchor.resize(x.size());
        settleBuffers.anchorNow.resize(sys.now.size());
        sys.startTransient(x, false);  // the simulation starts from the ic values, no operating point
        if (sys.digital) sys.digital->start(false);
        for (const std::unique_ptr<Device>& d : sys.devices)
        {
            if (d->snaps()) opAmps = true;
            if (d->remembers()) delays.push_back(d.get());
        }
    }

    /// The operating point first, then the state follows from it: what a transient without uic does.
    void startFromOperatingPoint() {
        operatingPoint(sys, x);
        sys.startTransient(x, true);
        if (sys.digital) sys.digital->start(true);
    }

    /// The present point is saved, so that a failed step can be retried from it.
    void save() {
        saveX = x;
        saveNow = sys.now;
        savePrev = sys.prev;
        savePrev2 = sys.prev2;
        if (sys.digital) saveLogic = sys.digital->state;
        savedTime = time;
        savedLastH = lastH;
    }

    /// Puts back what save() kept.
    void restore() {
        x = saveX;
        sys.now = saveNow;
        sys.prev = savePrev;
        sys.prev2 = savePrev2;
        if (sys.digital) sys.digital->state = saveLogic;
        time = savedTime;
        for (Device* d : delays) d->rewind(time);
        lastH = savedLastH;
    }

    /// One step of size h; backwardEuler picks the stiff integration.  True when it converged.
    /// `mayFlip` also looks for a state far from the present one, see sim_settle.h.  False with cutAt set: a gate's
    /// output begins to change at cutAt, within the step; not when `force`.
    bool runStep(double h, bool backwardEuler, bool mayFlip = false, bool force = true) {
        cutAt = Digital::kNever;
        Pass p;
        p.mode = Pass::Mode::Transient;
        p.t = time + h;  // sources are evaluated at the end of the step
        p.h = h;
        p.trapezoidal = !backwardEuler && !gear;
        p.gear = !backwardEuler && gear && lastH > 0;   // Gear-2 needs a step before this one
        if (gear && !backwardEuler && !p.gear) p.trapezoidal = false;   // no step before: backward Euler
        p.h1 = lastH;
        p.gmin = kGmin;
        p.sourceScale = 1;
        p.search = search;
        stepX = x;
        stepNow = sys.now;
        stepPrev = sys.prev;  // the starting state, for the retries below
        bool ok = sys.newton(p, x, 50, false);
        // Positive feedback can make Newton jump for ever between the linear region and a limit:
        // try again from the starting state with every op-amp at a rail, and accept the result
        // only when it is a true solution.
        if (!ok && opAmps) ok = snapRetry(sys, p, x, stepX, stepNow, 50, false);
        if (!ok && mayFlip) {
            x = stepX;
            sys.now = stepNow;
            ok = settle(sys, p, x, settleBuffers);
        }
        if (!ok) return false;
        if (sys.digital) {
            cutAt = sys.digital->commit(time, time + h, stepX, x, force);
            if (cutAt != Digital::kNever) return false;
        }
        sys.accept();  // the state of every C and L moves to the end of the step
        time += h;
        for (Device* d : delays) d->accepted(time, x.data());
        lastH = h;
        watchRinging(backwardEuler || gear);   // Gear-2 damps the fast modes itself
        return true;
    }

    /// Trapezoidal integration does not damp a mode much faster than the step: when a diode that
    /// carried an inductor's current turns off, the node it leaves floating jumps up and down on every
    /// step, for ever.  A node whose change has reversed on two steps in a row, by more than 1 mV and by
    /// comparable amounts, is ringing like that: the next step is backward Euler, which damps it at once.
    /// A real waveform reverses at most once in a row unless it has fewer than four steps per period.
    void watchRinging(bool backwardEuler) {
        bool ringing = false;
        for (size_t k = 0; k < lastDelta.size(); ++k) {
            if (sys.digital && sys.digital->quiet[k] != 0) continue;   // a digital net's levels do not ring
            const double d = x[k] - stepX[k], before = lastDelta[k];
            const bool flip = !backwardEuler && d * before < 0.0 && std::fabs(d) > 1e-3 + 1e-3 * std::fabs(x[k]) &&
                              std::fabs(d) < 3.0 * std::fabs(before) && std::fabs(before) < 3.0 * std::fabs(d);
            if (flip && flipped[k]) ringing = true;
            flipped[k] = flip ? 1 : 0;
            lastDelta[k] = d;
        }
        if (ringing) {
            beNext = true;
            std::fill(flipped.begin(), flipped.end(), static_cast<unsigned char>(0));
        }
    }

    /// The same span of time as `count` backward Euler substeps.
    bool runSubsteps(double h, int count, bool mayFlip) {
        for (int k = 0; k < count; ++k)
            if (!runStep(h / static_cast<double>(count), true, mayFlip)) return false;
        return true;
    }

    System sys;
    std::vector<double> x, saveX, stepX, saveNow, savePrev, savePrev2, stepNow, stepPrev;
    double time = 0, savedTime = 0;
    bool gear = false;                   ///< Gear-2 instead of trapezoidal (SPICE method=gear)
    double lastH = 0, savedLastH = 0;    ///< the last accepted step, for Gear-2
    long long stepCount = 0;
    LogicState saveLogic;
    double cutAt = Digital::kNever;      ///< see runStep
    SettleBuffers settleBuffers;
    bool opAmps = false;
    std::vector<Device*> delays;         ///< the parts with a history of their own (Device::remembers)
    bool search = false;                 ///< see Pass::search; only for a step that fails in every other way
    std::vector<double> lastDelta;       ///< every node's change in the last step, for watchRinging()
    std::vector<unsigned char> flipped;  ///< 1: the node's change reversed in the last step
    bool beNext = true;  // the first step, the step after update() and the step after ringing are backward Euler
};

}  // namespace ohm::sim