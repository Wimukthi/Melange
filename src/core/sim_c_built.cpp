// src/core/sim_c_built.cpp - what the functions every C program knows do (cLibrary, sim_c.h): pins, time, serial port,
// mathematics and texts.
#include "sim_c_work.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace ohm::sim {

std::string cFormat(const std::string& form, const std::int64_t* values, const std::string& kinds, int intSize, const std::string* texts) {
    std::string out;
    size_t next = 0;
    for (size_t k = 0; k < form.size(); ++k) {
        if (form[k] != '%') {
            out += form[k];
            continue;
        }
        if (++k < form.size() && form[k] == '%') {
            out += '%';
            continue;
        }
        std::string spec = "%";
        const auto star = [&] {
            if (k < form.size() && form[k] == '*') {
                spec += std::to_string(next < kinds.size() ? std::clamp<std::int64_t>(values[next], -200, 200) : 0);
                ++next, ++k;
            }
        };
        while (k < form.size() && std::string("-+ #0").find(form[k]) != std::string::npos) spec += form[k++];
        star();
        for (int digits = 0; k < form.size() && std::isdigit(static_cast<unsigned char>(form[k])); ++k)
            if (++digits <= 3) spec += form[k];
        if (k < form.size() && form[k] == '.') {
            spec += form[k++];
            star();
            for (int digits = 0; k < form.size() && std::isdigit(static_cast<unsigned char>(form[k])); ++k)
                if (++digits <= 2) spec += form[k];
        }
        bool isLong = false;
        while (k < form.size() && std::string("lhzjt").find(form[k]) != std::string::npos) isLong = isLong || form[k] == 'l', ++k;
        if (k >= form.size()) break;
        const char c = form[k];
        const char kind = next < kinds.size() ? kinds[next] : 0;
        if (kind == 0) {   // no value for it, as on a chip: whatever is there
            out += '?';
            continue;
        }
        const std::int64_t v = values[next];
        const double real = kind == 'f' ? std::bit_cast<double>(v) : static_cast<double>(v);
        const long long whole = kind == 'f' ? static_cast<long long>(std::clamp(std::isnan(real) ? 0.0 : real, -9e18, 9e18)) : static_cast<long long>(v);
        char b[512];
        b[0] = 0;
        if (c == 'd' || c == 'i') {
            std::snprintf(b, sizeof b, (spec + "lld").c_str(), whole);
        } else if (c == 'u' || c == 'x' || c == 'X' || c == 'o' || c == 'b') {
            const unsigned long long cut = static_cast<unsigned long long>(whole) & (isLong || intSize >= 4 ? 0xffffffffull : 0xffffull);
            std::snprintf(b, sizeof b, (spec + "ll" + c).c_str(), cut);
        } else if (c == 'c') {
            b[0] = static_cast<char>(whole), b[1] = 0;
        } else if (c == 's' || c == 'S') {
            std::snprintf(b, sizeof b, (spec + "s").c_str(), kind == 's' ? texts[next].c_str() : "?");
        } else if (std::string("fFeEgG").find(c) != std::string::npos) {
            std::snprintf(b, sizeof b, (spec + c).c_str(), real);
        } else if (c == 'p') {
            std::snprintf(b, sizeof b, "0x%llx", static_cast<unsigned long long>(whole));
        }
        out += b;
        ++next;
    }
    return out;
}

std::string CWork::text(std::int64_t address) {
    std::string out;
    for (;; ++address) {
        const std::uint8_t* const p = memory(address, 1, false);
        if (p == nullptr || *p == 0 || out.size() > 65535) return out;
        out += static_cast<char>(*p);
    }
}

/// The program stands still for this long; interrupts do not.
void CWork::wait(double cycles) {
    if (!(cycles > 0)) return;
    s.sleep = s.cycles + static_cast<std::int64_t>(std::min(std::ceil(cycles), 4e18));
    stop = true;
}

int CWork::pin(std::int64_t number, bool analog) {
    const int n = static_cast<int>(std::clamp<std::int64_t>(number, -1, 100000));
    if (analog && chip.adcChannelFirst)
        for (size_t k = 0; k < chip.pins.size(); ++k)
            if (chip.pins[k].adc == n) return static_cast<int>(k);
    if (const int k = chip.pinOf(n); k >= 0 && (!analog || chip.pins[static_cast<size_t>(k)].adc >= 0)) return k;
    if (analog)
        for (size_t k = 0; k < chip.pins.size(); ++k)
            if (chip.pins[k].adc == n) return static_cast<int>(k);
    fail("pin " + std::to_string(n) + (analog ? " has no analog input on the " : " does not exist on the ") + chip.name);
    return -1;
}

