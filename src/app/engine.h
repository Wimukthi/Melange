// src/app/engine.h - runs the simulation for the live display and prepares the scope's curves.  No Windows headers.  FIXED CONTRACT: do not edit.
#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "../core/analysis.h"
#include "../core/schematic.h"

namespace ohm {

struct Measurement { double min = 0, max = 0, mean = 0, freq = 0; bool hasFreq = false; };

/// One curve of the scope, ready to draw.  x: 0..10 divisions from the left edge.  Each point keeps the lowest and highest voltage of its time slice, so nothing is lost.
struct Curve {
    std::string probe;
    struct Point { double x = 0, lo = 0, hi = 0; };
    std::vector<Point> points;      ///< in time order, at most 2000
    Measurement m;                  ///< over the shown part
    double voltsPerDiv = 1;         ///< automatic: the 1-2-5 step that shows the curve in at most 7 divisions ...
    double centre = 0;              ///< ... around this voltage (0 when the curve fits around 0 with the same step)
    std::vector<std::vector<Point>> ghosts;   ///< Real mode's tolerance ghosts: the same probe in each spread circuit
};

/// What scope() found: whether an edge triggered the screen, at which voltage of which probe.
struct ScopeState {
    bool triggered = false;
    double level = 0;
    double edge = 0;                ///< when the edge was, simulated seconds (when triggered)
    double t0 = 0;                  ///< when the screen starts
    std::string source;             ///< the probe it looked at ("" when there is none)
};

/// The scope's whole memory, or one screen of it: per probe its slices in time order (x in seconds here).
struct ScopeCapture {
    std::vector<std::string> probes;
    std::vector<std::vector<Curve::Point>> data;
    std::vector<std::vector<std::vector<Curve::Point>>> ghosts;   ///< per probe: each tolerance ghost's slices (may be empty)
    double first = 0, end = 0;      ///< the time the memory covers
    double t0 = 0, span = 0;        ///< the screen scope() showed: triggered as the trigger says
};
/// The curves of the window [t0, t0 + span) of a capture, measured, x in divisions (span / 10 each).
std::vector<Curve> curvesOf(const ScopeCapture& c, double t0, double span);
/// A curve's measurement, automatic volts per division and centre from its points (x: divisions of perDiv from t0).
void measureCurve(Curve& c, double t0, double perDiv);

/// Real mode: a rated part's load against its rating (lib/Real parts.ini): average power, peak voltage or average
/// current, whichever is nearest its limit.  Averages and peaks are over about half a screen of circuit time.
struct PartStress {
    std::string id;                 ///< as the sheet shown names it
    std::string what;               ///< "power", "voltage" or "current"
    double value = 0, rating = 0;   ///< W, V or A
    double ratio = 0;               ///< value / rating
    bool canBurn = true;            ///< an inductor saturates and a supply runs out of current: they warn, never burn
    double burnAt = 2;              ///< the ratio that burns it when it lasts a screen (voltage: 1.5)
    bool burnt = false;             ///< it burnt out: open in the circuit until Restart or replace()
    bool heats = false;             ///< self-heating: its kind has a thermal resistance (rth)
    double temp = 27;               ///< its temperature, degrees C (the circuit's when it does not heat)
    double ambient = 27;            ///< the circuit's temperature
};

/// How fast the live simulation runs.  Screen: a screen passes in 2 s times the factor, whatever its time base.
/// RealTime: a second of the circuit in a second, times the factor.  Max: as fast as this computer can.
struct SimSpeed {
    enum class Kind { Screen, RealTime, Max };
    Kind kind = Kind::Screen;
    double factor = 1;
    bool operator==(const SimSpeed&) const = default;
};
SimSpeed stepSpeed(SimSpeed s, int steps);      ///< slower (< 0) or faster in steps of 1, 2, 5, between 1/100 and 100
std::string speedText(const SimSpeed& s);       ///< short: "Normal", "x 1/10", "Real time", "Fastest"
std::string speedWords(double rate);            ///< of circuit seconds per second: "50 times slower than in reality"

class Engine {
public:
    Engine();
    ~Engine();

