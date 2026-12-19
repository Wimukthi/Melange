// src/core/sim_digital.cpp - the digital events of sim_digital.h.
#include "sim_digital.h"
#include "sim_dev.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace ohm::sim {

Digital::Digital(System& s) : quiet(static_cast<size_t>(s.nodeCount()), 0) {
    const size_t nodes = static_cast<size_t>(s.nodeCount());
    std::vector<int> pins(nodes, 0), digital(nodes, 0), driver(nodes, -1), drivers(nodes, 0);
    for (const std::unique_ptr<Device>& d : s.devices) {
        LogicDevice* const l = d->logic();
        for (const int p : d->pins)
            if (p >= 0) ++pins[static_cast<size_t>(p)];
        if (const std::vector<int>* more = d->reads())
            for (const int p : *more)
                if (p >= 0 && static_cast<size_t>(p) < nodes) ++pins[static_cast<size_t>(p)];
        if (l == nullptr) continue;
        l->owner = this;
        l->firstOut = static_cast<int>(outDev_.size());
        l->firstIn = static_cast<int>(inDev_.size());
        for (size_t k = 0; k < l->pins.size(); ++k) {
            const int p = l->pins[k];
            const bool out = static_cast<int>(k) < l->outputs();
            if (p >= 0) {
                ++digital[static_cast<size_t>(p)];
                if (out) {
                    ++drivers[static_cast<size_t>(p)];
                    driver[static_cast<size_t>(p)] = static_cast<int>(outDev_.size());
                }
            }
            (out ? outDev_ : inDev_).push_back(static_cast<int>(devs_.size()));
            (out ? outNode_ : inNode_).push_back(p);
        }
        if (l->timed()) timed_.push_back(static_cast<int>(devs_.size()));
        devs_.push_back(l);
    }
    for (size_t n = 0; n < nodes; ++n) quiet[n] = digital[n] > 0 && digital[n] == pins[n] && drivers[n] == 1;
    fanout_.resize(outDev_.size());
    for (const int n : outNode_) bridge_.push_back(n >= 0 && quiet[static_cast<size_t>(n)] == 0);
    for (size_t k = 0; k < inDev_.size(); ++k) {
        const int n = inNode_[k];
        source_.push_back(n >= 0 && quiet[static_cast<size_t>(n)] != 0 ? driver[static_cast<size_t>(n)] : -1);
        if (source_.back() >= 0) fanout_[static_cast<size_t>(source_.back())].push_back(static_cast<int>(k));
    }
    crossings_.reserve(inDev_.size());
}

void Digital::ready(size_t dim) {
    quiet.resize(dim, 0);
    reset();
}

void Digital::reset() {
    state.out.assign(outDev_.size(), LogicState::Output());
    state.in.assign(inDev_.size(), 0);
    state.reg.clear();
    for (const LogicDevice* d : devs_) state.reg.push_back(d->first);
    state.wake.assign(devs_.size(), kNever);
    int mem = 0;
    for (LogicDevice* d : devs_) {
        d->memAt = mem;
        mem += d->memory();
    }
    state.mem.assign(static_cast<size_t>(mem), 0.0);
    state.fresh = true;
}

double Digital::analog(const LogicState& s, int input, double t) const {
    const size_t k = static_cast<size_t>(input);
    if (source_[k] >= 0) return s.in[k] != 0 ? devs_[static_cast<size_t>(outDev_[static_cast<size_t>(source_[k])])]->high : 0.0;
    const int n = inNode_[k];
    if (n < 0) return 0;
    const size_t u = static_cast<size_t>(n);
    if (x0_ != nullptr && x1_ != nullptr && t1_ > t0_) {
        const double a = (*x0_)[u], b = (*x1_)[u];
        return a + (b - a) * std::clamp((t - t0_) / (t1_ - t0_), 0.0, 1.0);
    }
    return u < lastX_.size() ? lastX_[u] : 0.0;
}

