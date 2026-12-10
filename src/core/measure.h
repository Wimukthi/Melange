// src/core/measure.h - measurements of an analysis result, as ngspice's .meas: a value found at a point, the point
// where a signal crosses a value, the time between two such points, and the maximum, minimum, peak-to-peak, average,
// RMS and integral over a range.  No Windows headers.
//
//   .meas tran NAME FIND SIG AT=X                     the value of SIG at X
//   .meas tran NAME FIND SIG WHEN COND                the value of SIG where COND happens
//   .meas tran NAME WHEN COND                         the X where COND happens
//   .meas tran NAME DERIV SIG AT=X | WHEN COND        d SIG / dX there
//   .meas tran NAME TRIG COND|AT=X TARG COND|AT=X     the X of TARG less the X of TRIG
//   .meas tran NAME MAX|MIN|PP|AVG|RMS|INTEG|MAX_AT|MIN_AT SIG [FROM=X] [TO=X]
//   .meas tran NAME PARAM='EXPR'                      an expression of numbers and the measurements before it
// COND:  SIG=VALUE or SIG=SIG, then VAL=VALUE when the "=VALUE" is left out (TRIG v(a) VAL=0.5), and RISE=N FALL=N
//        CROSS=N (N a count from 1 or LAST; default CROSS=1) and TD=X (crossings before X are not counted).
// SIG:   v(n) v(n,m) i(part), and for AC results vdb vm vp (radians, as ngspice) vr vi of the same; v() of an AC result is vm.
// `ac` and `dc` measure the same way along the frequency and the swept value.
#pragma once
#include <string>
#include <vector>
#include "analysis.h"

namespace ohm {

struct MeasureSignal {
    enum class Fn { Plain, Db, Mag, Phase, Real, Imag } fn = Fn::Plain;
    bool current = false;           ///< i(a); otherwise v(a) or v(a,b)
    std::string a, b;               ///< node or part names, lower case; b "" when there is none
};

/// A point along x: AT=x, or the N-th crossing of a signal through a value or another signal.
struct MeasureEvent {
    bool at = false;
    double atX = 0;
    MeasureSignal sig, other;
    bool vsSignal = false;          ///< crosses `other`, not `val`
    double val = 0;
    enum class Dir { Cross, Rise, Fall } dir = Dir::Cross;
    int count = 1;                  ///< the N-th crossing in that direction, from 1
    bool last = false;              ///< the last one instead
    double td = 0;                  ///< crossings at x < td are not counted
    bool hasTd = false;
};

struct Measure {
    Analysis::Type analysis = Analysis::Type::Tran;
    std::string name;               ///< lower case
    std::string text;               ///< the line as it was written, for messages and for writing it out again
    enum class Kind { Find, When, Deriv, TrigTarg, Max, Min, Pp, Avg, Rms, Integ, MaxAt, MinAt, Param } kind = Kind::Find;
    MeasureSignal sig;              ///< Find Deriv and the range kinds
    MeasureEvent where;             ///< Find Deriv When: the point; TrigTarg: the trigger
    MeasureEvent targ;              ///< TrigTarg
    bool hasFrom = false, hasTo = false;
    double from = 0, to = 0;        ///< the range kinds; without them the whole result
    std::string expr;               ///< Param
};

/// One .meas line after ".meas ANALYSIS NAME": its words in lower case with "a = b" joined to "a=b".  Throws
/// CircuitError naming what is wrong.
Measure parseMeasure(Analysis::Type analysis, const std::string& name, const std::vector<std::string>& words, const std::string& text);

/// The value of a measurement on a result of its analysis; `earlier` are the measurements before it (PARAM uses them).
/// Throws CircuitError when there is no value: the signal is not in the result, the condition never happens, the
/// point or the range is outside the result.
struct MeasureResult {
    std::string name;
    double value = 0;
    std::string error;              ///< "" when it has a value
};
double measure(const Measure& m, const Dataset& d, const std::vector<MeasureResult>& earlier = {});

/// Every measurement of the dataset's analysis type, in order; one that has no value carries its error instead.
std::vector<MeasureResult> measureAll(const std::vector<Measure>& ms, const Dataset& d);

/// The signals a measurement reads, as run() names them ("V(out)", "I(v1)"), for Analysis::save.
std::vector<std::string> measureSignals(const Measure& m);

}  // namespace ohm
