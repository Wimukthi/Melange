// src/core/circuit.h - the public interface of the OhmBench simulator core.  FIXED CONTRACT: do not edit.
// Platform-free C++20, standard library only.  Units are SI (volts, amps, ohms, farads, henries, seconds, hertz).
#pragma once
#include <cstddef>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace ohm {

enum class Kind { R, C, L, V, I, D, NPN, PNP, NMOS, OpAmp, Switch };

/// Source waveform.  DC: offset.  Sine: offset + amplitude*sin(2*pi*freq*t + phaseDeg).  Square: offset+amplitude for the first
/// `duty` of each period, offset-amplitude for the rest.  Triangle: starts at offset, rises first, peak +-amplitude.
struct Wave {
    enum class Type { DC, Sine, Square, Triangle } type = Type::DC;
    double offset = 0, amplitude = 0, freq = 1000, phaseDeg = 0, duty = 0.5;
    double at(double t) const;
};

/// Nodes are names; "0" is ground.  Node order:
///   R C L V I D Switch : {a, b}   D: {anode, cathode}   V: V(a)-V(b) = wave   I: the wave's current flows from a to b through the source
///   NPN PNP            : {collector, base, emitter}     NMOS: {drain, gate, source}     OpAmp: {out, in+, in-}
struct Component {
    std::string id;
    Kind kind = Kind::R;
    std::vector<std::string> nodes;
    double value = 1000;            ///< R, C, L
    Wave wave;                      ///< V, I
    double ic = 0;                  ///< initial C voltage (a-b) or L current (a to b) for a transient
    bool closed = false;            ///< Switch (closed = 10 milliohm, open = 1 gigaohm)
    double is = 1e-14, n = 1;       ///< D, NPN, PNP: saturation current; D: emission coefficient (thermal voltage 25.852 mV)
    double beta = 100, betaR = 1;   ///< NPN, PNP (Ebers-Moll)
    double vth = 2, kp = 0.1;       ///< NMOS level 1: saturation Id = kp/2 * (Vgs-vth)^2; works with drain and source swapped
    double gain = 1e5, vmax = 15, vmin = -15;   ///< OpAmp: out = gain*(in+ - in-) limited to vmin..vmax, zero input current, zero output resistance
};

struct Circuit { std::vector<Component> components; };

/// Thrown for a circuit that cannot be solved or is malformed; what() is a short sentence for the user.
struct CircuitError : std::runtime_error { using std::runtime_error::runtime_error; };

/// Operating point: capacitors open, inductors shorted, sources at t = 0.
/// currents[id]: from nodes[0] to nodes[1] THROUGH the component (a battery feeding a load is therefore negative).
///               NPN / PNP / NMOS: the current INTO the collector / drain.  OpAmp: the current out of its output into the circuit.
struct Solution { std::map<std::string, double> voltages, currents; };
Solution solveDC(const Circuit& c);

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
    void update(const Component& changed);                        ///< same id, kind and nodes, new values; the state carries on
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

}  // namespace ohm
