// src/core/sim_c_work.cpp - the memory, the calls and the port registers of a running C program (sim_c_work.h).
#include "sim_c_work.h"

#include <algorithm>

namespace ohm::sim {

void CWork::fail(const std::string& why) {
    if (s.halted) return;
    s.halted = stop = true;
    s.error = why;
    s.errorLine = s.pc > 0 && s.pc <= static_cast<int>(code.lines.size()) ? code.lines[static_cast<size_t>(s.pc - 1)] : 0;
}

std::uint8_t* CWork::memory(std::int64_t address, int size, bool write) {
    const std::int64_t r = address - kRam;
    if (r >= 0 && r + size <= static_cast<std::int64_t>(s.ram.size())) return s.ram.data() + r;
    if (const std::int64_t h = address - kHeap(chip); h >= 0 && !s.heap.empty() && h < kHeap(chip)) {   // a text of String
        auto it = s.heap.upper_bound(address);
        if (it != s.heap.begin() && address + size <= (--it)->first + static_cast<std::int64_t>(it->second->size()) + 1) {
            if (!write) return reinterpret_cast<std::uint8_t*>(const_cast<char*>(it->second->c_str())) + (address - it->first);
            fail("it writes into a String; change it with its own functions");
            return nullptr;
        }
    }
    const std::int64_t f = address - kFlash(chip);
    if (f >= 0 && f + size <= static_cast<std::int64_t>(code.fixed.size())) {
        if (!write) return const_cast<std::uint8_t*>(code.fixed.data()) + f;
        fail("it writes to a constant");
        return nullptr;
    }
    fail(address >= 0 && address < 16 ? "it uses a pointer that points nowhere (NULL)" : write ? "it writes outside its variables: look at the index of an array or a pointer" : "it reads outside its variables: look at the index of an array or a pointer");
    return nullptr;
}

std::int64_t CWork::load(CType t, const std::uint8_t* p) const {
    if (t == CType::F32) {
        float f = 0;
        std::memcpy(&f, p, 4);
        return bits(static_cast<double>(f));
    }
    std::int64_t v = 0;
    std::memcpy(&v, p, static_cast<size_t>(cSize(t)));
    return cCut(v, t);
}

void CWork::store(CType t, std::uint8_t* p, std::int64_t v) const {
    if (t == CType::F32) {
        const float f = static_cast<float>(real(v));
        std::memcpy(p, &f, 4);
    } else {
        std::memcpy(p, &v, static_cast<size_t>(cSize(t)));
    }
}

void CWork::call(int function, bool interrupt) {
    const CFunction& f = code.functions[static_cast<size_t>(function)];
    const int from = s.frames.empty() ? static_cast<int>(code.data.size()) : s.fp;
    const int now = from + (s.frames.empty() ? 0 : s.frames.back().fp);
    if (now + f.frame + 4 * static_cast<int>(s.frames.size()) > chip.ram || s.frames.size() > 2000 || top > kDeep - 200)
        return fail("its RAM is used up: too many calls inside calls, or too large arrays");
    CState::Frame k;
    k.back = s.pc, k.fp = f.frame, k.interrupt = interrupt;
    if (interrupt) k.sleep = s.sleep, s.sleep = 0;
    s.frames.push_back(k);
    s.fp = now;
    if (static_cast<int>(s.ram.size()) < now + f.frame) s.ram.resize(static_cast<size_t>(now + f.frame), 0);
    for (size_t a = f.params.size(); a-- > 0;) store(f.params[a].second, s.ram.data() + now + f.params[a].first, stack[--top]);
    s.pc = f.at;
}

void CWork::back() {
    if (s.frames.empty()) return fail("it returned from nowhere");
    const CState::Frame k = s.frames.back();
    s.frames.pop_back();
    s.pc = k.back;
    s.fp -= s.frames.empty() ? 0 : s.frames.back().fp;
    if (k.interrupt) s.sleep = k.sleep, s.interrupts = true, s.cycles += static_cast<std::int64_t>(chip.call), stop = true;
}

namespace {

using Does = CChip::Register::Does;

unsigned widthOf(Does d) { return d == Does::Mode4 ? 4 : d == Does::Mode2 || d == Does::Pull2 ? 2 : 1; }

/// The pin's mode that these bits of a register with several for each pin ask for.
std::uint8_t modeOf(Does d, std::uint32_t is, const CState::Pin& p) {
    if (d == Does::Mode2) return is == 1 || is == 2 ? 1 : p.mode == 2 || p.mode == 3 ? p.mode : 0;
    if (d == Does::Pull2) return p.mode == 1 || p.mode == 4 ? p.mode : static_cast<std::uint8_t>(is == 1 ? 2 : is == 2 ? 3 : 0);
    if ((is & 3) != 0) return (is & 4) != 0 ? 4 : 1;
    return (is & 12) == 8 ? (p.latch ? 2 : 3) : 0;
}

/// Bits that ask for the pin's mode.
std::uint32_t bitsOf(Does d, const CState::Pin& p) {
    const bool out = p.mode == 1 || p.mode == 4;
    if (d == Does::Mode2) return out ? 1 : 0;
    if (d == Does::Pull2) return p.mode == 2 ? 1 : p.mode == 3 ? 2 : 0;
    return out ? (p.mode == 4 ? 7 : 3) : p.mode == 0 ? 4 : 8;
}

}  // namespace

std::uint32_t CWork::readRegister(int r, bool latch) const {
    const CChip::Register& g = chip.registers[static_cast<size_t>(r)];
    if (g.of >= 0) return (readRegister(g.of, latch) >> g.bit) & 1;
    if (g.does == CChip::Register::Does::Plain) return s.plain[static_cast<size_t>(r)];
    std::uint32_t v = 0;
    const unsigned width = widthOf(g.does);
    for (size_t k = 0; width > 1 && k < g.pins.size(); ++k) {   // the bits as they were written, unless pinMode() has changed the pin
        const CState::Pin* const p = g.pins[k] < 0 ? nullptr : &s.pins[static_cast<size_t>(g.pins[k])];
        const std::uint32_t is = (s.plain[static_cast<size_t>(r)] >> (width * k)) & ((1u << width) - 1);
        const std::uint32_t now = p == nullptr || modeOf(g.does, is, *p) == p->mode ? is : bitsOf(g.does, *p);
        v |= now << (width * k);
    }
    if (width > 1) return v;
    for (size_t k = 0; k < g.pins.size(); ++k) {
        if (g.pins[k] < 0) continue;
        const CState::Pin& p = s.pins[static_cast<size_t>(g.pins[k])];
        bool on = false;
        switch (g.does) {
            case Does::In: on = latch ? p.latch : pins.level(g.pins[k]); break;
            case Does::DirSet: case Does::DirClear: case Does::Dir: on = p.mode == 1 || p.mode == 4; break;
            case Does::DirInv: on = !(p.mode == 1 || p.mode == 4); break;
            case Does::PullUp: on = p.mode == 2; break;
            case Does::Pull: on = p.mode == 2 || p.mode == 3; break;
            default: on = p.latch; break;
        }
        if (on) v |= 1u << k;
    }
    return v;
}

void CWork::writeRegister(int r, std::uint32_t v) {
    const CChip::Register& g = chip.registers[static_cast<size_t>(r)];
    if (g.of >= 0) {
        const std::uint32_t mask = 1u << g.bit;
        const CChip::Register& whole = chip.registers[static_cast<size_t>(g.of)];
        const bool latch = whole.does == Does::In;   // writing PORTB on a PIC writes its latch
        std::uint32_t old = latch ? 0 : readRegister(g.of);
        if (latch)
            for (size_t k = 0; k < whole.pins.size(); ++k)
                if (whole.pins[k] >= 0 && s.pins[static_cast<size_t>(whole.pins[k])].latch) old |= 1u << k;
        writeRegister(g.of, (v & 1) != 0 ? old | mask : old & ~mask);
        return;
    }
    if (g.does == Does::Plain) {
        s.plain[static_cast<size_t>(r)] = v;
        return;
    }
    const unsigned width = widthOf(g.does);
    if (width > 1) s.plain[static_cast<size_t>(r)] = v;
    for (size_t k = 0; k < g.pins.size(); ++k) {
        if (g.pins[k] < 0) continue;
        CState::Pin& p = s.pins[static_cast<size_t>(g.pins[k])];
        const bool on = ((v >> k) & 1) != 0;
        switch (g.does) {
            case Does::Out:
                p.latch = on;
                if (chip.latchTurns && (p.mode == 2 || p.mode == 3)) p.mode = on ? 2 : 3;
                break;
            case Does::SetClear:
                p.latch = on || (p.latch && ((v >> (k + g.pins.size())) & 1) == 0);
                if (chip.latchTurns && (p.mode == 2 || p.mode == 3)) p.mode = p.latch ? 2 : 3;
                break;
            case Does::Pull: p.mode = p.mode == 1 ? 1 : !on ? 0 : p.latch ? 2 : 3; break;
            case Does::Mode2: case Does::Pull2: case Does::Mode4: p.mode = modeOf(g.does, (v >> (width * k)) & ((1u << width) - 1), p); break;
            case Does::In:
                if (chip.latchPulls) p.latch = on ? !p.latch : p.latch;   // an AVR: a 1 written to PINB toggles
                else p.latch = on;
                break;
            case Does::DirSet: p.mode = on ? 1 : p.mode; break;
            case Does::DirClear: p.mode = on && p.mode == 1 ? 0 : p.mode; break;
            case Does::Dir: p.mode = on ? 1 : p.mode == 1 ? 0 : p.mode; break;
            case Does::DirInv: p.mode = !on ? 1 : p.mode == 1 ? 0 : p.mode; break;
            case Does::Set: p.latch = on || p.latch; break;
            case Does::Clear: p.latch = !on && p.latch; break;
            case Does::Toggle: p.latch = on != p.latch; break;
            case Does::PullUp: p.mode = p.mode == 1 ? 1 : on ? 2 : 0; break;
            case Does::Plain: break;
        }
    }
    pinsMoved = stop = true;
}

}  // namespace ohm::sim
