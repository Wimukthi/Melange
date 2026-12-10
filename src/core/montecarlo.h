// src/core/montecarlo.h - parts within their tolerances: Monte Carlo runs from a seed, the statistics of their
// measurements, and the worst case at the tolerance ends.  The runs go through runPoints (step.h).  No Windows headers.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "step.h"

namespace ohm {

/// A parameter that varies within nominal * (1 +- rel): of one part (`part` set), or of every part of a type (`type`
/// set, `part` empty).  A part's own entry wins over its type's.  Uniform: anywhere in the band; Gauss: normal with
/// sigma = rel / 3 (the band is three sigma), not cut off.
struct Tolerance {
    std::string part, type, param = "value";
    double rel = 0.01;
    enum class Dist { Uniform, Gauss } dist = Dist::Uniform;
};

/// R 1 %, C 10 %, L 10 % of their values, uniform.
std::vector<Tolerance> defaultTolerances();

/// One parameter of one part that varies.
struct Varied {
    std::string part, param;
    double nominal = 0, rel = 0;
    Tolerance::Dist dist = Tolerance::Dist::Uniform;
};

/// The parameters of the circuit that the tolerances make vary, in the order of the parts, then of the tolerances.
/// Throws CircuitError for a tolerance of a part that does not exist, a parameter its type does not have, or a rel
/// that is not between 0 and 1.  Entries with rel 0 vary nothing and are left out.
std::vector<Varied> resolveTolerances(const Circuit& c, const std::vector<Tolerance>& tols);

/// The circuit of Monte Carlo run `run`: each varied parameter drawn from a generator seeded by (seed, run, its index),
/// so a run is the same whatever the other runs and the threads.  Run 0 is drawn like the others.
Circuit monteCarloCircuit(const Circuit& c, const std::vector<Varied>& v, uint64_t seed, int run);

/// `runs` Monte Carlo runs (at = { run index }), in order, on the pool (nullptr: one after the other).
std::vector<StepResult> runMonteCarlo(const Circuit& c, const Analysis& a, const std::vector<Tolerance>& tols, int runs,
                                      uint64_t seed, const std::vector<Measure>& measures, JobPool* pool, const RunControl& control = {});

/// The statistics of one measurement over the runs that gave it a value (sigma: the sample standard deviation, 0 for
/// one value).  `failed`: the runs without a value.
struct MeasureStats {
    std::string name;
    int count = 0, failed = 0;
    double mean = 0, sigma = 0, min = 0, max = 0;
};
std::vector<MeasureStats> measureStats(const std::vector<StepResult>& runs);

/// The lowest and highest value of a measurement at the tolerance ends, and the corner of each: +1 or -1 per varied
/// parameter (the order of resolveTolerances).
struct WorstRange {
    std::string name;
    double nominal = 0, low = 0, high = 0;
    std::vector<int> lowCorner, highCorner;
    std::string error;              ///< the measurement failed at the nominal values or at a corner that decides it
};
struct WorstCase {
    std::vector<Varied> varied;
    std::vector<WorstRange> ranges; ///< one per measurement of the analysis
    int runs = 0;                   ///< how many circuits were solved
    bool allCorners = false;        ///< true: every corner was run; false: the corners the sensitivities chose
};
/// With at most `allCornersUpTo` varied parameters every one of the 2^n corners is run; with more, the nominal
/// circuit, one run per parameter at its upper end (the sign of each measurement's change), and per measurement the
/// two corners those signs give (1 + n + 2m runs; exact when each measurement is monotonic in each parameter).
WorstCase runWorstCase(const Circuit& c, const Analysis& a, const std::vector<Tolerance>& tols, const std::vector<Measure>& measures,
                       JobPool* pool, const RunControl& control = {}, int allCornersUpTo = 10);

}  // namespace ohm
