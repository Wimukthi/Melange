// src/core/sim_digital_timed.cpp - the timed digital parts of sim_digital.h: a clock, a PWM output whose duty an
// input voltage sets, a microcontroller that runs a small program (sim_mcu.h) at every tick of its clock, the logic
// blocks of library chips, the gates and flip-flops, and how every digital output drives its node.
#include "sim_digital.h"
#include "sim_dev.h"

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
    high = supply_ != 0 ? 1.0 : comp.get("high");   // supplied: a share of vdd - vss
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

// ------------------------------------------------------------------- levels from voltages, and at rest

double Digital::seen(const LogicDevice& d, double v, const std::vector<double>& x) {
    if (!d.supplied()) return v;
    const double lo = d.vss() >= 0 ? x[static_cast<size_t>(d.vss())] : 0.0, hi = d.vdd() >= 0 ? x[static_cast<size_t>(d.vdd())] : 0.0;
    return hi - lo > 1e-3 ? (v - lo) / (hi - lo) : 0.0;   // unpowered: every input low
}

void Digital::read(LogicState& s, const std::vector<double>& x) const {
    for (size_t k = 0; k < inDev_.size(); ++k) {
        if (source_[k] >= 0) continue;
        const LogicDevice& d = *devs_[static_cast<size_t>(inDev_[k])];
        const double v = seen(d, inNode_[k] >= 0 ? x[static_cast<size_t>(inNode_[k])] : 0.0, x);
        s.in[k] = v > (d.up + d.down) / 2 ? 1 : 0;
    }
}

bool Digital::rest(LogicState& s, double t) const {
    bool any = false;
    for (size_t pass = 0; pass < 2 * devs_.size() + 10; ++pass) {   // a loop of gates that never rests is left as it is
        bool moved = false;
        for (size_t k = 0; k < devs_.size(); ++k) {
            const LogicDevice& d = *devs_[k];
            bool want[LogicDevice::kMost] = {};
            if (d.timed() || d.programmed()) {   // from its start, every pass: the same inputs give the same outputs
                double v[LogicDevice::kMost + 2] = {};
                voltsOf(s, d, t, v);
                std::fill(s.mem.begin() + d.memAt, s.mem.begin() + d.memAt + d.memory(), 0.0);
                if (d.timed()) s.wake[k] = d.tick(t, s.in.data() + d.firstIn, v, s.mem.data() + d.memAt, want);
                else d.react(t, s.in.data() + d.firstIn, v, -1, s.mem.data() + d.memAt, want);
            } else {
                d.evaluate(s.in.data() + d.firstIn, -1, s.reg[k], want);
            }
            for (int j = 0; j < d.outputs(); ++j) {
                LogicState::Output& o = s.out[static_cast<size_t>(d.firstOut + j)];
                o.pending = false;
                if (o.level == want[j]) continue;
                o.level = want[j];
                moved = true;
                for (const int in : fanout_[static_cast<size_t>(d.firstOut + j)]) s.in[static_cast<size_t>(in)] = o.level ? 1 : 0;
            }
        }
        if (!moved) break;
        any = true;
    }
    return any;
}

bool Digital::hear(LogicState& s, const std::vector<double>& x) const {
    const auto at = [&](int n) { return n >= 0 ? x[static_cast<size_t>(n)] : 0.0; };
    bool changed = false;
    for (size_t k = 0; k < inDev_.size(); ++k) {
        const int w = wire_[k];
        if (w < 0 || source_[k] >= 0) continue;
        const LogicDevice& from = *devs_[static_cast<size_t>(outDev_[static_cast<size_t>(w)])];
        const bool level = s.out[static_cast<size_t>(w)].level;
        const double v = from.supplied() ? at(level ? from.vdd() : from.vss()) : level ? from.high : 0.0;
        const LogicDevice& d = *devs_[static_cast<size_t>(inDev_[k])];
        const std::uint8_t is = seen(d, v, x) > (d.up + d.down) / 2 ? 1 : 0;
        if (s.in[k] != is) {
            s.in[k] = is;
            changed = true;
        }
    }
    return changed;
}

// ------------------------------------------------------------------- every part's outputs in the equations

void LogicDevice::setup(Setup& s) {
    const int per = supplied() ? 7 : 1;   // out-out; and out-vdd, vdd-out, vdd-vdd, out-vss, vss-out, vss-vss
    slots_.resize(static_cast<size_t>(outs_ * per));
    for (int k = 0; k < outs_; ++k) {
        const int o = pins[static_cast<size_t>(k)];
        int* q = &slots_[static_cast<size_t>(k * per)];
        q[0] = s.slot(o, o);
        if (per == 1) continue;
        q[1] = s.slot(o, vdd());
        q[2] = s.slot(vdd(), o);
        q[3] = s.slot(vdd(), vdd());
        q[4] = s.slot(o, vss());
        q[5] = s.slot(vss(), o);
        q[6] = s.slot(vss(), vss());
    }
}

