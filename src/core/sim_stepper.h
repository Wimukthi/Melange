// src/core/sim_stepper.h - the transient stepping shared by the Simulator and the transient
// analysis: one System, the solution and state copies for the retries, and runStep/runSubsteps.
// Internal to the simulator core.
#pragma once
#include "sim_settle.h"
#include "sim_snap.h"
#include "sim_system.h"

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
          stepNow(sys.now),
          stepPrev(sys.prev) {
        settleBuffers.anchor.resize(x.size());
        settleBuffers.anchorNow.resize(sys.now.size());
        sys.startTransient(x, false);  // the simulation starts from the ic values, no operating point
        for (const std::unique_ptr<Device>& d : sys.devices)
            if (d->snaps()) opAmps = true;
    }

    /// The operating point first, then the state follows from it: what a transient without uic does.
    void startFromOperatingPoint() {
        operatingPoint(sys, x);
        sys.startTransient(x, true);
    }

    /// The present point is saved, so that a failed step can be retried from it.
    void save() {
        saveX = x;
        saveNow = sys.now;
        savePrev = sys.prev;
        savedTime = time;
    }

    /// Puts back what save() kept.
    void restore() {
        x = saveX;
        sys.now = saveNow;
        sys.prev = savePrev;
        time = savedTime;
    }

    /// One step of size h; backwardEuler picks the stiff integration.  True when it converged.
    /// `mayFlip` also looks for a state far from the present one, see sim_settle.h.
    bool runStep(double h, bool backwardEuler, bool mayFlip = false) {
        Pass p;
        p.mode = Pass::Mode::Transient;
        p.t = time + h;  // sources are evaluated at the end of the step
        p.h = h;
        p.trapezoidal = !backwardEuler;
        p.gmin = kGmin;
        p.sourceScale = 1;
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
        sys.accept();  // the state of every C and L moves to the end of the step
        time += h;
        return true;
    }

    /// The same span of time as `count` backward Euler substeps.
    bool runSubsteps(double h, int count, bool mayFlip) {
        for (int k = 0; k < count; ++k)
            if (!runStep(h / static_cast<double>(count), true, mayFlip)) return false;
        return true;
    }

    System sys;
    std::vector<double> x, saveX, stepX, saveNow, savePrev, stepNow, stepPrev;
    double time = 0, savedTime = 0;
    long long stepCount = 0;
    SettleBuffers settleBuffers;
    bool opAmps = false;
    bool beNext = true;  // the first step, and the step after update(), is backward Euler
};

}  // namespace ohm::sim