void Digital::voltsOf(const LogicState& s, const LogicDevice& d, double t, double* v) const {
    for (int k = 0; k < static_cast<int>(d.pins.size()) - d.outputs(); ++k) v[k] = analog(s, d.firstIn + k, t);
}

void Digital::schedule(LogicState& s, const LogicDevice& d, const bool* want, double at) const {
    for (int k = 0; k < d.outputs(); ++k) {
        LogicState::Output& o = s.out[static_cast<size_t>(d.firstOut + k)];
        if (want[k] == o.level) {
            o.pending = false;
        } else if (!o.pending) {
            o.pending = true;
            o.at = at;
        }
    }
}

void Digital::wakeUp(LogicState& s, int device, double t) const {
    const LogicDevice& d = *devs_[static_cast<size_t>(device)];
    double v[LogicDevice::kMost] = {};
    voltsOf(s, d, t, v);
    bool want[LogicDevice::kMost] = {};
    s.wake[static_cast<size_t>(device)] = d.tick(t, s.in.data() + d.firstIn, v, s.mem.data() + d.memAt, want);
    schedule(s, d, want, t + d.lag());
}

double Digital::target(const LogicState::Output& o, int output) const {
    return o.level ? devs_[static_cast<size_t>(outDev_[static_cast<size_t>(output)])]->high : 0.0;
}

double Digital::volts(int output, double t) const {
    const LogicState::Output& o = state.out[static_cast<size_t>(output)];
    const double to = target(o, output);
    if (bridge_[static_cast<size_t>(output)] == 0 || o.from == to) return to;
    const LogicDevice& d = *devs_[static_cast<size_t>(outDev_[static_cast<size_t>(output)])];
    const double moved = std::max(0.0, t - o.since) * d.high / d.edge;
    return to > o.from ? std::min(to, o.from + moved) : std::max(to, o.from - moved);
}

double Digital::nextCorner(double t) const {
    double best = kNever;
    for (size_t k = 0; k < state.out.size(); ++k) {
        const LogicState::Output& o = state.out[k];
        if (bridge_[k] == 0) continue;
        const LogicDevice& d = *devs_[static_cast<size_t>(outDev_[k])];
        const double end = o.since + std::fabs(target(o, static_cast<int>(k)) - o.from) / d.high * d.edge;
        if (end > t + 1e-6 * d.edge) best = std::min(best, end);
    }
    return best;
}

void Digital::think(LogicState& s, int device, int changed, double t) const {
    const LogicDevice& d = *devs_[static_cast<size_t>(device)];
    if (d.timed()) return;   // it reads its inputs at its own ticks
    bool want[LogicDevice::kMost] = {};
    if (d.programmed()) {
        double v[LogicDevice::kMost] = {};
        voltsOf(s, d, t, v);
        d.react(t, s.in.data() + d.firstIn, v, changed, s.mem.data() + d.memAt, want);
    } else {
        d.evaluate(s.in.data() + d.firstIn, changed, s.reg[static_cast<size_t>(device)], want);
    }
    schedule(s, d, want, t + d.delay);
}

void Digital::flip(LogicState& s, int input, double t) const {
    std::uint8_t& in = s.in[static_cast<size_t>(input)];
    in = in == 0 ? 1 : 0;
    const int d = inDev_[static_cast<size_t>(input)];
    think(s, d, input - devs_[static_cast<size_t>(d)]->firstIn, t);
}

