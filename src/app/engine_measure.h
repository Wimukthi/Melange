// src/app/engine_measure.h - the scope's automatic measurements of a curve (as bench scopes make them) and their running
// statistics.  The kinds' keys are the file's (schematic.h measureKinds); here are their names, units and the math.
// No Windows headers.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "../core/schematic.h"
#include "engine.h"

namespace ohm {

/// What a measurement's number is: in the trace's unit (V or A), seconds, hertz, percent, degrees or a count.
enum class MeasureUnit { Value, Time, Freq, Percent, Degrees, Count };

struct MeasureInfo {
    const char* key;                ///< as in the file: "rise"
    const char* label;              ///< "Rise time"
    MeasureUnit unit;
    bool two;                       ///< of two channels: delay and phase
    const char* tip;                ///< how it is measured, one sentence
};
/// The ones of a single trace, for the menu and the settings page.
inline constexpr const char* kAmplitudeMeasures[] = {"max", "min", "pkpk", "top", "base", "amp", "mean", "cmean", "rms", "crms", "acrms"};
inline constexpr const char* kTimeMeasures[] = {"freq", "period", "pwidth", "nwidth", "duty", "nduty", "rise", "fall", "over", "pre", "edges"};
const std::vector<MeasureInfo>& measureInfos();
const MeasureInfo* measureInfo(const std::string& key);

/// The levels the edge measurements use: top and base (the flat tops and bottoms, from the histogram; max and min
/// when it has none, as with a sine), and the crossings of the middle with 10 % hysteresis, in seconds.
struct Levels {
    double min = 0, max = 0, top = 0, base = 0;
    std::vector<double> rising, falling;   ///< crossings of (top + base) / 2
};
/// `perDiv`: seconds per division of the curve's x.
Levels levelsOf(const Curve& c, double perDiv);

/// The value of one measurement of curve a (and b for delay and phase); NaN when the screen does not show it (no
/// edge, less than a cycle).
double measureValue(const std::string& key, const Curve& a, const Curve* b, double perDiv);

/// One measurement of the curves shown (found by their probes), `perDiv` seconds per division; NaN without its curve.
double measureNow(const ScopeMeasure& m, const std::vector<Curve>& curves, double perDiv);

/// The number as the scope writes it: "1.25 µs", "48.2 %", "90 °"; "--" for NaN.  `unit` "V" or "A" for Value.
std::string measureText(double v, MeasureUnit u, const char* unit);

/// Running statistics of one measurement since it was added or reset (Welford).
struct ScopeStats {
    double last = 0, mean = 0, m2 = 0, min = 0, max = 0;
    long long n = 0;
    bool valid = false;             ///< last is a number
    void add(double v);
    double sdev() const;
};

/// Simulates `screens` more screens, counting each one's measurements (screenshots).
std::vector<ScopeStats> sampleMeasures(Engine& g, const std::vector<ScopeMeasure>& m, int screens,
                                       const std::function<std::vector<Curve>(const std::vector<Curve>&)>& more = {});   ///< more: the curves with the math traces

}  // namespace ohm
