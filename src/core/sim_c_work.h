// src/core/sim_c_work.h - one slice of a program's run: what the steps (sim_c_run.cpp) and the library's functions
// (sim_c_built.cpp) share.
#pragma once
#include <bit>
#include <cstring>
#include "sim_c_run.h"

namespace ohm::sim {

int cSize(CType t);                      // sim_c_types.cpp
std::int64_t cCut(std::int64_t v, CType t);

struct CWork {
    static constexpr int kDeep = 1000;   ///< the most values on the stack

    const CMachine& m;
    const CChip& chip;
    const CCode& code;
    CState& s;
    const CPins& pins;
    std::int64_t stack[kDeep + 40];
    int top = 0;                         ///< how many values are on it
    bool pinsMoved = false, stop = false;   ///< stop: the slice ends after this step

    CWork(const CMachine& machine, CState& state, const CPins& p) : m(machine), chip(machine.chip()), code(*machine.code()), s(state), pins(p) {}

    static double real(std::int64_t v) { return std::bit_cast<double>(v); }
    static std::int64_t bits(double v) { return std::bit_cast<std::int64_t>(v); }

    void fail(const std::string& why);
    /// The bytes at an address, or null after fail().
    std::uint8_t* memory(std::int64_t address, int size, bool write);
    std::int64_t load(CType t, const std::uint8_t* p) const;
    void store(CType t, std::uint8_t* p, std::int64_t v) const;
    std::string text(std::int64_t address);

    void call(int function, bool interrupt);
    void back();
    /// `latch`: what an 8051 reads to change a port, not its pins.
    std::uint32_t readRegister(int r, bool latch = false) const;
    void writeRegister(int r, std::uint32_t v);
    void built(CLib f, int count);
    std::int64_t texts(CLib f, std::int64_t* a, std::int64_t r);
    std::int64_t serial(CLib f, int count, std::int64_t* a);

    void wait(double cycles);
    int pin(std::int64_t number, bool analog = false);
    void send(const std::string& bytes);
    std::int64_t keep(const std::string& text);   ///< a text of String on the heap: its address
    void tidy();
    std::int64_t strings(CLib f, int count, std::int64_t* a);
};
std::string cShown(std::int64_t v, char kind, bool asked, std::int64_t how);   // sim_c_heap.cpp

}  // namespace ohm::sim
