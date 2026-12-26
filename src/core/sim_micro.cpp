// src/core/sim_micro.cpp - the microcontroller's equations and its place among the digital events (sim_micro.h).
#include "sim_micro.h"
#include "sim_dev.h"
#include "sim_digital.h"
#include "sim_spice.h"

#include <algorithm>
#include <cmath>

namespace ohm::sim {

void cutMicro(const std::string& expr, std::string& chip, std::string& program) {
    const size_t cut = expr.find(kMicroCut);
    chip = expr.substr(0, cut);
    program = cut == std::string::npos ? std::string() : expr.substr(cut + 1);
}

}  // namespace ohm::sim

std::string ohm::microCode(const Subcircuit& def) {
    bool block = false;   // most parts have none: seen without a copy of the text
    for (size_t at = def.text.find('.'); at != std::string::npos && !block; at = def.text.find('.', at + 1)) block = def.text.size() > at + 4 && (def.text[at + 1] | 32) == 'c' && (def.text[at + 2] | 32) == 'o';
    if (!block) return "";
    const std::string low = "\n" + spiceLower(def.text);
    const size_t word = low.find(" micro code="), at = word == std::string::npos ? word : low.find("\n.code", word);
    if (at == std::string::npos) return "";
    const size_t from = low.find('\n', at + 1), to = low.find("\n.endcode", at);
    return from == std::string::npos || to == std::string::npos ? "" : def.text.substr(from, to - from);   // low has one letter more in front
}