    /// New circuit from t = 0.  Problems go to error(), never an exception.
    void restart(const Schematic& s);
    void update(const Component& changed);                      ///< a value changed; the run carries on.  Its id is the simulator's ("X1.R1")
    void setSecondsPerDiv(double s);                            ///< keeps running; history is kept as far as it fits
    double secondsPerDiv() const;
    void setRunning(bool on);
    bool running() const;

    void setSpeed(const SimSpeed& s);
    SimSpeed speed() const;
    double wantedRate() const;      ///< circuit seconds per second the speed asks for (infinite for Max)
    double reachedRate() const;     ///< the same as measured over the last half second; 0: not known yet, or it does not run
    bool heldBack() const;          ///< the circuit is too heavy for this computer to reach the speed

    /// Called once per frame.  Simulates `wall` seconds of real time at the speed; circuits too heavy for it never take more than `budget` seconds of computing.
    /// Threaded: hands the time to the simulation's thread and returns at once.
    void advance(double wall, double budget = 0.008);
    /// The live run on a thread of its own (the app): it steps whenever advance() has given it time, as fast as it
    /// can, and lets go of the engine whenever the window asks for it.  Off (the default, tests and pictures): advance()
    /// steps on the caller's thread.  Every call below takes the engine for its own time; a Hold keeps it for longer.
    void setThreaded(bool on);
    /// Keeps the simulation still while it lives, so that a whole frame reads one moment (the window draws inside
    /// one).  The thread stops within a few steps when one is asked for.  Holds nest; release() ends one early.
    class Hold {
    public:
        explicit Hold(const Engine& e);
        ~Hold() { release(); }
        void release();
        Hold(const Hold&) = delete;
        Hold& operator=(const Hold&) = delete;
    private:
        const Engine* e_ = nullptr;
    };
    void simulate(double seconds);                              ///< exactly this much circuit time, no budget (screenshots and tests)

    double time() const;
    std::string error() const;                                  ///< "" when all is well
    const std::vector<std::string>& warnings() const;
    const Netlist& netlist() const;                             ///< as the sheet shown sees it (sheetView)
    /// Everything below and netlist() speak of this sheet's parts by their own names: its prefix (Editor::prefix).
    void showSheet(const std::string& prefix);

    double nodeVoltage(const std::string& node) const;          ///< 0 when unknown
    double pinVoltage(const std::string& part, int pin) const;  ///< 0 when unknown
    double current(const std::string& part) const;              ///< 0 when unknown

    /// A diode's average current, as the eye averages an LED's light: over 25 ms of circuit time, or over a third of a
    /// division where that is shorter, so that a blinking LED is seen to blink at a fast time base too.  0 for others.
    double averageCurrent(const std::string& part) const;

    /// The microcontrollers of the sheet shown, by the names it has for them, and what they have sent (engine_light.cpp).
    std::vector<MicroStatus> micros() const;

    /// Real mode: the rated parts of the sheet shown with their stress (engine_stress.cpp); empty in Ideal mode.
    std::vector<PartStress> stress() const;
    const PartStress* stressOf(const std::string& part) const;  ///< nullptr when it has no rating
    void replace(const std::string& part);                      ///< a burnt part: a new one, as it was
    /// What happened since the last call: a part that went over its rating (once per run) or burnt (s.burnt), named
    /// as the sheet shown names it.
    std::vector<PartStress> takeStressEvents();

    /// The newest complete screen, triggered as setTrigger says: the newest edge of the source probe through the level
    /// that still has its screen around it sits at `pos` across the screen.  Without one, or before one screen has
    /// passed: the newest data (state->triggered false).  The mode is the caller's: scope() always gives the newest.
    std::vector<Curve> scope(ScopeState* state = nullptr) const;
    /// All the memory kept (20 screens at the time base it was taken at), for zooming into a stopped scope.
    ScopeCapture capture(ScopeState* state = nullptr) const;
    void setTrigger(const ScopeTrigger& t);                    ///< kept across restart(), as the time base
    const ScopeTrigger& trigger() const;
private:
    struct Impl;
    std::unique_ptr<Impl> p;
    friend class Hold;
};

}  // namespace ohm
