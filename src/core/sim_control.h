// src/core/sim_control.h - the transient step control shared by the transient analysis and the live Simulator: from
// the present time to the next output point in steps chosen by the truncation error, landing exactly on the output
// point and on every corner of a square or triangle source.  Internal to the simulator core.
//
//   - The local truncation error of every unknown is estimated from divided differences of the last accepted
//     points: trapezoidal h^3/12 |v'''|, backward Euler h^2/2 |v''|.  A step whose error is above
//     kLteRel * |x| + 1e-5 V (a node) or 1e-7 A (a branch current) on some unknown is taken again, shorter; after a
//     step the next one is h * 0.9 * (tolerance / error)^(1 / (order + 1)), at most twice as long and at most hmax.
//   - Every corner is a breakpoint: a step ends on it, and after it, as at the start, the history starts again with
//     a short backward Euler step (kRestart of the largest step).
//   - A step ends where the output of a gate begins to change and where its ramp ends (sim_digital.h), and the history
//     starts again.
//   - A step is no longer than the shortest delay of a transmission line (unless that is below 1/1000 of the largest
//     step, or the live Simulator could not keep up), and ends where a corner arrives at the other end.
//   - A step that does not converge is taken again 8 times shorter.  Below the smallest step (1e-9 of the largest, but not below 0.1 ps)
//     a step is accepted whatever its error, and the history starts again: an ideal switch (an op-amp that snaps to a
//     rail) has no finite step that meets the tolerance.
#pragma once
#include "sim_stepper.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ohm::sim {

class StepControl {
public:
    /// hmax: the largest internal step.  The history starts at the stepper's present point.
    StepControl(const Stepper& st, double hmax);
    /// Advances st to exactly `target` (> st.time).  Throws CircuitError when a step fails for good; st is then back
    /// at its last accepted point.
    void advance(Stepper& st, double target);
    /// The history starts again from the present point, with a short backward Euler step (after a change of a part).
    void restart(Stepper& st);
    double lastStep() const { return lastH_; }   ///< the last accepted internal step
    /// At most `steps` controlled steps per advance() (0: no limit); past them the rest of the way is taken in whole
    /// steps whatever their error, as a fixed-step simulation would.  The live Simulator must keep up with the screen.
    void setStepCap(int steps);

private:
    struct History {
        std::vector<double> x[3];
        double t[3] = { 0, 0, 0 };
        int count = 0;   ///< points since the last restart, at most 3
        void restart(const std::vector<double>& now, double time) { count = 0; push(now, time); }
        void push(const std::vector<double>& now, double time);
    };
    double errorRatio(const std::vector<double>& x, double t, int order) const;
    double nextBreak(double t) const;
    void cornerAt(double t);   ///< the parts with a delay learn of a corner

    std::vector<Device*> delays_;   ///< Stepper::delays
    std::vector<Wave> waves_;   ///< the sources whose waveform has corners
    History hist_;
    bool gear_ = false;   ///< the stepper integrates with Gear-2: its error constant
    size_t nodes_ = 0;
    std::vector<std::uint8_t> quiet_;   ///< per unknown: 1 for a digital net, which has levels and no truncation error; empty: none
    int cap_ = 0;
    double whole_;   ///< the largest step without the lines' delays
    double hmax_, hmin_, h_, lastH_, brk_;
};

}  // namespace ohm::sim
