// src/core/sim_digital.h - the digital side of a mixed-signal circuit: gates and flip-flops run on events, the analog
// equations only where a digital pin meets an analog part.  Internal to the simulator core.
//
// An input is high or low by thresholds with hysteresis; an output changes its part's delay after its inputs did (a
// shorter pulse disappears: inertial delay) and drives its node through a resistance.  A net with nothing but digital
// pins and one output on it is followed by the events alone, however many there are within an analog step.  An output
// that drives anything else is a bridge: an analog step ends exactly where it begins to change, it changes along a ramp,
// and a step ends where the ramp does.
//
// What changes with time is in LogicState, a plain copy, so that a step can be taken back.
#pragma once
#include <cstdint>
#include <limits>
#include <vector>
#include "sim_mcu.h"
#include "sim_micro.h"
#include "sim_system.h"

namespace ohm::sim {

class Digital;

/// Gate {out, in1, in2}, Inverter {out, in}, DFF {q, qn, d, clk, set, reset}, JKFF {q, qn, j, clk, k, set, reset};
/// the timed parts, which change at times of their own: Clock {out}, PWM {out, in}, MCU {out1..out4, in1..in4}, each of them and the gates and flip-flops then vdd and vss if the circuit gives them; Logic {its outputs, its inputs} (sim_mcu.h), up to 32 of each.
class LogicDevice final : public Device {
public:
    explicit LogicDevice(Component c);
    void read() override;
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;
    LogicDevice* logic() override { return this; }

    int outputs() const { return outs_; }
    /// Its pins that are outputs and inputs: all but its supply pins.
    int logicPins() const { return static_cast<int>(pins.size()) - (supply_ != 0 || open_ ? 2 : 0); }
    /// A gate, flip-flop, clock, PWM or MCU given its vdd and vss pins (a circuit may leave them out).
    bool supplyPins() const { return supplyType_ && static_cast<int>(pins.size()) == outs_ + ins_ + 2; }
    /// Whether it runs from them: else it keeps to its high parameter and they stay open.
    void supplyBy(bool on) {
        supply_ = on ? 2 : 0;
        open_ = !on;
    }
    /// A logic block with supply pins, or a clock, PWM or MCU with both connected: its levels and thresholds are
    /// shares of vdd - vss (high is 1), and a high output connects to vdd through its output resistance, a low one to
    /// vss.  Its tick and react get the supply's voltages after the inputs'.
    bool supplied() const { return supply_ != 0; }
    int vdd() const { return pins[pins.size() - 2]; }
    int vss() const { return pins[pins.size() - 1]; }
    /// The outputs that the inputs' levels give.  `reg`: the flip-flop's stored bit.  `changed`: the input that has just
    /// changed, -1 for none (no clock edge).
    void evaluate(const std::uint8_t* in, int changed, std::uint8_t& reg, bool out[2]) const;

    /// Clock, PWM, MCU: they change at times of their own (tick), not when an input does.
    bool timed() const { return kind_ == Kind::Clock || kind_ == Kind::Pwm || kind_ == Kind::Mcu; }
    /// The numbers it keeps between ticks: the PWM's duty, the MCU's variables.
    int memory() const;
    /// The timed part at time t: its outputs (`out`, up to 4) from its inputs' levels `in` and voltages `volts`; the
    /// MCU runs its program when t is one of its ticks, the PWM takes its duty at the start of a period.  Returns the
    /// time of its next tick, after t.
    double tick(double t, const std::uint8_t* in, const double* volts, double* mem, bool* out) const;
    /// Logic (a library chip's logic block): it runs its program whenever an input changes (`changed`, -1 for none).
    bool programmed() const { return kind_ == Kind::Logic; }
    void react(double t, const std::uint8_t* in, const double* volts, int changed, double* mem, bool* out) const;
    /// The outputs a logic block's text names; 1 when it names none that reads.
    static int logicOutputs(const std::string& text, int* supply = nullptr);
    static constexpr int kMost = 32;   ///< the most inputs, and the most outputs, of a part
    /// How long after its tick an output changes: the MCU's delay; 0 for a clock or PWM.
    double lag() const { return kind_ == Kind::Mcu ? delay : 0.0; }

    double high = 5, delay = 1e-8, edge = 5e-9, up = 2.75, down = 2.25;   ///< up, down: the thresholds
    std::uint8_t first = 0;         ///< the stored bit at the start
    Digital* owner = nullptr;
    int firstOut = 0, firstIn = 0;  ///< its first output and input among the circuit's
    int memAt = 0;                  ///< its first number in LogicState::mem

private:
    enum class Kind { Gate, Inverter, DFF, JKFF, Clock, Pwm, Mcu, Logic } kind_ = Kind::Gate;
    int outs_ = 1, ins_ = 0, mode_ = 0, supply_ = 0;
    bool supplyType_ = false, open_ = false;   ///< open_: it has supply pins and they are not its supply
    double g_ = 0.02;
    double freq_ = 1000, duty_ = 0.5, td_ = 0, pwmFreq_ = 1000;   ///< Clock, PWM, MCU (freq_: its ticks)
    void readTimed();
    McuProgram program_;
    std::string programText_;
    std::vector<int> slots_;
};

struct LogicState {
    struct Output {
        bool level = false, pending = false;   ///< pending: changes at `at`
        double at = 0;
        double from = 0, since = 0;            ///< the ramp to the level's voltage began at `since`, at `from` volts
    };
    std::vector<Output> out;
    std::vector<std::uint8_t> in, reg;
    std::vector<double> wake;                  ///< per part: a timed part's next tick, kNever for the others
    std::vector<double> mem;                   ///< the timed parts' numbers (LogicDevice::memory)
    std::vector<MicroState> micros;            ///< the microcontrollers
    bool fresh = true;                         ///< the inputs have not been read yet
};

class Digital {
public:
    static constexpr double kNever = std::numeric_limits<double>::infinity();
    /// After every device of the system has been made, with its pins.
    explicit Digital(System& s);

