// src/app/viewer_spread.h - what the builds of a Monte Carlo or worst-case run (Dataset::spread) say together: the band
// a curve lies in, the statistics of its figures (highest gain, -3 dB point, lowest, rms) and their histogram.
// Worked out once per run and kept with it (Dataset::bands); prepareSpread does the probes' on the run's own thread.
#pragma once
#include "viewer.h"

namespace ohm {

inline bool isSpread(const Dataset& d) { return d.spread != Dataset::Spread::None && !d.steps.empty(); }

/// Per point of x the lowest and highest value of a trace over the builds, and what 90 % of them lie between (random
/// ones, from 20).  Real signals, to be read and drawn with YPart::Value.  Phases follow the drawn circuit's across 180.
struct SpreadBand { Signal lo, hi, lo90, hi90; };
/// nullptr: not a run of builds, or it has no such signal.
const SpreadBand* bandOf(const Dataset& d, const std::string& signal, YPart part);

/// One figure of a signal, or one total, over the builds.
struct SpreadFigure {
    std::string signal, name, unit;     ///< "V(P1)" "-3 dB, upper" "Hz"; a total: "" "transfer_function"
    double drawn = 0;                   ///< of the circuit as drawn; NaN: it has none
    std::vector<double> values;         ///< of the builds that have it
    double lo = 0, hi = 0, mean = 0, sigma = 0;
    int atLo = 0, atHi = 0;             ///< the places in Dataset::steps of the lowest and the highest
};
/// Of a gain: the highest and the -3 dB points; of a spectrum: the strongest line; of a curve: lowest, highest, over time
/// rms; of a single point: its value.  "": the totals.
const std::vector<SpreadFigure>& figuresOf(const Dataset& d, const std::string& signal);

/// What a histogram can be made of: the figures of the shown signals (of a table: the probes'), the totals, and with
/// the cursors on the values at A and B.
std::vector<SpreadFigure> histogramChoices(const Viewer& v, const Dataset& d, const Schematic& doc);
/// "P1 -3 dB, upper".
std::string figureTitle(const SpreadFigure& f);
/// How many builds fall into each of 5 to 30 steps of equal width: a curve of that outline over the figure (signal
/// "Builds"), the values in Dataset::samples, the drawn circuit's in totals "drawn".  Throws CircuitError: no values.
Dataset histogramOf(const SpreadFigure& f);

/// Works out the probes' bands and figures now, so that the window need not.
void prepareSpread(const Dataset& d, const Schematic& doc);

}  // namespace ohm
