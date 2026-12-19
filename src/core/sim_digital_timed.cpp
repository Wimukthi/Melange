// src/core/sim_digital_timed.cpp - the timed digital parts of sim_digital.h: a clock, a PWM output whose duty an
// input voltage sets, and a microcontroller that runs a small program (sim_mcu.h) at every tick of its clock.
#include "sim_digital.h"

#include <algorithm>
#include <cmath>

namespace ohm::sim {

namespace {

/// A square wave of this period, high for the first `duty` of every period from t = 0: its level at t (`high`) and
/// the time of its next edge after t.  Times within a billionth of a period of an edge count as the edge itself.
double square(double t, double period, double duty, bool& high) {
    const double m = t / period;
    double base = std::floor(m), f = m - base;
    if (f > 1 - 1e-9) {
        base += 1;
        f = 0;
    }
    if (std::fabs(f - duty) < 1e-9) f = duty;
    high = duty > 0 && f < duty;
    return (f < duty && duty < 1 ? base + duty : base + 1) * period;
}

/// Whether t is one of the ticks k / rate.
bool onTick(double t, double rate) {
    const double k = t * rate;
    return std::fabs(k - std::round(k)) < 1e-6;
}

}  // namespace

void LogicDevice::readTimed() {
    high = comp.get("high");
    edge = comp.get("edge");
    g_ = 1.0 / comp.get("rout");
    switch (kind_) {
        case Kind::Clock:
            freq_ = comp.get("freq");
            duty_ = comp.get("duty");
            td_ = comp.get("td");
            delay = 1e-7 / freq_;   // no delay: only what counts as the same time
            break;
        case Kind::Pwm:
            freq_ = comp.get("freq");
            delay = 1e-7 / freq_;
            break;
        default: {   // Mcu, Logic
            if (kind_ == Kind::Mcu) {
                freq_ = comp.get("rate");
                pwmFreq_ = comp.get("pwmfreq");
            }
            delay = comp.get("delay");
            const double middle = comp.get("threshold") * high, half = comp.get("hyst") * high / 2;
            up = middle + half;
            down = middle - half;
            if (programText_ != comp.expr || program_.slots() == 0) {   // checkComponent has compiled it once already
                if (kind_ == Kind::Mcu) {
                    program_ = McuProgram(comp.expr);
                } else {
                    McuProgram::Pins p;
                    const std::string body = McuProgram::header(comp.expr, p);
                    program_ = McuProgram(body, p);
                }
                programText_ = comp.expr;
            }
            break;
        }
    }
}

int LogicDevice::memory() const {
    if (kind_ == Kind::Pwm) return 1;
    if (kind_ == Kind::Mcu || kind_ == Kind::Logic) return program_.slots();
    return 0;
}

int LogicDevice::logicOutputs(const std::string& text) {
    try {
        McuProgram::Pins p;
        (void) McuProgram::header(text, p);
        return std::min(static_cast<int>(p.outs.size()), kMost);
    } catch (const CircuitError&) {
        return 1;   // checkComponent says what is wrong
    }
}

void LogicDevice::react(double t, const std::uint8_t* in, const double* volts, int changed, double* mem, bool* out) const {
    const McuProgram& p = program_;
    for (int k = 0; k < p.inputs(); ++k) {
        mem[p.level(k)] = in[k] != 0 ? 1 : 0;
        mem[p.volt(k)] = volts[k];
        mem[p.rise(k)] = mem[p.fall(k)] = 0;
    }
    if (changed >= 0 && changed < p.inputs()) mem[in[changed] != 0 ? p.rise(changed) : p.fall(changed)] = 1;
    p.run(mem, t);
    if (changed >= 0 && changed < p.inputs()) mem[p.rise(changed)] = mem[p.fall(changed)] = 0;
    for (int k = 0; k < p.outputs(); ++k) out[k] = mem[p.out(k)] > 0.5;
}

double LogicDevice::tick(double t, const std::uint8_t* in, const double* volts, double* mem, bool* out) const {
    switch (kind_) {
        case Kind::Clock: {   // low until td, then high for the duty of every period
            if (t < td_ - 1e-9 / freq_) {
                out[0] = false;
                return td_;
            }
            bool level = false;
            const double next = square(t - td_, 1 / freq_, duty_, level);
            out[0] = level;
            return td_ + next;
        }
        case Kind::Pwm: {   // the duty: the input's share of the high voltage, taken at the start of each period
            const double period = 1 / freq_;
            if (onTick(t, freq_)) mem[0] = std::clamp(volts[0] / high, 0.0, 1.0);
            bool level = false;
            const double next = square(t, period, mem[0], level);
            out[0] = level;
            return std::min(next, (std::floor(t * freq_ + 1e-6) + 1) * period);
        }
        default: break;
    }
    // Mcu: the program at its ticks, the outputs after every tick and PWM edge.
    double next = (std::floor(t * freq_ + 1e-6) + 1) / freq_;
    if (onTick(t, freq_)) {
        const McuProgram& p = program_;
        for (int k = 0; k < 4; ++k) {   // the edges since the last tick
            const double now = in[k] != 0 ? 1 : 0, before = mem[p.level(k)];
            mem[p.rise(k)] = now > before ? 1 : 0;
            mem[p.fall(k)] = now < before ? 1 : 0;
            mem[p.level(k)] = now;
            mem[p.volt(k)] = volts[k];
        }
        program_.run(mem, t);
    }
    for (int k = 0; k < 4; ++k) {
        if (!program_.pwm(k)) {
            out[k] = mem[program_.out(k)] > 0.5;
            continue;
        }
        bool level = false;
        next = std::min(next, square(t, 1 / pwmFreq_, std::clamp(mem[program_.duty(k)], 0.0, 1.0), level));
        out[k] = level;
    }
    return next;
}

}  // namespace ohm::sim