double Digital::run(LogicState& s, double t1, bool stop) {
    size_t next = 0;
    for (long long n = 0;; ++n) {
        if (n > 2000000) throw CircuitError("The logic changes too often for this time step: a loop of gates may be oscillating; take a smaller step or longer delays");
        int which = -1;
        double at = kNever;
        for (size_t k = 0; k < s.out.size(); ++k)
            if (s.out[k].pending && s.out[k].at < at) {
                at = s.out[k].at;
                which = static_cast<int>(k);
            }
        int sleeper = -1;
        double tw = kNever;
        for (const int k : timed_)
            if (s.wake[static_cast<size_t>(k)] < tw) {
                tw = s.wake[static_cast<size_t>(k)];
                sleeper = k;
            }
        const double tc = next < crossings_.size() ? crossings_[next].t : kNever;
        if (tc <= at && tc <= tw) {
            if (tc == kNever) return kNever;
            flip(s, crossings_[next].input, tc);
            ++next;
            continue;
        }
        if (tw <= at) {   // a timed part's tick: its outputs follow at once or after its lag
            if (tw > t1 + 1e-3 * devs_[static_cast<size_t>(sleeper)]->delay) return kNever;
            wakeUp(s, sleeper, tw);
            continue;
        }
        const LogicDevice& d = *devs_[static_cast<size_t>(outDev_[static_cast<size_t>(which)])];
        if (at > t1 + 1e-3 * d.delay) return kNever;
        const bool bridge = bridge_[static_cast<size_t>(which)] != 0;
        if (bridge && stop && at < t1 - 1e-2 * d.delay) return at;
        LogicState::Output& o = s.out[static_cast<size_t>(which)];
        if (bridge) {   // from where it is now
            o.from = volts(which, t1);
            o.since = t1;
        }
        o.level = !o.level;
        o.pending = false;
        for (const int in : fanout_[static_cast<size_t>(which)])
            if ((s.in[static_cast<size_t>(in)] != 0) != o.level) flip(s, in, at);
    }
}

double Digital::nextDrive(double limit) {
    double soonest = kNever;
    for (const LogicState::Output& o : state.out)
        if (o.pending) soonest = std::min(soonest, o.at);
    for (const int k : timed_) soonest = std::min(soonest, state.wake[static_cast<size_t>(k)]);
    if (soonest > limit) return kNever;
    crossings_.clear();
    scratch_ = state;
    // Every bridge counts, also one right at the limit: run() lets those pass, and then the step ends there anyway.
    return run(scratch_, limit, true);
}

