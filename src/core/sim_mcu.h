// src/core/sim_mcu.h - the program of a microcontroller part (MCU): a few statements, run from top to bottom at every
// tick of its clock.  Internal to the simulator core.
//
//   n = n + 1                 a variable: any name; 0 until it is first set, and it keeps its value between ticks
//   out1 = n > 10             an output: high when the value is above 0.5
//   pwm2 = vin1 / 5           out2 becomes a PWM output with this duty (0 to 1) at the part's PWM frequency
//   if (in3) n = 0            a statement that runs only when the condition is not 0
//   # a comment               to the end of the line; statements end at a ';' or a new line
//
// It reads in1..in4 (the input pins' levels, 0 or 1), vin1..vin4 (their voltages), time, and every function of a B
// source's expression (sim_expr.h).
#pragma once
#include <string>
#include <vector>
#include "sim_expr.h"

namespace ohm::sim {

class McuProgram {
public:
    /// The slots every program has, in this order; its own variables come after them.
    enum Slot { In1 = 0, Vin1 = 4, Out1 = 8, Pwm1 = 12, Fixed = 16 };

    McuProgram() = default;
    /// Throws CircuitError, a sentence for people that begins with "the program": "the program's statement 2 (n = ): ...".
    explicit McuProgram(const std::string& text);

    /// How many slots run() needs: Fixed and the program's own variables.
    int slots() const { return static_cast<int>(names_.size()); }
    /// Whether the program sets pwm1..pwm4 anywhere: that output is then a PWM output.
    bool pwm(int output) const { return pwm_[output]; }
    /// Runs the statements once.  slot: In1.. and Vin1.. written by the caller, the rest as the last run left them.
    /// Allocates nothing.
    void run(double* slot, double time) const;

private:
    struct Step {
        int target = 0;
        Expression value, cond;   ///< cond empty: always
        std::vector<int> reads, condReads;
    };
    int slotOf(const std::string& name, bool create);
    void readsOf(const Expression& e, std::vector<int>& out);

    std::vector<std::string> names_;
    std::vector<Step> steps_;
    bool pwm_[4] = { false, false, false, false };
    mutable std::vector<double> buf_, grad_;
};

}  // namespace ohm::sim
