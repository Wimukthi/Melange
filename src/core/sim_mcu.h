// src/core/sim_mcu.h - the program of a microcontroller part (MCU) and of a logic block of a library chip: a few
// statements, run from top to bottom, by the MCU at every tick of its clock, by a logic block whenever one of its
// inputs changes.  Internal to the simulator core.
//
//   n = n + 1                 a variable: any name; 0 until it is first set, and it keeps its value between runs
//   out1 = n > 10             an output: high when the value is above 0.5
//   pwm2 = vin1 / 5           (MCU) out2 becomes a PWM output with this duty (0 to 1) at the part's PWM frequency
//   if (in3) n = 0            a statement that runs only when the condition is not 0
//   # a comment               to the end of the line; statements end at a ';' or a new line
//
// It reads its inputs' levels (0 or 1) by their names, its outputs as it last set them, time, and every function of a
// B source's expression (sim_expr.h), and these of its own:
//   rise(x) fall(x)           1 in the run that an edge of input x starts (MCU: x changed so since the last tick)
//   volts(x)                  the voltage at input x (MCU: also vin1..vin4)
//   bit(n, k)                 bit k of the whole number n (bit 0 the lowest)
//   mod(a, b)                 a - b * floor(a / b)
// A logic block's text begins with two lines that name its pins, in the order of its nodes:
//   outputs q0 q1 q2 q3
//   inputs clk reset
#pragma once
#include <string>
#include <vector>
#include "sim_expr.h"

namespace ohm::sim {

class McuProgram {
public:
    struct Pins {
        std::vector<std::string> ins, volts, outs;   ///< volts: the names that read the inputs' voltages
        bool pwm = false;                            ///< pwm1.. pwmN may be set (MCU)
        bool supply = false;                         ///< a logic block's last two pins are its vdd and vss, not inputs
    };
    /// The MCU's: in1..in4, vin1..vin4, out1..out4 and pwm1..pwm4.
    static Pins mcuPins();
    /// A logic block's text: its pins from the first two lines, and a third "supply vdd vss" that names its last two
    /// inputs as its supply; returns the statements after them.  Throws CircuitError.
    static std::string header(const std::string& text, Pins& pins);

    McuProgram() = default;
    /// Throws CircuitError, a sentence for people that begins with "the program": "the program's statement 2 (n = ): ...".
    McuProgram(const std::string& text, const Pins& pins);
    explicit McuProgram(const std::string& text) : McuProgram(text, mcuPins()) {}

    /// How many slots run() needs: the pins' and the program's own variables.
    int slots() const { return static_cast<int>(names_.size()); }
    int inputs() const { return ins_; }
    int outputs() const { return outs_; }
    /// The slots of input k: its level, its voltage, its rising and its falling edge; of output k; of its PWM duty.
    int level(int k) const { return k; }
    int volt(int k) const { return ins_ + k; }
    int rise(int k) const { return 2 * ins_ + k; }
    int fall(int k) const { return 3 * ins_ + k; }
    int out(int k) const { return 4 * ins_ + k; }
    int duty(int k) const { return 4 * ins_ + outs_ + k; }
    /// Whether the program sets the PWM duty of output k anywhere: that output is then a PWM output.
    bool pwm(int k) const { return k < static_cast<int>(pwm_.size()) && pwm_[static_cast<size_t>(k)] != 0; }
    /// Runs the statements once.  The inputs' slots are written by the caller, the rest are as the last run left
    /// them.  Allocates nothing.
    void run(double* slot, double time) const;

private:
    struct Step {
        int target = 0;
        Expression value, cond;   ///< cond empty: always
        std::vector<int> reads, condReads;
    };
    int slotOf(const std::string& name, bool create);
    void readsOf(const Expression& e, std::vector<int>& out);
    std::string rewrite(const std::string& text, std::vector<std::string>& names) const;

    int ins_ = 0, outs_ = 0;
    std::vector<std::string> names_, inNames_, voltNames_;
    std::vector<Step> steps_;
    std::vector<char> pwm_;
    mutable std::vector<double> buf_, grad_;
};

}  // namespace ohm::sim