void Digital::read(LogicState& s, const std::vector<double>& x) const {
    for (size_t k = 0; k < inDev_.size(); ++k) {
        if (source_[k] >= 0) continue;
        const LogicDevice& d = *devs_[static_cast<size_t>(inDev_[k])];
        const double v = inNode_[k] >= 0 ? x[static_cast<size_t>(inNode_[k])] : 0.0;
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
                double v[LogicDevice::kMost] = {};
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

bool Digital::settle(const std::vector<double>& x) {
    lastX_ = x;
    x0_ = x1_ = nullptr;
    read(state, x);
    const bool changed = rest(state, 0);
    for (size_t k = 0; k < state.out.size(); ++k) {   // at their voltages, no ramp
        state.out[k].from = target(state.out[k], static_cast<int>(k));
        state.out[k].since = 0;
    }
    return changed;
}

void Digital::start(bool hasRead) {
    state.fresh = !hasRead;
    if (hasRead)   // the timed parts have had their first tick at the operating point
        for (size_t k = 0; k < devs_.size(); ++k) think(state, static_cast<int>(k), -1, 0);
}

void Digital::reread(double t) {
    int mem = 0;
    for (const LogicDevice* d : devs_) mem += d->memory();
    if (static_cast<size_t>(mem) != state.mem.size()) {   // a program with other variables: they start again
        mem = 0;
        for (LogicDevice* d : devs_) {
            d->memAt = mem;
            mem += d->memory();
        }
        state.mem.assign(static_cast<size_t>(mem), 0.0);
    }
    for (size_t k = 0; k < devs_.size(); ++k) think(state, static_cast<int>(k), -1, t);
    for (const int k : timed_) state.wake[static_cast<size_t>(k)] = std::min(state.wake[static_cast<size_t>(k)], t);
}

double Digital::commit(double t0, double t1, const std::vector<double>& x0, std::vector<double>& x1, bool force) {
    crossings_.clear();
    if (state.fresh) {   // the first voltages there are: levels, not edges
        for (size_t k = 0; k < state.out.size(); ++k) state.out[k].from = volts(static_cast<int>(k), t1);
        lastX_ = x1;
        x0_ = x1_ = nullptr;
        read(state, x1);
        rest(state, 0);
        for (LogicState::Output& o : state.out) o.since = t1;
        state.fresh = false;
        reread(t1);
        patch(x1, t1);
        return kNever;
    }
    for (size_t k = 0; k < inDev_.size(); ++k) {
        if (source_[k] >= 0 || inNode_[k] < 0) continue;
        const LogicDevice& d = *devs_[static_cast<size_t>(inDev_[k])];
        const double a = x0[static_cast<size_t>(inNode_[k])], b = x1[static_cast<size_t>(inNode_[k])];
        const bool is = state.in[k] != 0;
        if (is ? b > d.down : b < d.up) continue;
        const double level = is ? d.down : d.up;
        const double part = a == b ? 0.0 : std::clamp((level - a) / (b - a), 0.0, 1.0);
        crossings_.push_back({ t0 + part * (t1 - t0), static_cast<int>(k) });
    }
    std::sort(crossings_.begin(), crossings_.end(), [](const Crossing& p, const Crossing& q) { return p.t != q.t ? p.t < q.t : p.input < q.input; });
    scratch_ = state;
    x0_ = &x0;
    x1_ = &x1;
    t0_ = t0;
    t1_ = t1;
    const double early = run(scratch_, t1, !force);
    x0_ = x1_ = nullptr;
    if (early != kNever) return early;
    std::swap(state, scratch_);
    patch(x1, t1);
    lastX_ = x1;
    return kNever;
}

void Digital::patch(std::vector<double>& x, double t) const {
    for (size_t k = 0; k < outNode_.size(); ++k)
        if (outNode_[k] >= 0 && bridge_[k] == 0) x[static_cast<size_t>(outNode_[k])] = volts(static_cast<int>(k), t);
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
    outs_ = kind_ == Kind::DFF || kind_ == Kind::JKFF ? 2 : kind_ == Kind::Mcu ? 4 : kind_ == Kind::Logic ? logicOutputs(comp.expr) : 1;
}

void LogicDevice::read() {
    if (timed() || programmed()) {
        readTimed();
        return;
    }
    high = comp.get("high");
    delay = comp.get("delay");
    edge = comp.get("edge");
    g_ = 1.0 / comp.get("rout");
    const double middle = comp.get("threshold") * high, half = comp.get("hyst") * high / 2;
    up = middle + half;
    down = middle - half;
    mode_ = static_cast<int>(comp.get(outs_ == 2 ? "trigger" : "kind"));
    first = outs_ == 2 && comp.get("first") != 0 ? 1 : 0;
}

void LogicDevice::setup(Setup& s) {
    slots_.resize(static_cast<size_t>(outs_));
    for (int k = 0; k < outs_; ++k) slots_[static_cast<size_t>(k)] = s.slot(pins[static_cast<size_t>(k)], pins[static_cast<size_t>(k)]);
}

void LogicDevice::load(Load& l) {
    // In DC every output is at its level's voltage.
    const double t = l.pass->mode == Pass::Mode::DC ? Digital::kNever : l.pass->t;
    for (int k = 0; k < outs_; ++k) {
        l.add(slots_[static_cast<size_t>(k)], g_);
        l.rhsAdd(pins[static_cast<size_t>(k)], g_ * owner->volts(firstOut + k, t) * l.pass->sourceScale);
    }
}

double LogicDevice::current(const Load& l) const {
    const double t = l.pass->mode == Pass::Mode::DC ? Digital::kNever : l.pass->t;
    return g_ * (owner->volts(firstOut, t) - l.v(pins[0]));
}

std::complex<double> LogicDevice::currentAC(const AcLoad&, const std::complex<double>* xac) const { return -g_ * detail::acV(xac, pins[0]); }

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
