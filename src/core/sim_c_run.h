// src/core/sim_c_run.h - a microcontroller at work: the steps of a compiled program (sim_c.h) run cycle by cycle, with
// its pins, timers, interrupts, converter and serial port.  What changes with time is in CState, a plain copy, so that
// an analog step can be taken back.  Internal to the simulator core.
#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "sim_c.h"

namespace ohm::sim {

struct CState {
    struct Pin {
        enum Drive : std::uint8_t { Open, Push, PullUp, PullDown };
        std::uint8_t mode = 0;           ///< as pinMode() has them: input, output, with pull-up, with pull-down, open drain
        bool latch = false;
        std::uint8_t wave = 0;           ///< 1: PWM, 2: a tone
        std::int64_t from = 0, high = 0, period = 0, end = 0;   ///< of the wave, in cycles; end 0: goes on
        std::uint8_t irq = 0;            ///< the edge that interrupts: 0 none, 1 both, 2 falling, 3 rising, 4 low, 5 high
        int handler = 0;
        bool seen = false;               ///< the level at the last look
        Drive drive = Open;              ///< what it does to its net now ...
        bool level = false;              ///< ... at this level
    };
    struct Frame {
        int back = 0, fp = 0;
        std::int64_t sleep = 0;
        bool interrupt = false;
    };
    enum class Wait : std::uint8_t { None, PulseStart, PulseEnd, Sent };

    std::int64_t cycles = 0, born = 0;   ///< since t = 0; at the last reset
    std::int64_t sleep = 0;              ///< delay() until then
    int pc = 0, fp = 0;
    bool halted = false, interrupts = true;
    std::uint64_t pending = 0;           ///< pins whose edge came
    std::vector<std::int64_t> stack;
    std::vector<Frame> frames;
    std::vector<std::uint8_t> ram;       ///< from kRam: the variables, then the frames
    std::vector<Pin> pins;
    std::vector<std::uint32_t> plain;    ///< registers that only keep their value
    std::uint32_t random = 1;
    std::int64_t every = 0, everyNext = 0;
    int everyHandler = 0;
    bool everyDue = false;
    int adcBits = 0, pwmBits = 0;
    double pwmFreq = 0;
    Wait wait = Wait::None;
    int waitPin = 0;
    bool waitLevel = false;
    std::int64_t waitFrom = 0, waitEnd = 0;
    std::int64_t bit = 0;                ///< Serial: cycles of a bit, 0: not begun
    std::int64_t txFrom = 0, rxFrom = 0; ///< the start of the byte being sent, received; 0: none
    std::string tx, rx, got;             ///< to send (its first byte is on its way), received, the byte coming in as bits
    std::string said;                    ///< all that went out since the program's owner last took it
    std::map<std::int64_t, std::shared_ptr<const std::string>> heap;   ///< the texts of String by their addresses
    long heapBytes = 0;
    size_t heapMost = 64;                ///< with so many it is time to forget the old ones
    std::int64_t heapNext = 0;
    std::vector<std::uint8_t> eeprom;    ///< stays through a reset
    int errorLine = 0;
    std::string error;                   ///< why the program stopped
};

/// What a program sees of its pins.
struct CPins {
    virtual ~CPins() = default;
    virtual bool level(int pin) const = 0;
    virtual double share(int pin, std::int64_t cycle) const = 0;   ///< the voltage at it, a share of the supply
    virtual double supply(std::int64_t cycle) const = 0;           ///< volts
};

class CMachine {
public:
    CMachine(CChip chip, std::shared_ptr<const CCode> code) : chip_(std::move(chip)), code_(std::move(code)) {}
    const CChip& chip() const { return chip_; }
    const CCode* code() const { return code_.get(); }

    /// A reset at this cycle.
    void reset(CState& s, std::int64_t cycle) const;
    /// Runs until `until`, or a pin changes what it does to its net: true then, at s.cycles.
    bool run(CState& s, std::int64_t until, const CPins& pins) const;
    /// The first cycle after s.cycles at which something may happen without a change at a pin.
    std::int64_t next(const CState& s) const;

private:
    friend struct CWork;
    bool drives(CState& s) const;        ///< the pins' drive from their settings; true when one changed
    std::int64_t events(const CState& s) const;   ///< as next(), without the program itself
    void timers(CState& s, const CPins& pins) const;
    CChip chip_;
    std::shared_ptr<const CCode> code_;
};

/// printf's text from its values: numbers as they lie on the stack, `kinds` a letter for each (i u c f s).
std::string cFormat(const std::string& form, const std::int64_t* values, const std::string& kinds, int intSize, const std::string* texts);

}  // namespace ohm::sim
