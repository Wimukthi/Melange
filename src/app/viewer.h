// src/app/viewer.h - the waveform viewer of the Results tab without any drawing: which traces each pane shows,
// the axes and their ranges, zoom, pan, the cursors and their readings, and CSV of what is shown.
#pragma once
#include <string>
#include <vector>
#include "ui.h"

namespace ohm {

/// A linear or logarithmic axis from values to pixels.  p0 is where v0 is, p1 where v1 is (p1 < p0 for y).
struct Axis {
    double v0 = 0, v1 = 1;
    bool log = false;
    float p0 = 0, p1 = 1;
    float px(double v) const;
    double value(float p) const;
};

/// "dB", "phase", "mag", "re", "im"; "" for Value.
const char* partName(YPart p);
inline constexpr YPart kShownParts[5] = { YPart::Db, YPart::Phase, YPart::Mag, YPart::Re, YPart::Im };   ///< as lists offer them
/// The trace's name: "V(out)", or of a complex signal (`complex`: the signal's own im is not empty) "V(out) dB".
std::string traceName(const std::string& signal, YPart p, bool complex);
/// The unit of a trace: "dB", "\xC2\xB0" (degrees) or the signal's own.
std::string traceUnit(const Signal& s, YPart p);
/// Point k of a signal as the trace shows it.  A complex signal with Value shows its gain in dB.
/// The signal of a run a probe stands for: V(P1), or I(R1) for a current probe of R1; "" for another part.
std::string probeSignal(const Part& p);
/// AC: the frequencies either side of the highest gain where it is 3 dB lower, none where the sweep ends first.
std::vector<double> corners(const Dataset& d, const Signal& s);
double traceValue(const Signal& s, size_t k, YPart p);
/// The trace's value at x, straight between the two points around it (on a log x axis in log x).  NaN outside the data.
double valueAt(const Dataset& d, const Signal& s, YPart p, double x, bool logX);

/// The first and last index of the points of x (rising or falling) within [lo, hi], one more on each side so that
/// lines reach the edges.  k0 > k1: none.
void visibleRange(const std::vector<double>& x, double lo, double hi, size_t& k0, size_t& k1);
/// True when x grows by the same factor every point (a decade or octave sweep), all of it above 0.
bool logSpaced(const std::vector<double>& x);
/// True when the run is shown as a plot; false: as a table of values (OP, .tf, DC sensitivity) or not at all.
bool plotsRun(const SimRun* run);

/// The runs of a stepped analysis that worked, with their places in d.steps; of any other the dataset itself, place 0
/// (also of builds within the tolerances: viewer_spread.h has those).
struct RunAt { const Dataset* data; int place; };
std::vector<RunAt> runsOf(const Dataset& d);
/// The value of a run of a stepped analysis: "2.2 nF".
std::string stepText(const Dataset& whole, const Dataset& run);

/// Keeps the viewer in step with the shown run.  A new run of the analysis the viewer shows keeps the panes, the
/// zoom and the cursors when its signals are all still there; any other run starts again: the probes' voltages (or
/// the noise densities, or the first node voltages) in one pane, an AC run's gain and phase in two, the x axis
/// logarithmic for a decade or octave sweep.  Null: no run.
/// While the run is going (or when it failed) v.run is minus its id and the viewer shows nothing.
void syncViewer(Viewer& v, const SimRun* run, const Schematic& doc);
/// True when the viewer shows a plot.
inline bool viewerShown(const Viewer& v) { return v.run > 0 && !v.panes.empty(); }
/// The whole sweep and every pane's values fit.
void fitViewer(Viewer& v);

/// The x range shown (the data's ends when autoX) and a pane's y range (its values within the x range, with a
/// margin, when autoY).
void xRange(const Viewer& v, const Dataset& d, double& x0, double& x1);
void yRange(const Viewer& v, const Dataset& d, size_t pane, double& y0, double& y1);

/// Where the viewer's parts are inside the plot area: the panes, stacked (each
/// the rectangle of its traces, the labels outside), and on the right the cursor readings when the cursors are on.
struct ViewerGeom {
    Rc readout;
    std::vector<Rc> panes;
};
ViewerGeom viewerGeom(const Viewer& v, const Rc& plot);
/// The pane at a position (with its labels' margin), -1 for none.
int paneAt(const ViewerGeom& g, float x, float y);
Axis xAxis(const Viewer& v, const Dataset& d, const Rc& pane);
Axis yAxis(const Viewer& v, const Dataset& d, size_t pane, const Rc& r);

/// Zooming and panning.  `factor` < 1 zooms in, about the position given.
void zoomX(Viewer& v, const Dataset& d, const Rc& pane, float at, double factor);
void zoomY(Viewer& v, const Dataset& d, size_t pane, const Rc& r, float at, double factor);
/// Box zoom: the x range of the box, and the pane's y range too when the box is at least 6 pixels high.
void zoomBox(Viewer& v, const Dataset& d, size_t pane, const Rc& r, float x0, float y0, float x1, float y1);
/// The view `from` moved by (dx, dy) pixels: the x axis, and the y axis of the pane.
void panView(Viewer& v, const Viewer& from, const Dataset& d, size_t pane, const Rc& r, float dx, float dy);

/// Adds the signal to the active pane, or takes it out when it is there.  False when the pane is full.
bool toggleTrace(Viewer& v, const std::string& signal);
/// Turns the cursors on (at a third and two thirds of the x range) or off.
void setCursors(Viewer& v, const Dataset& d, bool on);

/// Is this trace hidden for now (its box's dot)?
inline bool hiddenTrace(const Viewer& v, const std::string& n) {
    for (const std::string& h : v.hidden)
        if (h == n) return true;
    return false;
}
/// The tools of the control row in order (widths in r); those that do not fit go into its More menu.
std::vector<Button> viewerTools(const UiState& s);

/// Adds the computed trace to the run's data as a signal named m.name (nothing when there is one).  A difference
/// keeps the unit and, for AC, is complex; an expression reads each v(x) as the signal V(x), i(x) as I(x) (any
/// case), complex ones as m.part, and `time` as x; it is real and has no unit.  Throws CircuitError.
void addMath(Dataset& d, const MathTrace& m);
/// The run's signal of a node of the schematic: a probe's V(P1) when one sits on it, else V(node); "" for none.
std::string voltageSignal(const Dataset& d, const Netlist& net, const std::string& node);
/// The run's signal of a part's current: I(part), else the first I(part...) of a part with several; "" for none.
std::string currentSignal(const Dataset& d, const std::string& part);

/// The spectrum (FFT) of a transient run as a run of its own (Analyze > Spectrum): each signal's, Hann window, over
/// the whole run, in dB of its unit ("dBV", at least 140 dB under
/// the strongest line), x the frequency from the first bin above DC, shown in decades.  Throws CircuitError.
Dataset transientSpectrum(const Dataset& t);

/// What is shown as CSV: the x values within the x range, one column per trace of every pane (each once), and of a
/// stepped analysis per run: "V(P1) C1=1e-09".
std::string viewerCsv(const Viewer& v, const Dataset& d);

}  // namespace ohm
