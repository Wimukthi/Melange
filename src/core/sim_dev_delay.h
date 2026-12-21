// src/core/sim_dev_delay.h - the parts that remember: the transmission line T and the transfer function Laplace, and the
// history of a delayed value.  Internal to the simulator core.
#pragma once
#include "sim_dev.h"
#include "sim_transfer.h"

#include <array>
#include <limits>

namespace ohm::sim {

/// Two values against time, as far back as a delay reaches: one entry per accepted step.  Unlike the state vectors it is
/// not copied with a step; a step that is taken back takes its entries with it (rewind).
class DelayHistory {
public:
    using Two = std::array<double, 2>;
    /// `values` for ever until `t`.
    void start(double t, Two values);
    void push(double t, Two values);
    void rewind(double t);   ///< drops what is after t
    void forget(double t);   ///< nothing before t will be asked for again
    /// The values at time `at`, between entries by a parabola where the curve is smooth and a straight line at a corner.
    Two at(double at) const;
    double last() const { return e_.back().t; }
    const Two& lastValues() const { return e_.back().v; }

    /// A corner at time t, seen `delay` later as well: nextArrival() then tells when.  Only a corner that changes the slope
    /// of the values (known at the next push) counts; `h` is the largest step.
    void corner(double t, double h) { cornerAt_ = t; cornerStep_ = h; }
    double nextArrival(double t) const;
    void setDelay(double delay) { delay_ = delay; }

private:
    struct Entry {
        double t;
        Two v;
    };
    std::vector<Entry> e_{ { 0.0, { 0.0, 0.0 } } };
    size_t first_ = 0;                      ///< the entries before it are forgotten
    std::vector<double> arrivals_;          ///< sorted
    double cornerAt_ = -1, cornerStep_ = 0, delay_ = 0;
};

/// T: a transmission line between the ports a+ a- and b+ b-: impedance z0, delay td, and r, the resistance of the whole line,
/// a quarter of it at each end and half in the middle.  Two branch currents, into a+ and into b+.  With Z' = z0 + r/4 and the
/// waves w = v + (z0 - r/4) i of td ago:  va - Z' ia = k wb + (1 - k) wa,  k = 2 z0 / (2 z0 + r/2), and the other end alike.
/// In AC the resistance is spread along the line, exactly.  A step longer than td reads the waves between the last point and the one being solved.
class LineDevice final : public Device {
public:
    explicit LineDevice(Component c) : Device(std::move(c)) {}
    bool linear() const override { return true; }
    int branchCount() const override { return 2; }
    void read() override;
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override { return l.v(branches[0]); }
    void startTransient(double* prev, double* x, bool fromOperatingPoint) override;
    void loadAC(AcLoad& l) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;
    void noise(const double* x, double f, std::vector<NoiseSource>& out) const override { (void) x; (void) f; (void) out; }

    bool remembers() const override { return true; }
    void accepted(double t, const double* x) override { past_.push(t, waves(x)); }
    void rewind(double t) override { past_.rewind(t); }
    void forget(double t) override { past_.forget(t - td_); }
    void corner(double t, double h) override { past_.corner(t, h); }
    double nextArrival(double t) const override { return past_.nextArrival(t); }
    double longestStep() const override { return td_ > 0 ? td_ : std::numeric_limits<double>::infinity(); }

private:
    DelayHistory::Two waves(const double* x) const;
    double zs_ = 50, zw_ = 50, k_ = 1, td_ = 0;
    int in_[2][3] = {};         ///< port p: (p+, i) (p-, i) ...
    int own_[2][3] = {};        ///< ... and the row of its current: p+, p-, i
    int wave_[2][2][3] = {};    ///< the row of port p, the wave of port q: q+, q-, its current
    DelayHistory past_;
};

/// Laplace: out+ - out- = gain H(s) (in+ - in-), a branch current like an E; or that as a current from out+ through it to out-,
/// like a G.  H is a ratio of polynomials in s, kept as a chain of integrators scaled by the geometric middle of its poles,
/// and a delay.  State: each integrator and its derivative, and the (delayed) input.
class TransferDevice final : public Device {
public:
    explicit TransferDevice(Component c) : Device(std::move(c)) {}
    bool linear() const override { return true; }
    int branchCount() const override { return comp.get("output") == 0 ? 1 : 0; }
    void read() override;
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override;
    void startTransient(double* prev, double* x, bool fromOperatingPoint) override;
    void loadAC(AcLoad& l) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;

    bool remembers() const override { return h_.delay > 0; }
    void accepted(double t, const double* x) override { past_.push(t, { input(x), 0.0 }); }
    void rewind(double t) override { past_.rewind(t); }
    void forget(double t) override { past_.forget(t - h_.delay); }
    void corner(double t, double h) override { past_.corner(t, h); }
    double nextArrival(double t) const override { return past_.nextArrival(t); }
    double longestStep() const override { return h_.delay > 0 ? h_.delay : std::numeric_limits<double>::infinity(); }

private:
    double input(const double* x) const { return (pins[2] < 0 ? 0.0 : x[pins[2]]) - (pins[3] < 0 ? 0.0 : x[pins[3]]); }
    double rest() const { return a_.empty() ? 1.0 : a_[0] != 0 ? a_[0] : 1e-8; }   ///< a0; an integrator at rest has a gain of 1e8
    double dcGain() const { return gain_ * (a_.empty() ? d_ : d_ + c_[0] / rest()); }
    void stamp(const auto& l, auto y) const;
    Transfer h_;
    std::string read_;                ///< the text h_ was read from
    double gain_ = 1, w0_ = 1, d_ = 1;
    std::vector<double> a_, c_;       ///< x' = w0 (next), the last w0 (u - sum a x); y = sum c x + d u
    int q_ = 0, s_[8] = {};
    DelayHistory past_;
};

}  // namespace ohm::sim
