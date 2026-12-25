// src/core/sim_c_chip.cpp - readChip (sim_c.h): what lib/Microcontrollers.lib says about a chip.  A line each:
//   chip ATmega328P AVR                     its name and family
//   core int=2 pointer=2 double=4 word=1    the sizes of types and of what it works on at once, in bytes, and the cycles of
//        op= mem= branch= call= mul= div= fadd= fmul= fdiv= io= digital=    its operations (one word; digital: digitalWrite)
//   clock 16meg most=20meg    memory ram=2048 flash=32768    supply least=1.8 most=5.5 current=9m at=5   (what it draws itself)
//   adc bits=10 time=104u ref=3.3 channels  (ref: its own reference; channels: analogRead(2) is channel 2, not pin 2)
//   pwm bits=8 freq=490    serial tx=PD1 rx=PD0
//   pins rout=25 pullup=35k low=0.3 high=0.6 latchpulls latchturns weakhigh
//   pin PB5 number=13 adc=0 pwm opendrain input reset resethigh   every pin that is not a supply, in the U line's order
//   port PORTB out PB0 PB1 - PB3            a register (out dir dirinv dirset dirclear in set clear toggle pullup setclear pull mode2 pull2
//                                           mode4, see CChip::Register), its lowest bit first
//   bits LATBbits.LATB LATB                 names for the bits of a register: LATBbits.LATB0 ...
//   keep OSCCON 1                           a register that only keeps what is written, and its bytes
//   define LED_BUILTIN 13
//   header #define gpio_put(p, v) digitalWrite(p, v)     a line of C that every program for it begins with
#include "sim_c.h"

#include <algorithm>
#include <sstream>
#include "circuit.h"