void LogicDevice::load(Load& l) {
    // In DC every output is at its level's voltage.
    const double t = l.pass->mode == Pass::Mode::DC ? Digital::kNever : l.pass->t;
    if (supplied()) {   // a resistor to vdd for its share of the way up, the rest to vss
        for (int k = 0; k < outs_; ++k) {
            const double a = std::clamp(owner->volts(firstOut + k, t), 0.0, 1.0), toVdd = a * g_, toVss = g_ - toVdd;
            const int* q = &slots_[static_cast<size_t>(k * 7)];
            l.add(q[0], g_);
            l.add(q[1], -toVdd);
            l.add(q[2], -toVdd);
            l.add(q[3], toVdd);
            l.add(q[4], -toVss);
            l.add(q[5], -toVss);
            l.add(q[6], toVss);
        }
        return;
    }
    for (int k = 0; k < outs_; ++k) {
        l.add(slots_[static_cast<size_t>(k)], g_);
        l.rhsAdd(pins[static_cast<size_t>(k)], g_ * owner->volts(firstOut + k, t) * l.pass->sourceScale);
    }
}

double LogicDevice::current(const Load& l) const {
    const double t = l.pass->mode == Pass::Mode::DC ? Digital::kNever : l.pass->t;
    if (supplied()) {
        const double a = std::clamp(owner->volts(firstOut, t), 0.0, 1.0);
        return g_ * (l.v(vss()) + a * (l.v(vdd()) - l.v(vss())) - l.v(pins[0]));
    }
    return g_ * (owner->volts(firstOut, t) - l.v(pins[0]));
}

std::complex<double> LogicDevice::currentAC(const AcLoad&, const std::complex<double>* xac) const { return -g_ * detail::acV(xac, pins[0]); }

int LogicDevice::memory() const {
    if (kind_ == Kind::Pwm) return 1;
    if (kind_ == Kind::Mcu || kind_ == Kind::Logic) return program_.slots();
    return 0;
}

int LogicDevice::logicOutputs(const std::string& text, int* supply) {
    try {
        McuProgram::Pins p;
        (void) McuProgram::header(text, p);
        if (supply != nullptr) *supply = p.supply ? 2 : 0;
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
            if (onTick(t, freq_)) {   // supplied: volts[1] and volts[2] are vdd and vss
                const double span = supplied() ? volts[1] - volts[2] : high, v = supplied() ? volts[0] - volts[2] : volts[0];
                mem[0] = span > 1e-3 ? std::clamp(v / span, 0.0, 1.0) : 0.0;
            }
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

// ---------------------------------------------------------------------------------------------- the parts

LogicDevice::LogicDevice(Component c) : Device(std::move(c)) {
    if (comp.type == "Inverter") kind_ = Kind::Inverter;
    if (comp.type == "DFF") kind_ = Kind::DFF;
    if (comp.type == "JKFF") kind_ = Kind::JKFF;
    if (comp.type == "Clock") kind_ = Kind::Clock;
    if (comp.type == "PWM") kind_ = Kind::Pwm;
    if (comp.type == "MCU") kind_ = Kind::Mcu;
    if (comp.type == "Logic") kind_ = Kind::Logic;
    outs_ = kind_ == Kind::DFF || kind_ == Kind::JKFF ? 2 : kind_ == Kind::Mcu ? 4 : kind_ == Kind::Logic ? logicOutputs(comp.expr, &supply_) : 1;
    supplyType_ = kind_ != Kind::Logic;
    const int ins[] = { 2, 1, 4, 5, 0, 1, 4, 0 };   // in the order of Kind
    ins_ = ins[static_cast<int>(kind_)];
}

void LogicDevice::read() {
    if (timed() || programmed()) {
        readTimed();
        return;
    }
    high = supply_ != 0 ? 1.0 : comp.get("high");   // supplied: a share of vdd - vss
    delay = comp.get("delay");
    edge = comp.get("edge");
    g_ = 1.0 / comp.get("rout");
    const double middle = comp.get("threshold") * high, half = comp.get("hyst") * high / 2;
    up = middle + half;
    down = middle - half;
    mode_ = static_cast<int>(comp.get(outs_ == 2 ? "trigger" : "kind"));
    first = outs_ == 2 && comp.get("first") != 0 ? 1 : 0;
}

void LogicDevice::evaluate(const std::uint8_t* in, int changed, std::uint8_t& reg, bool out[2]) const {
    switch (kind_) {
        case Kind::Gate: {
            const bool a = in[0] != 0, b = in[1] != 0;
            const bool v[] = { a && b, a || b, a != b };
            out[0] = v[mode_ / 2] != (mode_ % 2 != 0);   // AND NAND OR NOR XOR XNOR
            return;
        }
        case Kind::Inverter:
            out[0] = (in[0] != 0) != (mode_ == 0);
            return;
        case Kind::DFF: {   // d clk set reset; trigger: rising, falling, high level
            const bool clk = in[1] != 0;
            const bool take = mode_ == 2 ? clk : changed == 1 && clk == (mode_ == 0);
            if (in[2] != 0) reg = 1;
            else if (in[3] != 0) reg = 0;
            else if (take) reg = in[0];
            break;
        }
        case Kind::JKFF: {   // j clk k set reset
            const bool clk = in[1] != 0, take = changed == 1 && clk == (mode_ == 0);
            if (in[3] != 0) reg = 1;
            else if (in[4] != 0) reg = 0;
            else if (take && in[0] != 0 && in[2] != 0) reg = reg == 0 ? 1 : 0;
            else if (take && in[0] != 0) reg = 1;
            else if (take && in[2] != 0) reg = 0;
            break;
        }
    }
    out[0] = reg != 0;
    out[1] = reg == 0;
}

}  // namespace ohm::sim
