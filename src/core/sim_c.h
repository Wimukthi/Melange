// src/core/sim_c.h - C for the microcontrollers: a compiler from C (and the C part of an Arduino sketch) to the steps of
// a small stack machine, each with the clock cycles the chip would need for it.  sim_c_run.h runs them.  Internal to
// the simulator core, but for compileC, which the editor uses for its marks.
//
// The language is C99 without bit fields, unions and variable-length arrays, and the C++ that sketches use: classes with
// constructors and one base, references, functions of one name, default values, enum class, auto, for (x : list), String.
// int, pointers and double have the sizes they have on the chip.  As in a sketch, a function may be used before it is
// declared, bool, true, byte and HIGH are known, and a program has setup() and loop(), or a main().
#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace ohm::sim {

/// Something wrong in a program: where (from 1) and what, a sentence for people.
struct CProblem {
    int line = 1, column = 1;
    std::string text;
    bool warning = false;
};

/// What the compiler has to know about a chip; read from its description (sim_c_chip.cpp).
struct CChip {
    struct Pin {
        std::string name;
        int number = -1;             ///< as pinMode() and the like name it
        int adc = -1;                ///< its analog input's channel, -1: none
        bool pwm = false;            ///< analogWrite() makes PWM on it ...
        double pwmFreq = 0;          ///< ... at this frequency, 0: the chip's usual one
        bool openDrain = false;      ///< it never drives high (an 8051's port 0, a PIC's RA4)
        bool inputOnly = false;
        bool reset = false;          ///< low holds the chip in reset; it has a pull-up ...
        bool resetHigh = false;      ///< ... or high does, and it has a pull-down
    };
    /// A port register: what its bits do to which pins (indices, -1: no pin), the lowest bit first.  SetClear: set by the
    /// low half, clear by the high one (an STM32's BSRR); Pull: on a pull, up or down as the pin's Out bit says (MSP430's
    /// REN); Mode2, Pull2: two bits for each pin (MODER, PUPDR); Mode4: four (CRL, CRH).
    struct Register {
        enum class Does { Out, Dir, DirInv, DirSet, DirClear, In, Set, Clear, Toggle, PullUp, SetClear, Pull, Mode2, Pull2, Mode4, Plain } does = Does::Plain;
        std::vector<int> pins;
        int size = 1;                ///< bytes
        int bit = -1;                ///< a name for one bit of register `of`
        int of = -1;
    };
    std::string name, family;
    int intSize = 2, pointerSize = 2, doubleSize = 4, word = 1;
    double clock = 16e6, clockMax = 20e6;
    long ram = 2048, flash = 32768;
    double supplyMin = 1.8, supplyMax = 5.5;
    double draws = 1e-3;             ///< its own supply current, as a conductance
    double op = 1, mem = 2, branch = 2, call = 8, mul = 2, div = 200, fadd = 110, fmul = 130, fdiv = 480, io = 1;   ///< cycles; op and mem for one word
    int digitalCycles = 56;          ///< of digitalWrite() and digitalRead()
    int adcBits = 10;
    double adcTime = 104e-6, adcRef = 0;             ///< adcRef: volts, 0: the supply
    bool adcChannelFirst = false;    ///< analogRead(2) is channel 2 rather than pin 2
    int pwmBits = 8;
    double pwmFreq = 490;
    double rout = 25, pullup = 35e3, low = 0.3, high = 0.6;   ///< low, high: the input thresholds, shares of the supply
    int tx = -1, rx = -1;            ///< the pins of Serial
    bool weakHigh = false;           ///< an 8051: a high pin is only pulled up, so it is an input too; all are high at the start
    bool latchTurns = false;         ///< an input's pull is up or down as its output bit says (MSP430, STM32F1)
    bool latchPulls = false;         ///< an AVR: writing 1 to an input switches its pull-up on
    std::vector<Pin> pins;
    std::map<std::string, int> registerAt;           ///< name -> registers
    std::vector<Register> registers;
    std::vector<std::pair<std::string, std::string>> defines;
    std::string header;              ///< C lines that every program for it begins with

    int pinOf(const std::string& pinName) const;     ///< its index, -1
    int pinOf(int number) const;
};
/// Reads a chip's description, the text of its .code block (lib/Microcontrollers.lib explains it).  Throws CircuitError.
CChip readChip(const std::string& text);

