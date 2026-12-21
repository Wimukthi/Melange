// src/core/analysis.h - the analyses: operating point, DC sweep, AC sweep and transient, with one result type.
// FIXED CONTRACT: do not edit.  Platform-free; run() is synchronous and may be called from any thread, one circuit
// per call: nothing is shared between calls.
#pragma once
#include <atomic>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "circuit.h"

namespace ohm {

/// The points of a sweep.  Linear: `points` values from start to stop, both included (points >= 2, or 1 when start == stop).
/// Decade / Octave: `points` per decade / octave, from start upwards (start * ratio^k), while the value is at most
/// stop * (1 + 1e-9); start and stop > 0 and stop >= start.
struct Sweep {
    enum class Scale { Linear, Decade, Octave } scale = Scale::Linear;
    double start = 0, stop = 1;
    int points = 11;
};
/// The values of a sweep; throws CircuitError for a sweep that breaks the rules above or has more than 1,000,000 points.
std::vector<double> sweepValues(const Sweep& s);

/// An analysis repeated over values of one part, or of the temperature (runSchematic; run() itself does not look at it).
struct StepOver {
    std::string part;               ///< the part's id, or "temp" for the temperature; "": the analysis runs once
    std::string param;              ///< its parameter by name or label, "" for the main one; not used by "temp"
    enum class Values { List, Even, Ratio } values = Values::List;   ///< Even: the same distance apart; Ratio: the same factor
    std::string list;               ///< List: values apart by spaces, commas or semicolons ("1k 2.2k 4.7k")
    double from = 0, to = 0;        ///< Even, Ratio: both included.  All values are as the properties panel shows them (percent)
    int runs = 5;
    /// part "tolerance": instead of values, builds of the circuit with every part somewhere in its tolerance (sch_spread.cpp).
    /// Even, Bell: `builds` random ones (Monte Carlo), anywhere in the band or a normal distribution with the band at 3 sigma.
    /// Worst: the ends of the tolerances (worst case).
    enum class Pick { Even, Bell, Worst } pick = Pick::Even;
    int builds = 100, seed = 1;     ///< the same seed: the same builds
    double tolR = 1, tolC = 10, tolL = 10;   ///< percent of every R, C and L; in Real mode their real kind's tolerance goes first
    std::string own;                ///< parts with their own, in percent: "R1 0.1, Q1 beta 50"
};

struct Analysis {
    enum class Type { OP, DC, AC, Tran, Noise, TF, Sens } type = Type::OP;
    /// DC: the part and the parameter that are swept; any numeric parameter of any part ("V1" "offset", "R2" "value").
    std::string part, param = "offset";
    Sweep sweep;                    ///< DC: the parameter's values.  AC, Noise: the frequencies in Hz.
    std::string source;             ///< AC: the V or I that is the only excitation, amplitude 1, phase 0.  Noise, TF: the input
    /// Noise, TF: the output is v(output) - v(outputRef); outputRef "" is ground.  TF with outputCurrent: I(output), the
    /// current of that part.  AC with an output: two more signals, "Zin(SOURCE)", the impedance the source sees, and
    /// "Zout(output[,outputRef])", the impedance at that port with the source at rest (V shorted, I open), unit "Ohm".
    /// Sens: the output as for TF (a current output is a V source's); sensAc: over `sweep` from `source` instead of at DC.
    std::string output, outputRef;
    bool outputCurrent = false;
    bool sensAc = false;
    double tstop = 1e-3;            ///< Tran: the end time
    double tstep = 1e-6;            ///< Tran: the output step; one point is kept per step.  tstep > 0, tstop >= tstep, at most 10,000,000 steps
    /// Tran: the largest internal step, 0 = tstep.  The internal steps follow the truncation error, land on every output
    /// point and on every corner of a square or triangle source; tmax >= 0.
    double tmax = 0;
    bool uic = false;               ///< Tran: start from the parts' ic values (like Simulator) instead of the operating point
    bool gear = false;              ///< Tran: Gear-2 (BDF2) integration instead of trapezoidal (SPICE .options method=gear)
    /// Signals to keep, by name: "V(node)" and "I(part)".  Empty: every node voltage except ground, and the current
    /// of every part.  An unknown name is a CircuitError before anything is solved.
    std::vector<std::string> save;
    StepOver step;
};

/// One curve.  "V(out)" unit "V", "I(R1)" unit "A".  Currents follow the sign rules of ohm::Solution.
struct Signal {
    std::string name, unit;
    std::vector<double> re;         ///< one value per point of Dataset::x
    std::vector<double> im;         ///< AC only, same length as re; empty otherwise
};

struct SpreadBands;

struct Dataset {
    Analysis::Type type = Analysis::Type::OP;
    std::string xName, xUnit;       ///< OP: "" ""; DC: "V1.offset" with the parameter's unit; AC: "frequency" "Hz"; Tran: "time" "s"
    std::vector<double> x;          ///< OP: {0}; Tran: 0, tstep, 2 tstep ... up to tstop (round(tstop / tstep) steps)
    std::vector<Signal> signals;    ///< sorted by name
    /// Noise: "onoise_total" and "inoise_total", the noise integrated over the sweep (V or A RMS, as ngspice's).
    /// TF (x {0}, no signals): "transfer_function" (output over input at the operating point, small signal),
    /// "input_impedance" (seen by the source) and "output_impedance" (at a voltage output, the source at rest).
    /// Sens: one entry per numeric parameter of every part that is not 0 (and every source's DC value), "PART:PARAM",
    /// d output / d parameter in output units per parameter unit; with sensAc instead one complex signal of that name
    /// per frequency, the operating point held.
    std::vector<std::pair<std::string, double>> totals;
    const Signal* find(const std::string& name) const;              ///< nullptr when not kept
    /// A stepped analysis (Analysis::step): the run of every value, in the order they were asked for.  This dataset itself
    /// is then the run nearest the drawing's own value.  Every run that worked has the same x and signals.
    std::vector<Dataset> steps;
    std::string stepName, stepUnit; ///< of the whole: "C1", "Q1 beta", "Temperature"; "F"
    double stepValue = 0;           ///< of one run: its value, as the properties panel shows it
    std::string stepError;          ///< of one run: why it failed; it has no x and no signals then
    /// Builds within the tolerances: `steps` are the builds (stepValue 1, 2, ...) and this dataset the circuit as drawn.
    enum class Spread { None, Random, Corners } spread = Spread::None;
    std::string stepNote;           ///< of a worst-case build: which way each part went, "R1+ C1-"
    mutable std::shared_ptr<SpreadBands> bands;   ///< what the app worked out from the builds (viewer_spread.cpp)
    std::vector<double> samples;    ///< of a histogram: the values it counts
};

/// Cancelling and progress for a long run.  Both are optional.  The analysis looks at cancel at least every 10 ms
/// of work and then throws Cancelled; progress goes from 0 to 1.
struct RunControl {
    const std::atomic<bool>* cancel = nullptr;
    std::atomic<double>* progress = nullptr;
};
struct Cancelled : CircuitError { Cancelled() : CircuitError("The analysis was cancelled") {} };

/// Runs one analysis.  Throws CircuitError (or Cancelled) with a sentence for the user.
///   OP:   the operating point of solveDC.
///   DC:   one operating point per sweep value, each starting from the solution of the one before.
///   AC:   the small-signal sweep of solveAC; signals carry re and im.
///   Noise: at every frequency of the sweep, around the operating point: "onoise" the output noise density (V/sqrt(Hz)),
///         "inoise" it referred to the input (divided by the gain from the source: V or A /sqrt(Hz)), and
///         "onoise(PART)" each noisy part's share of the output; `save` is not used.  See SPEC.md.
///   Tran: from the operating point (or the ic values with uic) to tstop, with Simulator's devices and integration but
///         the step chosen by the truncation error (SPEC.md, "Simulator method").
Dataset run(const Circuit& c, const Analysis& a, const RunControl& control = {});

/// Gain in dB and phase in degrees (-180, 180] of point k of an AC signal.
double magnitudeDb(const Signal& s, size_t k);
double phaseDeg(const Signal& s, size_t k);

}  // namespace ohm
