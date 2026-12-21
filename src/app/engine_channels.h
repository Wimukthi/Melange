// src/app/engine_channels.h - the scope's channels: each probe's settings (schematic.h probeSettingError) and how its curve is
// shown with them - volts per division, offset, coupling, invert.  Shared by the layout, the drawing, the mouse and the
// tests.  No Windows headers.
#pragma once
#include <string>
#include <vector>

#include "../core/schematic.h"
#include "engine.h"

namespace ohm {

enum class Coupling { DC, AC, Ground };

/// One probe's channel settings.
struct Channel {
    bool shown = true;
    double vdiv = 0;                ///< volts per division; 0: automatic
    double pos = 0;                 ///< the trace's offset, in divisions up
    Coupling coupling = Coupling::DC;
    bool invert = false;
    std::string of;                 ///< a current probe: the part whose current it shows (in amps); "" for its net's voltage
    std::string unit;               ///< the scope's math trace: its unit ("V²", "W", "" for a ratio); unused for a probe
    bool math = false;
    std::string problem;            ///< a math trace that cannot be computed: why
    bool ref = false;               ///< a reference trace (ui_parts.h ScopeRef) ...
    int refOf = -1;                 ///< ... drawn in a lighter shade of this curve index's colour
};
/// "A" for a current probe, else "V"; the math trace's own.
inline const char* unitOf(const Channel& c) { return c.math ? c.unit.c_str() : c.of.empty() ? "V" : "A"; }
/// The name a trace goes by: "P1", or "P2 I(R1)" for a current probe.
inline std::string traceName(const std::string& probe, const Channel& c) { return c.of.empty() ? probe : probe + " I(" + c.of + ")"; }

/// The settings kept in a probe part's comp.params.
Channel channelOf(const Part& probe);
/// The probe named as the engine names it ("P1", "X1.P2": a probe inside block X1's sheet) in the whole document, or
/// nullptr.
const Part* findProbe(const Schematic& whole, const std::string& id);
/// The channel of that probe; the default when there is none.
Channel channelFor(const Schematic& whole, const std::string& id);

/// The 1-2-5 step after (up > 0) or before v, from 1 nV to 1 MV per division.
double stepVdiv(double v, int up);

/// How one curve is drawn: y(v) in divisions up from the middle of the screen.
struct TraceView {
    double vpd = 1;                 ///< volts per division in use
    double centre = 0;              ///< the shown value at the middle line before the offset
    double pos = 0;
    double shift = 0;               ///< subtracted first: the mean with AC coupling
    double sign = 1;                ///< -1 inverted
    bool flat = false;              ///< ground coupling: a flat line at the trace's zero
    bool automatic = true;

    double shown(double v) const { return flat ? 0.0 : sign * (v - shift); }
    double y(double v) const { return (shown(v) - centre) / vpd + pos; }
    double zeroY() const { return -centre / vpd + pos; }     ///< where the trace's marker sits
    /// The voltage drawn at y divisions up (the shift when flat: every voltage is drawn there).
    double value(double yDiv) const { return flat ? shift : ((yDiv - pos) * vpd + centre) / sign + shift; }
};
TraceView traceView(const Curve& c, const Channel& ch);

/// The measurements as the channel shows them: inverted when it is, without the mean with AC coupling.
Measurement shownMeasurement(const Curve& c, const TraceView& v);

/// "2 V/div", "Auto 500 mV/div"; "AC", "GND" or "" for DC; for the channel bar and its tips.
std::string vdivText(const TraceView& v, const char* unit = "V");
std::string couplingText(Coupling c);

}  // namespace ohm