namespace ohm::sim {

namespace {

bool blank(const std::string& s) { return s.find_first_not_of(" \t\r\n") == std::string::npos; }

constexpr double kLeak = 1e-9;   ///< an input's, to ground: 1 GOhm

}  // namespace

CChip microChip(const std::string& text, double clock) {
    CChip c = readChip(text);
    if (clock <= 0) return c;
    if (clock > c.clockMax * (1 + 1e-9)) throw CircuitError("the " + c.name + " runs at " + std::to_string(std::lround(c.clockMax / 1e6)) + " MHz at most");
    if (clock < 1000) throw CircuitError("the clock of the " + c.name + " must be 1 kHz or more");
    c.clock = clock;
    return c;
}

std::string checkMicro(const std::string& expr, size_t pins, double clock) {
    std::string chip, program;
    cutMicro(expr, chip, program);
    try {
        const CChip c = microChip(chip, clock);
        if (pins != c.pins.size() + 2) return "the " + c.name + " needs " + std::to_string(c.pins.size() + 2) + " pins, its supply last";
        if (blank(program)) return "";
        const CResult r = compileC(program, c);
        for (const CProblem& p : r.problems)
            if (!p.warning) return "line " + std::to_string(p.line) + " of its program: " + p.text;
    } catch (const CircuitError& e) {
        return e.what();
    }
    return "";
}

MicroDevice::MicroDevice(Component c) : Device(std::move(c)) {
    std::string chip, program;
    cutMicro(comp.expr, chip, program);
    CChip read = microChip(chip, comp.get("clock"));
    std::shared_ptr<const CCode> code = blank(program) ? nullptr : compileC(program, read).code;
    machine_ = std::make_unique<CMachine>(std::move(read), std::move(code));
}

void MicroDevice::setup(Setup& s) {
    const auto pair = [&](int a, int b) {
        for (const auto& [r, c] : { std::pair{ a, a }, std::pair{ a, b }, std::pair{ b, a }, std::pair{ b, b } }) slots_.push_back(s.slot(r, c));
    };
    slots_.clear();
    pair(vcc(), gnd());
    for (int k = 0; k < count(); ++k) pair(pins[static_cast<size_t>(k)], vcc()), pair(pins[static_cast<size_t>(k)], gnd());
}

void MicroDevice::drive(int k, double t, double& up, double& down) const {
    const MicroState::Pin& p = owner->state.micros[static_cast<size_t>(index)].pins[static_cast<size_t>(k)];
    const double a = std::clamp((t - p.since) / kEdge, 0.0, 1.0);
    up = p.fromUp + a * (p.up - p.fromUp);
    down = p.fromDown + a * (p.down - p.fromDown);
}

void MicroDevice::load(Load& l) {
    const double t = l.pass->mode == Pass::Mode::DC ? Digital::kNever : l.pass->t;
    const int* q = slots_.data();
    const auto resistor = [&](double g) {
        l.add(q[0], g);
        l.add(q[1], -g);
        l.add(q[2], -g);
        l.add(q[3], g);
        q += 4;
    };
    resistor(chip().draws);
    for (int k = 0; k < count(); ++k) {
        double up = 0, down = 0;
        drive(k, t, up, down);
        resistor(up);
        resistor(down + kLeak);
    }
}

double MicroDevice::current(const Load& l) const {
    const double t = l.pass->mode == Pass::Mode::DC ? Digital::kNever : l.pass->t;
    double sum = chip().draws * (l.v(vcc()) - l.v(gnd()));
    for (int k = 0; k < count(); ++k) {
        double up = 0, down = 0;
        drive(k, t, up, down);
        sum += up * (l.v(vcc()) - l.v(pins[static_cast<size_t>(k)]));
    }
    return sum;
}

std::complex<double> MicroDevice::currentAC(const AcLoad&, const std::complex<double>* xac) const {
    std::complex<double> sum = chip().draws * (detail::acV(xac, vcc()) - detail::acV(xac, gnd()));
    for (int k = 0; k < count(); ++k) {
        double up = 0, down = 0;
        drive(k, Digital::kNever, up, down);
        sum += up * (detail::acV(xac, vcc()) - detail::acV(xac, pins[static_cast<size_t>(k)]));
    }
    return sum;
}

void MicroDevice::take(std::int64_t at, const std::string& text) {
    const std::int64_t keep = std::max<std::int64_t>(0, at - logFrom_);
    if (keep < static_cast<std::int64_t>(log_.size())) log_.resize(static_cast<size_t>(keep));
    log_ += text;
    if (log_.size() > 200000) {
        const size_t gone = log_.size() - 150000;
        log_.erase(0, gone);
        logFrom_ += static_cast<std::int64_t>(gone);
    }
}

// ------------------------------------------------------------------- among the digital events

/// A chip's pins as its program sees them.
struct Digital::Heard final : CPins {
    const Digital& d;
    const MicroDevice& m;
    const MicroState& s;
    Heard(const Digital& all, const MicroDevice& device, const MicroState& state) : d(all), m(device), s(state) {}
    double at(int node, std::int64_t cycle) const { return d.nodeAt(node, static_cast<double>(cycle) / m.chip().clock); }
    bool level(int pin) const override { return s.pins[static_cast<size_t>(pin)].in; }
    double supply(std::int64_t cycle) const override { return at(m.vcc(), cycle) - at(m.gnd(), cycle); }
    double share(int pin, std::int64_t cycle) const override {
        const double span = supply(cycle);
        return span > 1e-3 ? (at(m.pins[static_cast<size_t>(pin)], cycle) - at(m.gnd(), cycle)) / span : 0.0;
    }
};

double Digital::microShare(const MicroDevice& m, int pin, const std::vector<double>& x) {
    const auto at = [&](int n) { return n >= 0 ? x[static_cast<size_t>(n)] : 0.0; };
    const double span = at(m.vcc()) - at(m.gnd());
    return span > 1e-3 ? (at(m.pins[static_cast<size_t>(pin)]) - at(m.gnd())) / span : 0.0;
}

/// The pins begin to go at t to what the program has them do; `now`: they are there already.
void Digital::microApply(LogicState& s, int k, double t, bool now) const {
    const MicroDevice& m = *micros_[static_cast<size_t>(k)];
    MicroState& st = s.micros[static_cast<size_t>(k)];
    const double g = 1 / m.chip().rout, weak = 1 / m.chip().pullup;
    st.pending = false;
    for (size_t j = 0; j < st.pins.size(); ++j) {
        MicroState::Pin& p = st.pins[j];
        const CState::Pin& c = st.c.pins[j];
        const double up = c.drive == CState::Pin::Push && c.level ? g : c.drive == CState::Pin::PullUp ? weak : 0.0;
        const double down = c.drive == CState::Pin::Push && !c.level ? g : c.drive == CState::Pin::PullDown ? weak : 0.0;
        if (!now && up == p.up && down == p.down) continue;
        const double a = now ? 1.0 : std::clamp((t - p.since) / MicroDevice::kEdge, 0.0, 1.0);
        p.fromUp = now ? up : p.fromUp + a * (p.up - p.fromUp);
        p.fromDown = now ? down : p.fromDown + a * (p.down - p.fromDown);
        p.up = up, p.down = down, p.since = t;
    }
}

/// In reset while the supply is too low or the reset pin active; the program starts anew when both are good.
void Digital::microHold(LogicState& s, int k, double supply, double t, bool now) const {
    const MicroDevice& m = *micros_[static_cast<size_t>(k)];
    MicroState& st = s.micros[static_cast<size_t>(k)];
    bool held = supply < (st.held ? 1.0 : 0.95) * m.chip().supplyMin;
    for (size_t j = 0; j < st.pins.size(); ++j) {
        const CChip::Pin& p = m.chip().pins[j];
        if (p.reset) held = held || st.pins[j].in == p.resetHigh;
    }
    if (held == st.held && !now) return;
    st.held = held;
    m.machine().reset(st.c, static_cast<std::int64_t>(std::ceil(t * m.chip().clock)));
    microApply(s, k, t, now);
}

/// The levels and the supply that x gives, at rest: after an operating point.
void Digital::microRest(const std::vector<double>& x, double t) {
    const auto at = [&](int n) { return n >= 0 ? x[static_cast<size_t>(n)] : 0.0; };
    for (size_t k = 0; k < micros_.size(); ++k) {
        const MicroDevice& m = *micros_[k];
        for (int j = 0; j < m.count(); ++j) state.micros[k].pins[static_cast<size_t>(j)].in = microShare(m, j, x) > (m.chip().low + m.chip().high) / 2;
        microHold(state, static_cast<int>(k), at(m.vcc()) - at(m.gnd()), t, true);
    }
}

void Digital::microReset() {
    state.micros.assign(micros_.size(), MicroState());
    for (size_t k = 0; k < micros_.size(); ++k) {
        MicroState& st = state.micros[k];
        st.pins.resize(static_cast<size_t>(micros_[k]->count()));
        micros_[k]->machine().reset(st.c, 0);
        micros_[k]->take(0, "");
        microApply(state, static_cast<int>(k), 0, true);
    }
}

/// Runs chip k's program until `until`, or a pin of it changes: pending then.
void Digital::microRun(LogicState& s, int k, double until) const {
    const MicroDevice& m = *micros_[static_cast<size_t>(k)];
    MicroState& st = s.micros[static_cast<size_t>(k)];
    const double clock = m.chip().clock;
    if (st.held || st.pending) return;
    if (!m.machine().run(st.c, static_cast<std::int64_t>(std::floor(until * clock)), Heard(*this, m, st))) return;
    st.pending = true;
    st.at = static_cast<double>(st.c.cycles + 1) / clock;   // it takes a cycle: never at once
}

void Digital::microFlip(LogicState& s, int input, double t) const {
    for (size_t k = 0; k < micros_.size(); ++k) {
        const int n = micros_[k]->count();
        if (input >= n) {
            input -= n;
            continue;
        }
        MicroState& st = s.micros[k];
        st.pins[static_cast<size_t>(input)].in = !st.pins[static_cast<size_t>(input)].in;
        if (micros_[k]->chip().pins[static_cast<size_t>(input)].reset) microHold(s, static_cast<int>(k), st.held ? nodeAt(micros_[k]->vcc(), t) - nodeAt(micros_[k]->gnd(), t) : 1e9, t, false);
        return;
    }
}

/// The inputs that x0 to x1 takes across a threshold.
void Digital::microCross(double t0, double t1, const std::vector<double>& x0, const std::vector<double>& x1) {
    int input = static_cast<int>(inDev_.size());
    for (size_t k = 0; k < micros_.size(); ++k) {
        const MicroDevice& m = *micros_[k];
        for (int j = 0; j < m.count(); ++j, ++input) {
            const bool is = state.micros[k].pins[static_cast<size_t>(j)].in;
            const double a = microShare(m, j, x0), b = microShare(m, j, x1), level = is ? m.chip().low : m.chip().high;
            if (is ? b > level : b < level) continue;
            crossings_.push_back({ t0 + (a == b ? 0.0 : std::clamp((level - a) / (b - a), 0.0, 1.0)) * (t1 - t0), input });
        }
    }
}

/// A step to t1 has been taken over: the supplies, and what went out by Serial.
void Digital::microTaken(double t1, const std::vector<double>& x1) {
    const auto at = [&](int n) { return n >= 0 ? x1[static_cast<size_t>(n)] : 0.0; };
    for (size_t k = 0; k < micros_.size(); ++k) {
        MicroState& st = state.micros[k];
        microHold(state, static_cast<int>(k), at(micros_[k]->vcc()) - at(micros_[k]->gnd()), t1, false);
        if (st.c.said.empty()) continue;
        micros_[k]->take(st.sent, st.c.said);
        st.sent += static_cast<std::int64_t>(st.c.said.size());
        st.c.said.clear();
    }
}

}  // namespace ohm::sim