void CWork::send(const std::string& bytes) {
    s.said += bytes;
    if (s.said.size() > 65536) s.said.erase(0, s.said.size() - 65536);
    if (s.bit <= 0 || chip.tx < 0 || bytes.empty()) return;
    if (s.tx.empty()) s.txFrom = s.cycles;
    s.tx += bytes;
    if (s.tx.size() > 64) {   // the buffer is full: it goes on when there is room again
        s.wait = CState::Wait::Sent, s.waitPin = 64, s.waitEnd = 0;
    }
    pinsMoved = stop = true;
}

void CWork::built(CLib f, int count) {
    std::int64_t* const a = stack + top - count;   // its values
    const auto f1 = [&](double v) { a[0] = bits(chip.doubleSize == 4 ? static_cast<double>(static_cast<float>(v)) : v); };
    const char result = cLibrary(f).result;
    const auto cycles = [&](double n) { s.cycles += static_cast<std::int64_t>(n); };
    std::int64_t r = 0;
    const double x = count > 0 ? real(a[0]) : 0, y = count > 1 ? real(a[1]) : 0;
    if (f >= CLib::sin && f <= CLib::fmod) cycles(f <= CLib::sqrt ? chip.fmul * 12 : chip.fadd);
    switch (f) {
        case CLib::pinMode:
            cycles(chip.digitalCycles);
            if (const int p = pin(a[0]); p >= 0) {
                CState::Pin& q = s.pins[static_cast<size_t>(p)];
                if (a[1] < 0 || a[1] > 4) return fail("pinMode() was given a mode that does not exist");
                if (a[1] == 1 && chip.pins[static_cast<size_t>(p)].inputOnly) return fail("pin " + chip.pins[static_cast<size_t>(p)].name + " can only be an input");
                q.mode = static_cast<std::uint8_t>(a[1]);
                if (chip.weakHigh && a[1] != 1) q.latch = true;
                if (chip.latchPulls && a[1] != 1) q.latch = a[1] == 2;
                pinsMoved = stop = true;
            }
            break;
        case CLib::digitalWrite: case CLib::noTone:
            cycles(chip.digitalCycles);
            if (const int p = pin(a[0]); p >= 0) {
                CState::Pin& q = s.pins[static_cast<size_t>(p)];
                q.wave = 0;
                q.latch = f == CLib::digitalWrite && a[1] != 0;
                pinsMoved = stop = true;
            }
            break;
        case CLib::digitalRead:
            cycles(chip.digitalCycles);
            if (const int p = pin(a[0]); p >= 0) r = pins.level(p) ? 1 : 0;
            break;
        case CLib::analogRead:
            if (const int p = pin(a[0], true); p >= 0) {
                double share = pins.share(p, s.cycles);
                if (chip.adcRef > 0) share *= pins.supply(s.cycles) / chip.adcRef;
                const double most = std::ldexp(1.0, s.adcBits);
                r = static_cast<std::int64_t>(std::clamp(std::floor(share * most), 0.0, most - 1));
                wait(chip.adcTime * chip.clock);
            }
            break;
        case CLib::analogWrite:
            cycles(chip.digitalCycles);
            if (const int p = pin(a[0]); p >= 0) {
                CState::Pin& q = s.pins[static_cast<size_t>(p)];
                const double most = std::ldexp(1.0, s.pwmBits) - 1, duty = std::clamp(static_cast<double>(a[1]) / most, 0.0, 1.0);
                q.mode = 1;
                q.end = 0;
                if (!chip.pins[static_cast<size_t>(p)].pwm) {   // as a sketch on a pin without PWM: low or high
                    q.wave = 0, q.latch = duty >= 0.5;
                } else {
                    if (q.wave != 1) q.from = s.cycles;
                    q.wave = 1;
                    q.period = std::max<std::int64_t>(2, std::llround(chip.clock / (chip.pins[static_cast<size_t>(p)].pwmFreq > 0 && s.pwmFreq == chip.pwmFreq ? chip.pins[static_cast<size_t>(p)].pwmFreq : s.pwmFreq)));
                    q.high = std::llround(duty * static_cast<double>(q.period));
                }
                pinsMoved = stop = true;
            }
            break;
        case CLib::analogReadResolution: s.adcBits = static_cast<int>(std::clamp<std::int64_t>(a[0], 1, 16)); break;
        case CLib::analogWriteResolution: s.pwmBits = static_cast<int>(std::clamp<std::int64_t>(a[0], 1, 16)); break;
        case CLib::analogWriteFrequency:
            if (!(x > 0) || x > chip.clock / 2) return fail("analogWriteFrequency() needs a frequency below half the clock");
            s.pwmFreq = x;
            break;
        case CLib::delay: wait(static_cast<double>(a[0]) * 1e-3 * chip.clock); break;
        case CLib::delayMicroseconds: wait(x * 1e-6 * chip.clock); break;
        case CLib::delayCycles: wait(static_cast<double>(a[0])); break;
        case CLib::millis: r = static_cast<std::int64_t>(static_cast<double>(s.cycles - s.born) / chip.clock * 1e3) & 0xffffffff; break;
        case CLib::micros: r = static_cast<std::int64_t>(static_cast<double>(s.cycles - s.born) / chip.clock * 1e6) & 0xffffffff; break;
        case CLib::tone:
            cycles(chip.digitalCycles);
            if (const int p = pin(a[0]); p >= 0) {
                if (a[1] <= 0) return fail("tone() needs a frequency above 0");
                CState::Pin& q = s.pins[static_cast<size_t>(p)];
                q.mode = 1, q.wave = 2, q.from = s.cycles;
                q.period = std::max<std::int64_t>(2, std::llround(chip.clock / static_cast<double>(a[1])));
                q.high = q.period / 2;
                q.end = count > 2 && a[2] > 0 ? s.cycles + std::llround(static_cast<double>(a[2]) * 1e-3 * chip.clock) : 0;
                pinsMoved = stop = true;
            }
            break;
        case CLib::pulseIn:
            if (const int p = pin(a[0]); p >= 0) {
                s.wait = CState::Wait::PulseStart, s.waitPin = p, s.waitLevel = a[1] != 0;
                s.waitEnd = s.cycles + std::llround((count > 2 ? static_cast<double>(a[2]) : 1e6) * 1e-6 * chip.clock);
                stop = true;
                top -= count;
                return;              // its value comes when the pulse has ended
            }
            break;
        case CLib::shiftOut: case CLib::shiftIn: break;   // compiled from C (sim_c_pre.cpp)
        case CLib::attachInterrupt: case CLib::detachInterrupt:
            if (const int p = pin(a[0]); p >= 0) {
                CState::Pin& q = s.pins[static_cast<size_t>(p)];
                const bool on = f == CLib::attachInterrupt;
                if (on && (a[2] < 1 || a[2] > 3)) return fail("attachInterrupt() needs RISING, FALLING or CHANGE");
                q.irq = on ? static_cast<std::uint8_t>(a[2]) : 0;
                q.handler = on ? static_cast<int>(a[1]) : 0;
                q.seen = pins.level(p);
                if (p < 64) s.pending &= ~(1ull << p);
            }
            break;
        case CLib::interrupts: s.interrupts = stop = true; break;
        case CLib::noInterrupts: s.interrupts = false; break;
        case CLib::everyMicros:
            s.every = std::max<std::int64_t>(1, std::llround(static_cast<double>(a[0]) * 1e-6 * chip.clock));
            s.everyNext = s.cycles + s.every;
            s.everyHandler = a[0] > 0 ? static_cast<int>(a[1]) : 0;
            s.everyDue = false;
            stop = true;
            break;
        case CLib::pwmMicros: {
            const int k = pin(a[0]);
            if (k < 0) return;
            CState::Pin& p = s.pins[static_cast<size_t>(k)];
            const auto length = [&](std::int64_t us) { return std::llround(static_cast<double>(us) * 1e-6 * chip.clock); };
            const bool goesOn = p.wave == 1 && p.period == length(a[2]);   // the next pulse has the new length
            p.mode = 1, p.latch = false, p.end = 0;
            p.wave = a[1] > 0 && a[2] > 0 ? 1 : 0;
            if (!goesOn) p.from = s.cycles;
            p.high = length(a[1]), p.period = std::max<std::int64_t>(1, length(a[2]));
            pinsMoved = stop = true;
            break;
        }
        case CLib::eepromRead: case CLib::eepromWrite: {
            if (a[0] < 0 || a[0] > 65535) return fail("the EEPROM has no address " + std::to_string(a[0]));
            const size_t k = static_cast<size_t>(a[0]);
            if (f == CLib::eepromRead) {
                r = k < s.eeprom.size() ? s.eeprom[k] : 255;
                break;
            }
            if (s.eeprom.size() <= k) s.eeprom.resize(k + 1, 255);
            s.eeprom[k] = static_cast<std::uint8_t>(a[1]);
            wait(chip.clock * 3.3e-3);   // a byte takes this long
            break;
        }
        case CLib::random: {
            s.random ^= s.random << 13, s.random ^= s.random >> 17, s.random ^= s.random << 5;
            r = a[1] > a[0] ? a[0] + static_cast<std::int64_t>(s.random % static_cast<std::uint64_t>(a[1] - a[0])) : a[0];
            cycles(chip.div * 2);
            break;
        }
        case CLib::randomSeed: s.random = a[0] != 0 ? static_cast<std::uint32_t>(a[0]) : 1; break;
        case CLib::map:
            if (a[2] == a[1]) return fail("map() was given an empty range");
            r = cCut((a[0] - a[1]) * (a[4] - a[3]) / (a[2] - a[1]) + a[3], CType::I32);
            cycles(chip.div * 2);
            break;
        case CLib::isqrt: r = static_cast<std::int64_t>(std::sqrt(static_cast<double>(a[0]))), cycles(chip.div * 2); break;
        case CLib::sin: f1(std::sin(x)); break;
        case CLib::cos: f1(std::cos(x)); break;
        case CLib::tan: f1(std::tan(x)); break;
        case CLib::asin: f1(std::asin(x)); break;
        case CLib::acos: f1(std::acos(x)); break;
        case CLib::atan: f1(std::atan(x)); break;
        case CLib::atan2: f1(std::atan2(x, y)); break;
        case CLib::sinh: f1(std::sinh(x)); break;
        case CLib::cosh: f1(std::cosh(x)); break;
        case CLib::tanh: f1(std::tanh(x)); break;
        case CLib::exp: f1(std::exp(x)); break;
        case CLib::log: f1(std::log(x)); break;
        case CLib::log10: f1(std::log10(x)); break;
        case CLib::log2: f1(std::log2(x)); break;
        case CLib::pow: f1(std::pow(x, y)); break;
        case CLib::sqrt: f1(std::sqrt(x)); break;
        case CLib::fabs: f1(std::fabs(x)); break;
        case CLib::floor: f1(std::floor(x)); break;
        case CLib::ceil: f1(std::ceil(x)); break;
        case CLib::round: f1(std::round(x)); break;
        case CLib::trunc: f1(std::trunc(x)); break;
        case CLib::fmod: f1(std::fmod(x, y)); break;
        case CLib::isdigit: r = a[0] >= '0' && a[0] <= '9'; break;
        case CLib::isalpha: r = (a[0] >= 'a' && a[0] <= 'z') || (a[0] >= 'A' && a[0] <= 'Z'); break;
        case CLib::isalnum: r = (a[0] >= 'a' && a[0] <= 'z') || (a[0] >= 'A' && a[0] <= 'Z') || (a[0] >= '0' && a[0] <= '9'); break;
        case CLib::isspace: r = a[0] == ' ' || (a[0] >= 9 && a[0] <= 13); break;
        case CLib::isupper: r = a[0] >= 'A' && a[0] <= 'Z'; break;
        case CLib::islower: r = a[0] >= 'a' && a[0] <= 'z'; break;
        case CLib::toupper: r = a[0] >= 'a' && a[0] <= 'z' ? a[0] - 32 : a[0]; break;
        case CLib::tolower: r = a[0] >= 'A' && a[0] <= 'Z' ? a[0] + 32 : a[0]; break;
        default: r = f >= CLib::textOf ? strings(f, count, a) : f >= CLib::printf ? serial(f, count, a) : texts(f, a, r); break;
    }
    top -= count;
    if (result == 'v') return;
    if (result != 'f') stack[top] = r;
    ++top;
}

}  // namespace ohm::sim
