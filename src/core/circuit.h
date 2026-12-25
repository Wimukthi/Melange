// src/core/circuit.h - the public interface of the Melange simulator core.  FIXED CONTRACT: do not edit.
// Platform-free C++20, standard library only.  Units are SI (volts, amps, ohms, farads, henries, seconds, hertz).
#pragma once
#include <cstddef>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace ohm {

/// Thrown for a circuit that cannot be solved or is malformed; what() is a short sentence for the user.
struct CircuitError : std::runtime_error { using std::runtime_error::runtime_error; };

// ---------------------------------------------------------------------------------------------
// Part types and their parameters.  Every part type is described once, in a table inside the core;
// the editor, the file format, validation and the simulator all read that table.  A new part type
// is a new table entry and a new device, nothing else in the core changes.
// ---------------------------------------------------------------------------------------------

/// One parameter of a part type.  Every value is a double: a choice stores the index of its option, a flag 0 or 1.
struct ParamDef {
    std::string name;               ///< key in Component::params, in files and in field keys: "value", "is", "wave"
    std::string label;              ///< for people: "Resistance", "Saturation current", "Waveform"
    std::string unit;               ///< "Ohm", "F", "V", "A", "Hz", "deg", "%", "S", "" ...
    double def = 0;                 ///< the default when params has no entry
    enum class Rule {
        Any,                        ///< any finite number
        Positive,                   ///< finite and > 0
        NonNegative,                ///< finite and >= 0
        Fraction,                   ///< finite, 0 <= v <= 1
        Choice,                     ///< an integer index into `choices`
        Flag,                       ///< 0 or 1
    } rule = Rule::Any;
    std::vector<std::string> choices;   ///< Choice and Flag: option names for people ("DC", "Sine", ...; a switch: "Open", "Closed")
    double display = 1;             ///< shown and typed multiplied by this: duty is stored 0..1 and shown in % with display 100
    enum class Wheel {
        Percent,                    ///< the mouse wheel steps by 10 %
        E12,                        ///< to the next E12 value (positive values only)
        Add,                        ///< by `wheelStep` in stored units (duty: 0.05)
        Next,                       ///< choices and flags: to the next option, wrapping
    } wheel = Wheel::Percent;
    double wheelStep = 0;           ///< Add only
    /// Shown only while the parameter named `onlyIf` has one of `onlyValues` (amplitude only when wave is not DC).  Empty: always shown.
    std::string onlyIf;
    std::vector<int> onlyValues;
    /// A model parameter a person rarely changes (a diode's RS, CJO, TT ...): files and SPICE decks carry it, the property
    /// panel does not show it and a newly placed part does not store it (its default applies).
    bool advanced = false;
};

/// One part type.
struct TypeInfo {
    std::string name;               ///< the key in files and in Component::type: "R", "C", "L", "V", "I", "D", "NPN", "PNP", "NMOS", "NVDMOS", "OpAmp", "Switch"
    std::string title;              ///< "Resistor", "NPN transistor" ...
    std::string idPrefix;           ///< new parts are named prefix + number: "R", "Q" for both transistors, "M", "U", "S" ...
    std::vector<std::string> pins;  ///< pin names in the order of Component::nodes (see below)
    std::vector<ParamDef> params;   ///< in the order the properties panel shows them
    std::string mainParam;          ///< the parameter written beside the symbol ("value"); "" when the type formats its own label
    bool palette = true;            ///< false: not in the palette (NMOS4, PMOS4 until the part search of Phase 4)
    std::vector<std::string> refs;  ///< what each of Component::refs is, for people: F {"Controlling source"}, K {"Inductor 1", "Inductor 2"}
    bool expression = false;        ///< B: the part has an expression (Component::expr)
    bool transfer = false;          ///< Laplace: the part has a transfer function (Component::expr, sim_transfer.h)
    std::string digital;            ///< a digital part: the group it is in ("gate", "flip-flop", "clock", "microcontroller"); "" for an analog part
    bool program = false;           ///< MCU: the part has a program (Component::expr, sim_mcu.h)
};

/// Every part type, in palette order: R C L V I D NPN PNP NMOS PMOS NJFET PJFET E G F H K B OpAmp Switch Gate Inverter DFF JKFF, then NMOS4 PMOS4 NVDMOS PVDMOS (not in the palette), X (the palette's Subcircuit).
const std::vector<TypeInfo>& partTypes();
/// The type with this name, or nullptr.
const TypeInfo* findType(const std::string& name);