namespace ohm::sim {

int CChip::pinOf(const std::string& pinName) const {
    for (size_t k = 0; k < pins.size(); ++k)
        if (pins[k].name == pinName) return static_cast<int>(k);
    return -1;
}

int CChip::pinOf(int number) const {
    for (size_t k = 0; k < pins.size(); ++k)
        if (pins[k].number == number && number >= 0) return static_cast<int>(k);
    return -1;
}

CChip readChip(const std::string& text) {
    CChip c;
    std::istringstream in(text);
    std::string line;
    std::vector<std::vector<std::string>> late;
    const auto fail = [&](const std::string& why) { throw CircuitError("the chip " + c.name + ": " + why + " in \"" + line + "\""); };
    while (std::getline(in, line)) {
        std::istringstream words(line);
        std::vector<std::string> w;
        for (std::string k; words >> k;) w.push_back(k);
        if (w.empty() || w[0][0] == '*') continue;
        std::vector<std::string> flags;
        std::map<std::string, std::string> set;
        for (size_t k = 1; k < w.size(); ++k) {
            const size_t eq = w[k].find('=');
            if (eq == std::string::npos) flags.push_back(w[k]);
            else set[w[k].substr(0, eq)] = w[k].substr(eq + 1);
        }
        const auto flag = [&](const char* name) { return std::find(flags.begin(), flags.end(), name) != flags.end(); };
        const auto number = [&](const char* name, auto& to) {
            const auto it = set.find(name);
            double v = 0;
            if (it == set.end()) return;
            if (!parseValue(it->second, v)) fail(it->second + " is no number");
            to = static_cast<std::remove_reference_t<decltype(to)>>(v);
        };
        const std::string& what = w[0];
        if (what == "chip") {
            if (w.size() < 3) fail("a name and a family are missing");
            c.name = w[1], c.family = w[2];
        } else if (what == "core") {
            number("int", c.intSize), number("pointer", c.pointerSize), number("double", c.doubleSize), number("word", c.word);
            number("op", c.op), number("mem", c.mem), number("branch", c.branch), number("call", c.call), number("mul", c.mul), number("div", c.div);
            number("fadd", c.fadd), number("fmul", c.fmul), number("fdiv", c.fdiv), number("io", c.io), number("digital", c.digitalCycles);
        } else if (what == "clock") {
            if (flags.empty() || !parseValue(flags[0], c.clock) || !(c.clock > 0)) fail("the frequency is missing");
            c.clockMax = c.clock;
            number("most", c.clockMax);
        } else if (what == "memory") {
            number("ram", c.ram), number("flash", c.flash);
        } else if (what == "supply") {
            number("least", c.supplyMin), number("most", c.supplyMax);
            double amps = 5e-3, volts = 5;
            number("current", amps), number("at", volts);
            if (!(amps > 0) || !(volts > 0)) fail("a current and a voltage above 0 are needed");
            c.draws = amps / volts;
        } else if (what == "adc") {
            number("bits", c.adcBits), number("time", c.adcTime), number("ref", c.adcRef);
            c.adcChannelFirst = flag("channels");
        } else if (what == "pwm") {
            number("bits", c.pwmBits), number("freq", c.pwmFreq);
        } else if (what == "pins") {
            number("rout", c.rout), number("pullup", c.pullup), number("low", c.low), number("high", c.high);
            c.latchPulls = flag("latchpulls"), c.weakHigh = flag("weakhigh"), c.latchTurns = flag("latchturns");
        } else if (what == "pin") {
            if (flags.empty()) fail("the pin's name is missing");
            CChip::Pin p;
            p.name = flags[0];
            number("number", p.number), number("adc", p.adc);
            p.pwm = flag("pwm") || set.count("pwm") != 0, number("pwm", p.pwmFreq), p.openDrain = flag("opendrain"), p.inputOnly = flag("input"), p.resetHigh = flag("resethigh"), p.reset = flag("reset") || p.resetHigh;
            c.pins.push_back(p);
        } else if (what == "define") {
            if (w.size() < 2) fail("the name is missing");
            std::string v;
            for (size_t k = 2; k < w.size(); ++k) v += (k > 2 ? " " : "") + w[k];
            c.defines.emplace_back(w[1], v);
        } else if (what == "header") {
            c.header += line.substr(line.find("header") + 7) + "\n";
        } else if (what == "port" || what == "bits" || what == "keep" || what == "serial") {
            late.push_back(w);
        } else {
            fail("the word " + what + " is not known");
        }
    }
    using Does = CChip::Register::Does;
    static const std::map<std::string, Does> does = { { "out", Does::Out }, { "dir", Does::Dir }, { "dirinv", Does::DirInv }, { "dirset", Does::DirSet }, { "dirclear", Does::DirClear }, { "in", Does::In }, { "set", Does::Set }, { "clear", Does::Clear }, { "toggle", Does::Toggle }, { "pullup", Does::PullUp }, { "setclear", Does::SetClear }, { "pull", Does::Pull }, { "mode2", Does::Mode2 }, { "pull2", Does::Pull2 }, { "mode4", Does::Mode4 } };
    const auto addRegister = [&](const std::string& name, const CChip::Register& r) {
        c.registerAt[name] = static_cast<int>(c.registers.size());
        c.registers.push_back(r);
    };
    for (const std::vector<std::string>& w : late) {
        line.clear();
        for (const std::string& k : w) line += k + " ";
        CChip::Register r;
        if (w[0] == "serial") {
            for (size_t k = 1; k < w.size(); ++k) (w[k].compare(0, 3, "tx=") == 0 ? c.tx : c.rx) = c.pinOf(w[k].substr(3));
        } else if (w.size() < 3) {
            fail("something is missing");
        } else if (w[0] == "keep") {
            r.size = std::clamp(std::atoi(w[2].c_str()), 1, 4);
            addRegister(w[1], r);
        } else if (w[0] == "bits") {
            const auto it = c.registerAt.find(w[2]);
            if (it == c.registerAt.end()) fail("there is no register " + w[2]);
            r.of = it->second;
            const int n = 8 * c.registers[static_cast<size_t>(r.of)].size;
            for (r.bit = 0; r.bit < n; ++r.bit) addRegister(w[1] + std::to_string(r.bit), r);
        } else {
            const auto it = does.find(w[2]);
            if (it == does.end()) fail("what the register does is missing");
            r.does = it->second;
            for (size_t k = 3; k < w.size(); ++k) {
                r.pins.push_back(w[k] == "-" ? -1 : c.pinOf(w[k]));
                if (w[k] != "-" && r.pins.back() < 0) fail("there is no pin " + w[k]);
            }
            const size_t bits = r.pins.size() * (r.does == Does::Mode4 ? 4 : r.does == Does::SetClear || r.does == Does::Mode2 || r.does == Does::Pull2 ? 2 : 1);
            r.size = c.intSize == 4 || bits > 16 ? 4 : bits > 8 ? 2 : 1;
            if (bits > 32) fail("a register has at most 32 bits");
            addRegister(w[1], r);
        }
    }
    if (c.name.empty() || c.pins.empty()) throw CircuitError("a chip's description needs its name and its pins");
    if ((c.intSize != 2 && c.intSize != 4) || (c.pointerSize != 2 && c.pointerSize != 4) || (c.doubleSize != 4 && c.doubleSize != 8) || (c.word != 1 && c.word != 2 && c.word != 4) || c.pins.size() > 63 || c.ram < 16 || c.ram > (c.pointerSize == 2 ? 0x7e00 : 16 << 20))
        throw CircuitError("the chip " + c.name + ": its sizes make no sense");
    return c;
}

}  // namespace ohm::sim