    /// The parts have been read; `dim` unknowns in all.
    void ready(size_t dim);
    /// Everything at its start: the outputs low, the flip-flops at their first bit.
    void reset();
    /// The levels that x gives, at rest: no clock edge, no delay.  True when an output changed (the operating point has
    /// to be solved again).
    bool settle(const std::vector<double>& x);
    /// A transient starts at t = 0: changes that are still to come begin now.  `read`: settle() has read the inputs.
    void start(bool read);
    /// A part changed: its outputs follow from what it is now.
    void reread(double t);

    /// When a bridge begins to change at or before `limit`, were the analog inputs to stay as they are; else kNever.
    double nextDrive(double limit);
    /// The next end of a bridge's ramp after t.
    double nextCorner(double t) const;
    /// The analog step from (t0, x0) to (t1, x1).  kNever: taken over.  Else a time before t1 at which a bridge begins to
    /// change because of it, and nothing was taken over: the step has to end there.  `force`: take it over in any case.
    double commit(double t0, double t1, const std::vector<double>& x0, std::vector<double>& x1, bool force);

    double volts(int output, double t) const;
    LogicState state;
    const std::vector<MicroDevice*>& micros() const { return micros_; }
    std::vector<std::uint8_t> quiet;           ///< per unknown: 1 for a net the events alone decide

private:
    struct Crossing {
        double t;
        int input;
    };
    /// Runs the events until t1 in s.  Stops with the time of the first bridge that begins to change clearly before t1
    /// when `stop` is set.
    double run(LogicState& s, double t1, bool stop);
    void think(LogicState& s, int device, int changed, double t) const;
    void flip(LogicState& s, int input, double t) const;
    bool rest(LogicState& s, double t) const;
    void wakeUp(LogicState& s, int device, double t) const;
    /// The voltage at an input at time t: from the analog step being run, else from the last one.
    double analog(const LogicState& s, int input, double t) const;
    /// The voltage of unknown n at time t, the same way.
    double nodeAt(int n, double t) const;
    void voltsOf(const LogicState& s, const LogicDevice& d, double t, double* v) const;
    /// Voltage v at an input of d as d sees it: a share of its supply in x, for a supplied block.
    static double seen(const LogicDevice& d, double v, const std::vector<double>& x);
    /// The outputs of d change to `want` at `at`, those that are not there already.
    void schedule(LogicState& s, const LogicDevice& d, const bool* want, double at) const;
    void read(LogicState& s, const std::vector<double>& x) const;
    /// At the start: an input that one digital output drives through the analog side takes that output's level as its
    /// voltage, not the voltage from before it had one.  True when one changed.
    bool hear(LogicState& s, const std::vector<double>& x) const;
    void patch(std::vector<double>& x, double t) const;
    double target(const LogicState::Output& o, int output) const;

    // The microcontrollers (sim_micro.cpp); their inputs count on after those of the other parts.
    struct Heard;
    static double microShare(const MicroDevice& m, int pin, const std::vector<double>& x);
    void microApply(LogicState& s, int k, double t, bool now) const;
    void microHold(LogicState& s, int k, double supply, double t, bool now) const;
    void microRest(const std::vector<double>& x, double t);
    void microReset();
    void microRun(LogicState& s, int k, double until) const;
    void microFlip(LogicState& s, int input, double t) const;
    void microCross(double t0, double t1, const std::vector<double>& x0, const std::vector<double>& x1);
    void microTaken(double t1, const std::vector<double>& x1);

    std::vector<LogicDevice*> devs_;
    std::vector<MicroDevice*> micros_;
    std::vector<int> outDev_, outNode_, inDev_, inNode_, source_;   ///< source_: the output an input hears by events, -1: analog
    std::vector<std::vector<int>> fanout_;     ///< per output: the inputs that hear it
    std::vector<std::uint8_t> bridge_;         ///< per output
    std::vector<int> wire_;                    ///< per input: the one output on its node, -1: none or more
    std::vector<std::uint8_t> heard_;          ///< per output: an input hears it by wire_
    std::vector<Crossing> crossings_;
    LogicState scratch_;
    std::vector<int> timed_;                   ///< the timed parts
    std::vector<double> lastX_;
    const std::vector<double>* x0_ = nullptr;
    const std::vector<double>* x1_ = nullptr;
    double t0_ = 0, t1_ = 0;
};

}  // namespace ohm::sim