/// Source waveform: the waveform parameters of a V or I, as a struct.
/// DC: offset.  Sine (SPICE's SIN): offset + amplitude*sin(phaseDeg) until td, then
/// offset + amplitude*exp(-(t-td)*theta)*sin(2*pi*freq*(t-td) + phaseDeg).  Square: offset+amplitude for the first
/// `duty` of each period, offset-amplitude for the rest.  Triangle: starts at offset, rises first, peak +-amplitude.
/// Pulse (SPICE's PULSE): v1 until td, then each period `per` (0: only once) a linear rise over tr to v2, v2 for pw,
/// a linear fall over tf to v1.  Pwl: the straight lines between `points` (time, value), the first value before them
/// and the last after them, delayed by td; `repeat`: the points again every last time (the first time should be 0).
struct Wave {
    enum class Type { DC, Sine, Square, Triangle, Pulse, Pwl } type = Type::DC;   ///< the value of parameter "wave" is this enum as an index
    double offset = 0, amplitude = 0, freq = 1000, phaseDeg = 0, duty = 0.5;
    double td = 0, theta = 0;                           ///< Sine, Pulse, Pwl: the delay; Sine: the damping
    double v1 = 0, v2 = 1, tr = 1e-6, tf = 1e-6, pw = 0.5e-3, per = 1e-3;   ///< Pulse
    std::vector<std::pair<double, double>> points;      ///< Pwl: (time, value), times not decreasing
    bool repeat = false;                                ///< Pwl
    double at(double t) const;
};
/// PWL points as text: time value pairs separated by blanks or commas, values with suffixes ("0 0 1m 5").  Throws
/// CircuitError for an odd count, no pair, a bad number, a negative time or a time before the one before it.
std::vector<std::pair<double, double>> parsePwl(const std::string& text);
/// The points as text that parsePwl reads back exactly.
std::string formatPwl(const std::vector<std::pair<double, double>>& points);

/// A part of a circuit.  Nodes are names; "0" is ground.  Node order (TypeInfo::pins):
///   R C L V I D Switch : {a, b}   D: {anode, cathode}   V: V(a)-V(b) = wave   I: the wave's current flows from a to b through the source
///   NPN PNP            : {collector, base, emitter}     NMOS: {drain, gate, source}     OpAmp: {out, in+, in-}
/// Parameters of the built-in types (name: meaning, default):
///   R: value 1000.   C: value 1e-6, ic 0 (initial voltage a-b).   L: value 1e-3, ic 0 (initial current a to b).
///   V, I: wave 0 (DC; 1 Sine, 2 Square, 3 Triangle), offset 0, amplitude 0, freq 1000, phase 0 (degrees), duty 0.5.
///   D: is 1e-14, n 1 (thermal voltage 25.852 mV).   NPN, PNP: is 1e-14, beta 100, betaR 1 (Ebers-Moll).
///   NMOS: vth 2, kp 0.1 (level 1: saturation Id = kp/2 * (Vgs-vth)^2; works with drain and source swapped).
///   OpAmp: gain 1e5, vmax 15, vmin -15 (out = gain*(in+ - in-) limited to vmin..vmax, no input current, no output resistance).
///   Switch: closed 0 (closed = 10 milliohm, open = 1 gigaohm).
///   T {a+, a-, b+, b-}: z0 50, td 10n, r 0.   Laplace {out+, out-, in+, in-}: gain 1, output 0 (1: a current); expr is H(s).
///   Gate {out, in1, in2}, Inverter {out, in}, DFF {q, qn, d, clk, set, reset}, JKFF {q, qn, j, clk, k, set, reset}:
///   digital, outputs first (sim_digital.h); a pin connected to nothing reads low.
struct Component {
    std::string id;
    std::string type = "R";
    std::vector<std::string> nodes;
    std::map<std::string, double> params;       ///< only what differs from the defaults has to be here; a name the type does not have is an error
    std::vector<std::string> refs;              ///< other parts by id, as many as TypeInfo::refs: F, H the V whose current controls them; K its two inductors
    std::string expr;                           ///< B: its expression (sim_expr.h); empty for every other type
    std::string subckt;                         ///< X: the name of its definition in Circuit::subckts; params are that definition's
    std::string model;                          ///< the library model its parameters came from ("1N4148"); a label, "" when none

    /// The parameter, or its default.  Throws CircuitError when the type or the parameter does not exist.
    double get(const std::string& name) const;
    /// Sets one parameter without checking it (checkComponent does that); returns *this, so calls can be chained.
    Component& set(const std::string& name, double v);
    /// V and I: the waveform parameters as a struct (a Pwl's points from expr); setWave writes them all.
    Wave wave() const;
    Component& setWave(const Wave& w);
};

/// "" when the component is fine, otherwise a sentence naming the part: unknown type, wrong pin count, a parameter the
/// type does not have, a value its rule forbids, and the rules between parameters (an op-amp's vmin below vmax).
std::string checkComponent(const Component& c);

