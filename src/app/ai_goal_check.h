// src/app/ai_goal_check.h - what a goal is for Melange (ai_goal.h): lines such as "CHECK P2 cutoff = 2k within 5%", read
// from an AI's answer, and measuring them on a circuit: by the live simulation until it has settled, by its first screen after
// switching on, or by an AC analysis.  No Windows headers, no App: goalMeasure runs on a worker thread.
//
//   CHECK [first] PROBE WHAT [at FREQUENCY] [from SOURCE] = | < | > VALUE [within 5% | within 0.1]
// PROBE: a probe, V(net) or I(part).  WHAT: goalKinds().  first: the first screen after switching on.
#pragma once
#include <atomic>
#include <limits>
#include <string>
#include <vector>

#include "../core/schematic.h"
#include "engine_measure.h"

namespace ohm {

struct GoalKind {
    enum class By { Level, Wave, First, Ac };   ///< Level: any screen shows it; Wave: whole cycles of the right length do
    const char* key;                            ///< "frequency"; the measurement's name in engine_measure.h is `scope`
    const char* scope;
    const char* label;                          ///< for people: "frequency"
    By by;
    MeasureUnit unit;                           ///< Count: a plain number (a gain)
    const char* also;                           ///< other words for it, without blanks: "freq hz"
};
const std::vector<GoalKind>& goalKinds();

struct GoalCheck {
    std::string probe;                          ///< "P1", "V(out)", "I(R1)"
    const GoalKind* kind = nullptr;
    std::string source;                         ///< Ac: the input, "" for the drawing's signal source
    double at = 0;                              ///< gain and phase: the frequency, 0 for the source's own
    bool first = false;
    bool amps = false;                          ///< the probe shows a current (goalFits)
    bool db = false;                            ///< its number is in dB
    char op = '=';                              ///< '=' '<' '>'
    double target = 0, within = 0;              ///< within: how far off is still good, in the target's unit
};
/// The CHECK lines of an answer, at most kMostChecks; what is wrong with a line is a sentence in `wrong`.
inline constexpr size_t kMostChecks = 6;
std::vector<GoalCheck> goalChecks(const std::string& answer, std::vector<std::string>& wrong);
/// Does the circuit have what it names?  "" when it does; fills in amps, the source and the frequency.
std::string goalFits(GoalCheck& c, const Schematic& s);
std::string goalName(const GoalCheck& c);                       ///< "P1 gain at 1 kHz"
std::string goalWant(const GoalCheck& c);                       ///< "2 kHz +/-5 %", "at most 50 mV"
std::string goalNumber(const GoalCheck& c, double v);           ///< "1.98 kHz"

struct GoalReading {
    double value = std::numeric_limits<double>::quiet_NaN();
    std::string error;                          ///< why there is no value
    std::string note;                           ///< what a person should know beside it
    bool reached = false;
    double miss = 1000;                         ///< 0: exactly; up to 1: reached
};
struct GoalRun {
    std::string error;                          ///< the circuit does not run
    std::vector<GoalReading> readings;          ///< one for each check
    double perDiv = 0, dt = 0;                  ///< the time base that shows it, 0: the drawing's own will do
    bool all() const;                           ///< every check is reached
    int count() const;
    double miss() const;                        ///< less is better, also between runs that reach nothing
};
/// Fills in reached and miss of a reading that has its value.
void goalJudge(const GoalCheck& c, GoalReading& r);
/// Measures them all, for at most about `wall` seconds of computing.  Throws Cancelled.
GoalRun goalMeasure(const Schematic& s, const std::vector<GoalCheck>& checks, const std::atomic<bool>* cancel, double wall = 10);
/// The part of it that an AC analysis does (ai_goal_ac.cpp).
void goalMeasureAc(const Schematic& s, const std::vector<GoalCheck>& checks, GoalRun& run, const std::atomic<bool>* cancel);

/// The steps 1-2-5 a time base has: the smallest that is at least v.
double goalTimeBase(double v);
/// The nearest standard value of a series of 12 or 24 a decade; `other`: the next one on the value's other side.
double nearestStandard(double v, int series, double* other = nullptr);

}  // namespace ohm