/// The steps of the stack machine.  Type: how a value lies in memory, or what an integer result is cut to.
enum class CType : std::uint8_t { I8, U8, I16, U16, I32, U32, I64, U64, F32, F64, Bool };
enum class COp : std::uint8_t {
    Const, Big, Lea, Load, Store, LoadLocal, StoreLocal, LoadGlobal, StoreGlobal, Step, Copy, Zero, Dup, Pop, Swap,
    Add, Sub, Mul, Div, Mod, And, Or, Xor, Shl, Shr, Neg, Inv, Not, Lt, Le, Eq, Ne,
    FAdd, FSub, FMul, FDiv, FNeg, FNot, FLt, FLe, FEq, FNe, ToFloat, ToFloatU, ToInt, Cut,
    Jump, IfNot, If, Call, CallAt, Return, Built, RegLoad, RegStore, Halt
};
struct CStep {
    COp op = COp::Halt;
    CType type = CType::I32;
    std::uint16_t cycles = 0;
    std::int32_t n = 0;
};
struct CFunction {
    std::string name;
    int at = -1;                     ///< its first step
    int frame = 0;                   ///< bytes of its parameters and variables
    std::vector<std::pair<int, CType>> params;   ///< where each one goes in the frame
    bool returns = false;
};
struct CCode {
    std::vector<CStep> steps;
    std::vector<int> lines;          ///< per step
    std::vector<std::int64_t> big;   ///< constants too wide for a step; a double's bits
    std::vector<CFunction> functions;
    std::vector<std::uint8_t> data;  ///< the variables at the start, from address kRam
    std::vector<std::uint8_t> fixed; ///< texts and constant tables, from address kFlash(chip)
    std::vector<std::string> kinds;  ///< per call of a function like printf: the kinds of its arguments (i, f, s, c)
    int start = 0;                   ///< the step a reset goes to
};
constexpr int kRam = 0x100;
inline int kHeap(const CChip& c) { return c.pointerSize == 2 ? 0x4000 : 0x4000000; }   ///< the texts of String, up to twice that
inline int kFlash(const CChip& c) { return c.pointerSize == 2 ? 0x8000 : 0x8000000; }

struct CResult {
    std::shared_ptr<const CCode> code;       ///< null when there is an error
    std::vector<CProblem> problems;
};
/// The libraries a program can #include, by their names ("Servo.h"); of "Arduino.h" every program gets what it uses.
/// Set once, before the first program is compiled.
void setCHeaders(std::map<std::string, std::string> headers);
const std::map<std::string, std::string>& cHeaders();
/// Compiles a program for a chip.  Never throws.
CResult compileC(const std::string& text, const CChip& chip);

/// A function of the library, for the compiler, the machine and the editor's help.
struct CLibrary {
    const char* name;
    const char* args;                ///< i int, l long, u unsigned long, f double, p pointer, s text, h function, * any more
    char result;                     ///< v none, i, l, u, f, p, b bool, S String
    const char* shape;               ///< "digitalWrite(pin, level)"
    const char* help;
};
enum class CLib : int {
    pinMode, digitalWrite, digitalRead, analogRead, analogWrite, analogReadResolution, analogWriteResolution, analogWriteFrequency,
    delay, delayMicroseconds, millis, micros, delayCycles, tone, noTone, pulseIn, shiftOut, shiftIn,
    attachInterrupt, detachInterrupt, interrupts, noInterrupts, everyMicros, pwmMicros, eepromRead, eepromWrite,
    random, randomSeed, map, isqrt,
    sin, cos, tan, asin, acos, atan, atan2, sinh, cosh, tanh, exp, log, log10, log2, pow, sqrt, fabs, floor, ceil, round, trunc, fmod,
    strlen, strcpy, strncpy, strcat, strcmp, strncmp, strchr, memcpy, memmove, memset, memcmp, atoi, atof,
    isdigit, isalpha, isalnum, isspace, isupper, islower, toupper, tolower,
    printf, sprintf, snprintf, puts, putchar, serialBegin, serialPrint, serialPrintln, serialWrite, serialAvailable, serialRead, serialPeek, serialFlush,
    textOf, textAdd, textCompare, textLength, textCharAt, textSetCharAt, textSubstring, textIndexOf, textLastIndexOf, textToInt, textToFloat, textSameLetters, textStarts, textEnds,
    textTrim, textUpper, textLower, textReplace, textRemove, textChars, textCopy,
    count
};
const CLibrary& cLibrary(CLib f);
/// The words of the language, and the names every program knows (HIGH, uint8_t), for the editor.
const std::vector<std::string>& cWords();
const std::vector<std::string>& cKnownNames();

}  // namespace ohm::sim
