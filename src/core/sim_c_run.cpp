// src/core/sim_c_run.cpp - runs the steps of a compiled C program (sim_c_run.h).
#include "sim_c_work.h"

#include <algorithm>
#include <cmath>

namespace ohm::sim {

void CMachine::reset(CState& s, std::int64_t cycle) const {
    const std::string said = std::move(s.said);
    std::vector<std::uint8_t> eeprom = std::move(s.eeprom);
    s = CState();
    s.said = said, s.eeprom = std::move(eeprom);
    s.cycles = s.born = cycle;
    s.pins.resize(chip_.pins.size());
    s.plain.assign(chip_.registers.size(), 0);
    for (size_t k = 0; k < s.plain.size(); ++k)
        if (chip_.registers[k].does == CChip::Register::Does::Mode4) s.plain[k] = 0x44444444;
    s.adcBits = chip_.adcBits, s.pwmBits = chip_.pwmBits, s.pwmFreq = chip_.pwmFreq;
    for (CState::Pin& p : s.pins) p.latch = chip_.weakHigh;
    if (code_ != nullptr) {
        s.ram = code_->data;
        s.pc = code_->start;
        s.fp = static_cast<int>(s.ram.size());
    }
    s.halted = code_ == nullptr;
    drives(s);
}

bool CMachine::drives(CState& s) const {
    bool moved = false;
    for (size_t k = 0; k < s.pins.size(); ++k) {
        CState::Pin& p = s.pins[k];
        const CChip::Pin& c = chip_.pins[k];
        bool level = p.latch;
        if (p.wave != 0) level = p.high >= p.period || (p.high > 0 && (s.cycles - p.from) % p.period < p.high);
        CState::Pin::Drive d = CState::Pin::Open;
        if (c.reset) d = c.resetHigh ? CState::Pin::PullDown : CState::Pin::PullUp, level = !c.resetHigh;
        else if (chip_.weakHigh) d = !level ? CState::Pin::Push : c.openDrain ? CState::Pin::Open : CState::Pin::PullUp;
        else if (c.inputOnly) d = CState::Pin::Open;
        else if (p.mode == 1) d = level && c.openDrain ? CState::Pin::Open : CState::Pin::Push;
        else if (p.mode == 4) d = level ? CState::Pin::Open : CState::Pin::Push;
        else if (p.mode == 2 || (p.mode == 0 && chip_.latchPulls && p.latch)) d = CState::Pin::PullUp, level = true;
        else if (p.mode == 3) d = CState::Pin::PullDown, level = false;
        if (d == CState::Pin::Open) level = p.level;   // nobody hears it
        moved = moved || d != p.drive || level != p.level;
        p.drive = d, p.level = level;
    }
    return moved;
}

std::int64_t CMachine::events(const CState& s) const {
    std::int64_t n = INT64_MAX;
    for (const CState::Pin& p : s.pins) {
        if (p.wave == 0) continue;
        if (p.end != 0) n = std::min(n, p.end);
        if (p.high <= 0 || p.high >= p.period) continue;
        const std::int64_t phase = (s.cycles - p.from) % p.period;
        n = std::min(n, s.cycles + (phase < p.high ? p.high : p.period) - phase);
    }
    const auto bitAfter = [&](std::int64_t from, std::int64_t half) {   // the next middle or edge of a bit
        const std::int64_t k = (s.cycles - from - half) / s.bit;
        return from + half + (s.cycles < from + half ? 0 : k + 1) * s.bit;
    };
    if (s.bit > 0 && !s.tx.empty()) n = std::min(n, bitAfter(s.txFrom, 0));
    if (s.bit > 0 && s.rxFrom != 0) n = std::min(n, bitAfter(s.rxFrom, s.bit / 2));
    if (s.everyHandler != 0) n = std::min(n, std::max(s.everyNext, s.cycles + 1));
    if (s.wait != CState::Wait::None && s.waitEnd != 0) n = std::min(n, s.waitEnd);
    return n;
}

std::int64_t CMachine::next(const CState& s) const {
    const std::int64_t n = events(s);
    return s.halted || s.wait != CState::Wait::None ? n : std::min(n, std::max(s.sleep, s.cycles));
}

/// What happens by itself at this cycle: the ends of tones, Serial's bits, the timer, the edges at the pins.
void CMachine::timers(CState& s, const CPins& pins) const {
    for (CState::Pin& p : s.pins)
        if (p.wave != 0 && p.end != 0 && s.cycles >= p.end) p.wave = 0, p.latch = false;
    while (s.bit > 0 && !s.tx.empty() && s.cycles >= s.txFrom + 10 * s.bit) {
        s.tx.erase(0, 1);
        s.txFrom += 10 * s.bit;
    }
    if (s.bit > 0 && chip_.tx >= 0) {
        CState::Pin& p = s.pins[static_cast<size_t>(chip_.tx)];
        const std::int64_t k = s.tx.empty() ? 9 : (s.cycles - s.txFrom) / s.bit;
        p.latch = k >= 9 || (k > 0 && ((static_cast<unsigned char>(s.tx[0]) >> (k - 1)) & 1) != 0);
    }
    if (s.bit > 0 && chip_.rx >= 0) {
        const bool high = pins.level(chip_.rx);
        if (s.rxFrom == 0) {
            if (!high) s.rxFrom = s.cycles, s.got.clear();
        } else if (s.cycles >= s.rxFrom + s.bit / 2 + static_cast<std::int64_t>(s.got.size()) * s.bit) {
            s.got += high ? '1' : '0';
            if (s.got.size() == 10) {   // start, 8 bits, stop
                unsigned char c = 0;
                for (int k = 0; k < 8; ++k) c = static_cast<unsigned char>(c | (s.got[static_cast<size_t>(k + 1)] == '1' ? 1 << k : 0));
                if (s.got[0] == '0' && s.got[9] == '1' && s.rx.size() < 64) s.rx += static_cast<char>(c);
                s.rxFrom = 0;
            }
        }
    }
    if (s.everyHandler != 0 && s.cycles >= s.everyNext) {
        s.everyDue = true;
        s.everyNext += std::max<std::int64_t>(1, (s.cycles - s.everyNext) / s.every + 1) * s.every;
    }
    for (size_t k = 0; k < s.pins.size() && k < 64; ++k) {
        CState::Pin& p = s.pins[k];
        if (p.irq == 0) continue;
        const bool now = pins.level(static_cast<int>(k));
        const bool edge = now != p.seen && (p.irq == 1 || (p.irq == 2 && !now) || (p.irq == 3 && now));
        if (edge || (p.irq == 4 && !now) || (p.irq == 5 && now)) s.pending |= 1ull << k;
        p.seen = now;
    }
}

// ------------------------------------------------------------------------------------------- the steps

namespace {

std::uint64_t bare(std::int64_t v) { return static_cast<std::uint64_t>(v); }
std::int64_t whole(std::uint64_t v) { return static_cast<std::int64_t>(v); }

/// A fraction as a whole number, held at the ends of 64 bits.
std::int64_t toWhole(double v) { return std::isnan(v) ? 0 : static_cast<std::int64_t>(std::clamp(v, -9.2e18, 9.2e18)); }

}  // namespace

bool CMachine::run(CState& s, std::int64_t until, const CPins& pins) const {
    if (code_ == nullptr) return false;
    CWork w(*this, s, pins);
    std::copy(s.stack.begin(), s.stack.end(), w.stack);
    w.top = static_cast<int>(s.stack.size());
    std::int64_t* const v = w.stack;
    int top = w.top;
    bool moved = false;
    while (!moved) {
        timers(s, pins);
        if (drives(s)) {
            moved = true;
            break;
        }
        if (s.interrupts && !s.halted && (s.pending != 0 || s.everyDue) && s.wait == CState::Wait::None) {
            int handler = 0;
            if (s.everyDue) {
                s.everyDue = false;
                handler = s.everyHandler;
            } else {
                const int k = std::countr_zero(s.pending);
                s.pending &= s.pending - 1;
                handler = s.pins[static_cast<size_t>(k)].handler;
            }
            if (handler > 0 && handler <= static_cast<int>(code_->functions.size())) {
                w.top = top;
                w.call(handler - 1, true);
                top = w.top;
                s.interrupts = false;
                s.cycles += static_cast<std::int64_t>(chip_.call);
            }
        }
        if (s.wait != CState::Wait::None) {   // pulseIn() and a full serial buffer
            bool over = s.waitEnd != 0 && s.cycles >= s.waitEnd;
            std::int64_t result = 0;
            if (s.wait == CState::Wait::Sent) {
                over = s.tx.size() < static_cast<size_t>(s.waitPin);
            } else if (const bool level = pins.level(s.waitPin); !over && s.wait == CState::Wait::PulseStart && level == s.waitLevel) {
                s.wait = CState::Wait::PulseEnd, s.waitFrom = s.cycles;
            } else if (!over && s.wait == CState::Wait::PulseEnd && level != s.waitLevel) {
                over = true;
                result = static_cast<std::int64_t>(static_cast<double>(s.cycles - s.waitFrom) / chip_.clock * 1e6 + 0.5);
            }
            if (over) {
                if (s.wait != CState::Wait::Sent) v[top++] = result;
                s.wait = CState::Wait::None;
            }
        }
        if (s.cycles >= until) break;
        const std::int64_t event = events(s), limit = std::min(until, std::max(event, s.cycles + 1));
        if (s.halted || s.wait != CState::Wait::None || s.sleep > s.cycles) {
            s.cycles = std::min(until, next(s));
            if (s.cycles >= until) {
                timers(s, pins);
                moved = drives(s);
                break;
            }
            continue;
        }
        w.stop = false;
        const CStep* const steps = code_->steps.data();
        const std::int64_t* const big = code_->big.data();
        std::int64_t cycles = s.cycles;
        while (cycles < limit) {
            const CStep& k = steps[s.pc++];
            cycles += k.cycles;
            if (top > CWork::kDeep) {
                w.fail("its RAM is used up: too many calls inside calls");
                break;
            }
            switch (k.op) {
                case COp::Const: v[top++] = k.n; break;
                case COp::Big: v[top++] = big[k.n]; break;
                case COp::Lea: v[top++] = kRam + s.fp + k.n; break;
                case COp::LoadLocal: v[top++] = w.load(k.type, s.ram.data() + s.fp + k.n); break;
                case COp::StoreLocal: w.store(k.type, s.ram.data() + s.fp + k.n, v[top - 1]); break;
                case COp::LoadGlobal: case COp::Load: {
                    const std::int64_t a = k.op == COp::Load ? v[--top] : k.n;
                    const std::uint8_t* const p = w.memory(a, cSize(k.type), false);
                    v[top++] = p != nullptr ? w.load(k.type, p) : 0;
                    break;
                }
                case COp::StoreGlobal:
                    if (std::uint8_t* const p = w.memory(k.n, cSize(k.type), true)) w.store(k.type, p, v[top - 1]);
                    break;
                case COp::Store: {
                    const std::int64_t x = v[--top];
                    if (std::uint8_t* const p = w.memory(v[top - 1], cSize(k.type), true)) w.store(k.type, p, x);
                    v[top - 1] = x;
                    break;
                }
                case COp::Step:
                    if (std::uint8_t* const p = w.memory(v[top - 1], cSize(k.type), true)) {
                        const std::int64_t old = w.load(k.type, p);
                        const std::int64_t now = k.type == CType::F32 || k.type == CType::F64 ? CWork::bits(CWork::real(old) + k.n) : cCut(whole(bare(old) + bare(k.n)), k.type);
                        w.store(k.type, p, now);
                        v[top - 1] = now;
                    }
                    break;
                case COp::Copy: {
                    const std::int64_t from = v[--top];
                    const std::uint8_t* const p = w.memory(from, k.n, false);
                    std::uint8_t* const to = w.memory(v[top - 1], k.n, true);
                    if (p != nullptr && to != nullptr) std::memmove(to, p, static_cast<size_t>(k.n));
                    break;
                }
                case COp::Zero: std::memset(s.ram.data() + s.fp + k.n, 0, static_cast<size_t>(v[--top])); break;
                case COp::Dup: v[top] = v[top - 1]; ++top; break;
                case COp::Pop: --top; break;
                case COp::Swap: std::swap(v[top - 1], v[top - 2]); break;
                case COp::Add: --top; v[top - 1] = cCut(whole(bare(v[top - 1]) + bare(v[top])), k.type); break;
                case COp::Sub: --top; v[top - 1] = cCut(whole(bare(v[top - 1]) - bare(v[top])), k.type); break;
                case COp::Mul: --top; v[top - 1] = cCut(whole(bare(v[top - 1]) * bare(v[top])), k.type); break;
                case COp::Div: case COp::Mod: {
                    const std::int64_t b = v[--top], a = v[top - 1];
                    if (b == 0) {
                        w.fail("it divides by 0");
                    } else if (k.type == CType::U64) {
                        v[top - 1] = whole(k.op == COp::Div ? bare(a) / bare(b) : bare(a) % bare(b));
                    } else if (b == -1) {
                        v[top - 1] = k.op == COp::Div ? cCut(whole(0 - bare(a)), k.type) : 0;
                    } else {
                        v[top - 1] = cCut(k.op == COp::Div ? a / b : a % b, k.type);
                    }
                    break;
                }
                case COp::And: --top; v[top - 1] &= v[top]; break;
                case COp::Or: --top; v[top - 1] |= v[top]; break;
                case COp::Xor: --top; v[top - 1] = cCut(v[top - 1] ^ v[top], k.type); break;
                case COp::Shl: --top; v[top - 1] = v[top] < 0 || v[top] > 63 ? 0 : cCut(whole(bare(v[top - 1]) << v[top]), k.type); break;
                case COp::Shr:
                    --top;
                    if (k.type == CType::U64) v[top - 1] = v[top] < 0 || v[top] > 63 ? 0 : whole(bare(v[top - 1]) >> v[top]);
                    else v[top - 1] >>= std::clamp<std::int64_t>(v[top], 0, 63);
                    break;
                case COp::Neg: v[top - 1] = cCut(whole(0 - bare(v[top - 1])), k.type); break;
                case COp::Inv: v[top - 1] = cCut(~v[top - 1], k.type); break;
                case COp::Not: v[top - 1] = v[top - 1] == 0; break;
                case COp::Lt: --top; v[top - 1] = k.type == CType::U64 ? bare(v[top - 1]) < bare(v[top]) : v[top - 1] < v[top]; break;
                case COp::Le: --top; v[top - 1] = k.type == CType::U64 ? bare(v[top - 1]) <= bare(v[top]) : v[top - 1] <= v[top]; break;
                case COp::Eq: --top; v[top - 1] = v[top - 1] == v[top]; break;
                case COp::Ne: --top; v[top - 1] = v[top - 1] != v[top]; break;
                case COp::FAdd: case COp::FSub: case COp::FMul: case COp::FDiv: {
                    const double b = CWork::real(v[--top]), a = CWork::real(v[top - 1]);
                    const double r = k.op == COp::FAdd ? a + b : k.op == COp::FSub ? a - b : k.op == COp::FMul ? a * b : a / b;
                    v[top - 1] = CWork::bits(k.type == CType::F32 ? static_cast<double>(static_cast<float>(r)) : r);
                    break;
                }
                case COp::FNeg: v[top - 1] = CWork::bits(-CWork::real(v[top - 1])); break;
                case COp::FNot: v[top - 1] = CWork::real(v[top - 1]) == 0; break;
                case COp::FLt: --top; v[top - 1] = CWork::real(v[top - 1]) < CWork::real(v[top]); break;
                case COp::FLe: --top; v[top - 1] = CWork::real(v[top - 1]) <= CWork::real(v[top]); break;
                case COp::FEq: --top; v[top - 1] = CWork::real(v[top - 1]) == CWork::real(v[top]); break;
                case COp::FNe: --top; v[top - 1] = CWork::real(v[top - 1]) != CWork::real(v[top]); break;
                case COp::ToFloat: case COp::ToFloatU: {
                    const double r = k.op == COp::ToFloat ? static_cast<double>(v[top - 1]) : static_cast<double>(bare(v[top - 1]));
                    v[top - 1] = CWork::bits(k.type == CType::F32 ? static_cast<double>(static_cast<float>(r)) : r);
                    break;
                }
                case COp::ToInt: v[top - 1] = k.type == CType::Bool ? CWork::real(v[top - 1]) != 0 : cCut(toWhole(CWork::real(v[top - 1])), k.type); break;
                case COp::Cut: v[top - 1] = k.type == CType::F32 ? CWork::bits(static_cast<double>(static_cast<float>(CWork::real(v[top - 1])))) : cCut(v[top - 1], k.type); break;
                case COp::Jump:
                    s.pc += k.n - 1;
                    if (k.n == 0) cycles = std::max(cycles, limit);   // while (1); waits for an interrupt
                    break;
                case COp::IfNot: if (v[--top] == 0) s.pc += k.n - 1; break;
                case COp::If: if (v[--top] != 0) s.pc += k.n - 1; break;
                case COp::RegLoad:
                    s.cycles = cycles;
                    v[top++] = w.readRegister(k.n, k.type == CType::Bool);
                    break;
                case COp::RegStore: w.writeRegister(k.n, static_cast<std::uint32_t>(v[top - 1])); break;
                case COp::Call: case COp::CallAt: case COp::Return: case COp::Built: {
                    s.cycles = cycles;
                    w.top = top;
                    if (k.op == COp::Call) {
                        w.call(k.n, false);
                    } else if (k.op == COp::CallAt) {
                        const std::int64_t f = v[--w.top];
                        if (f < 1 || f > static_cast<std::int64_t>(code_->functions.size()) || static_cast<int>(code_->functions[static_cast<size_t>(f - 1)].params.size()) != k.n) w.fail("it calls a function through a pointer that points to none");
                        else w.call(static_cast<int>(f - 1), false);
                    } else if (k.op == COp::Return) {
                        w.back();
                    } else {
                        w.built(static_cast<CLib>(k.n), static_cast<int>(k.type));
                    }
                    top = w.top;
                    cycles = s.cycles;
                    break;
                }
                case COp::Halt: s.halted = w.stop = true; break;
            }
            if (w.stop) break;
        }
        s.cycles = std::max(s.cycles, cycles);
        if (w.pinsMoved) {
            w.pinsMoved = false;
            moved = drives(s);
        }
    }
    s.stack.assign(v, v + top);
    return moved;
}

}  // namespace ohm::sim
