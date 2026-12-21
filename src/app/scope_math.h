// src/app/scope_math.h - the scope's math traces (core ScopeMath): two shown curves combined point by point, or a formula
// of several, each a trace of its own (M1, M2 ...) that the later ones may use, and the spectra of traces.  No Windows
// headers: the menu is app_math.cpp, the settings page_math.cpp, the drawing render_math.cpp.
#pragma once
#include <string>
#include <utility>
#include <vector>

#include "../core/fourier.h"
#include "engine_channels.h"
#include "ui.h"

namespace ohm {

/// The curves the math reads: its a and b when they are there, else the first and the second curve (b the first when
/// there is only one).  -1 when there is no curve.
void mathInputs(const ScopeMath& m, const std::vector<Curve>& curves, int& a, int& b);

/// What the math shows, for its menu and its box: "P1 + P2", "P1 × P2", "FFT of P1", a formula's text; "" when off.
/// probes: the traces it can read (mathSources).
std::string mathLabel(const ScopeMath& m, const std::vector<std::string>& probes);

/// The unit of a + b and a - b (a's when both are the same, else ""), a × b (V², W, A²) and a ÷ b (Ω, S, "" for a ratio).
std::string mathUnit(ScopeMath::Op op, const std::string& unitA, const std::string& unitB);

/// The trace of an arithmetic op or a formula, named and scaled as m says: at each of a's points, b interpolated there; + and - keep the slices' extremes,
/// × and ÷ use their middles (÷ skips points where b is within a millionth of its largest value of 0).  Measured and
/// scaled as the probes' curves are.  A formula reads the middles, and keeps the extremes when it only adds and scales.
/// False when off, FFT, or without curves: chan is set all the same, its problem saying what a formula lacks.
bool mathCurve(const ScopeMath& m, const std::vector<Curve>& curves, const std::vector<Channel>& chans, double perDiv,
               Curve& out, Channel& chan);

/// The FFT of the shown curve a (its slices' middles over the screen of 10 divisions of perDiv seconds).
struct ScopeSpectrum {
    int source = -1;                ///< the curve
    Spectrum s;
    std::vector<double> db;         ///< each bin as dBV RMS (dBA for a current), floored at -200
    int peak = -1;                  ///< the strongest bin above DC
    double top = 0;                 ///< the top line's dB: the peak rounded up to 20 dB; the pane shows 5 x 20 dB below it
};
bool scopeSpectrum(const ScopeMath& m, const std::vector<Curve>& curves, double perDiv, ScopeSpectrum& out);

/// Everything the scope draws in time: the probes' curves, then a curve for each math trace (without points when it cannot
/// be computed), so that the colours stay; with each one's channel and scale.  A marker being dragged shows its new place.
struct ScopeTraces {
    std::vector<Curve> curves;
    std::vector<Channel> chans;
    std::vector<TraceView> views;
};
ScopeTraces scopeTraces(const UiState& s, const Schematic& whole, const std::vector<Curve>& probed, double perDiv);
/// The seconds per division on the screen: the time base, or a paused scope's window.
double shownPerDiv(const UiState& s, const Engine& g);
/// The math trace or spectrum of that name, nullptr without one.
const ScopeMath* mathNamed(const UiState& s, const std::string& name);
/// A probe's channel, or a math trace's scale and place as one.
Channel scopeChannel(const UiState& s, const Schematic& whole, const std::string& id);
/// The probes, then the math traces (not the spectra): what can be measured, copied, put across ...
std::vector<std::string> traceIds(const UiState& s, const std::vector<std::string>& probes);
/// What this math can read: the probes and the maths before it; every trace for a spectrum or a name not there yet.
std::vector<std::string> mathSources(const UiState& s, const std::vector<std::string>& probes, const std::string& name);
/// Checks a formula against the traces it may read; "" or a sentence saying what is wrong.
std::string formulaProblem(const std::string& typed, const std::vector<std::string>& names);

/// XY mode's channels: x and y when they are there, else the first and the second curve (y the first when there is
/// only one); -1 without curves.
void xyInputs(const ScopeXY& xy, const std::vector<Curve>& curves, int& x, int& y);
/// The points XY mode draws: at each slice of the x curve, its middle and the y curve's (interpolated unless both share
/// the slices), in their order in time.
std::vector<std::pair<double, double>> xyPoints(const Curve& x, const Curve& y);

/// The references as curves after the `probed` ones (curves, chans and views grow): each x scaled from its time base to
/// perDiv, its channel marked ref, its scale its channel's present one when that is among the probed curves.
void appendRefs(const std::vector<ScopeRef>& refs, double perDiv, size_t probed, std::vector<Curve>& curves,
                std::vector<Channel>& chans, std::vector<TraceView>& views);
/// "Ref A (P1)"; the name itself when there is no such reference.
std::string refLabel(const std::vector<ScopeRef>& refs, const std::string& name);

/// The window's name for the menu and the pane: "Hann", "Flat top".
const char* windowName(int w);

}  // namespace ohm