/// A subcircuit definition: SPICE text with one .subckt ... .ends, and the .model, .param and nested .subckt lines it
/// uses (inside it).  An X part (type "X") is an instance: its nodes in the order of `pins`, its params the values of
/// the definition's parameters it changes.  The simulator flattens X parts with the SPICE reader (spice.h).
struct Subcircuit {
    std::string name;                       ///< lower case, as SPICE: "tl072"
    std::vector<std::string> pins;          ///< from its .subckt line, lower case
    std::map<std::string, double> params;   ///< the "params:" of its .subckt line and their defaults
    std::string text;
};
/// The definition in a text: name, pins and parameters from its first .subckt line.  Throws CircuitError.
Subcircuit makeSubcircuit(const std::string& text);

/// The description of the microcontroller in it, for sim::readChip (sim_c.h); "" when it has none.
std::string microCode(const Subcircuit& def);

struct Circuit {
    std::vector<Component> components;
    std::vector<Subcircuit> subckts;        ///< the definitions the X parts name
    double temp = 27;               ///< degrees C: the temperature of every part (SPICE's .temp); the models' TNOM is where they were measured
};

// ---------------------------------------------------------------------------------------------
// Solving.  run() in analysis.h is the general entry point; these three serve the live display and stay simple.
// ---------------------------------------------------------------------------------------------

/// Operating point: capacitors open, inductors shorted, sources at t = 0.
/// currents[id]: from nodes[0] to nodes[1] THROUGH the component (a battery feeding a load is therefore negative).
///               NPN / PNP / NMOS: the current INTO the collector / drain.  OpAmp and the digital parts: the current out of the (first) output into the circuit.
struct Solution { std::map<std::string, double> voltages, currents; };
Solution solveDC(const Circuit& c);

/// A microcontroller at work, for the screen.
struct MicroStatus {
    std::string id, chip;       ///< the part that has the program ("U1") and what it is ("ATmega328P")
    std::string log;            ///< what it has sent by Serial and printf, the last 200,000 characters
    std::string error;          ///< why its program stopped, and at which line; empty while it runs
    int errorLine = 0;
    bool held = false;          ///< in reset: no supply, or its reset pin is active
    bool program = false;       ///< it has one
};

/// Live transient simulation, fixed step.  Starts at t = 0 from the components' `ic` values (no operating point first).
/// Trapezoidal integration, backward Euler for the first step and for the step after any change.  Throws CircuitError.
class Simulator {
public:
    Simulator(const Circuit& c, double dt);
    ~Simulator();
    Simulator(Simulator&&) noexcept;
    Simulator& operator=(Simulator&&) noexcept;
    void step();                                                  ///< advances by dt
    double time() const;
    double voltage(const std::string& node) const;                ///< 0 for "0"; throws CircuitError for an unknown node
    double current(const std::string& id) const;                  ///< the sign rules of Solution; throws CircuitError for an unknown id
    /// The same without a lookup by name at every step: a handle once (throws CircuitError as above), then the value.
    /// A handle stays good for this Simulator, update() and setTemperature() included.
    int nodeHandle(const std::string& node) const;
    double voltageAt(int handle) const;
    int partHandle(const std::string& id) const;
    double currentAt(int handle) const;
    std::vector<MicroStatus> micros() const;                      ///< the microcontrollers, in the circuit's order
    void update(const Component& changed);                        ///< same id, type and nodes, new parameters; the state carries on
    void setTemperature(const std::string& id, double celsius);  ///< one part's own temperature (self-heating); throws CircuitError for an unknown id
    /// Transient noise: at every step each part's noise currents (thermal 4kT/R, shot 2qI, as the noise analysis has
    /// them at the present point) as Gaussian random currents, white up to half the step rate.  The seed makes it repeat.
    void setNoise(bool on, unsigned seed = 1);
private:
    struct Impl;
    std::unique_ptr<Impl> p;
};

/// Small-signal sweep around the operating point.  `source` (a V or I) is the only AC excitation, amplitude 1, phase 0.
struct AcResult {
    std::vector<double> freqs;
    std::map<std::string, std::vector<double>> db, phaseDeg;      ///< per node; phase in (-180, 180]
};
AcResult solveAC(const Circuit& c, const std::string& source, const std::vector<double>& freqs);

/// "4k7" "10u" "2.2n" "1meg" "1M" "470R" "3m" "1e3" "10uF" "1kHz" "5V" "0.1 uF" -> SI value.  m = milli, M or meg = mega, u or the micro sign = micro.
/// False for anything else (out unchanged).
bool parseValue(const std::string& text, double& out);
/// 4700 -> "4.7k", 1e-5 -> "10u", 0 -> "0", 1e6 -> "1M"; at most 4 significant digits, `unit` appended ("4.7kOhm").
std::string formatValue(double v, const std::string& unit = "");
/// The text of formatValue for reading: "20us" with a space and the micro sign.
std::string spaced(const std::string& value);

}  // namespace ohm
