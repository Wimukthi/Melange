// src/core/sim_analysis.h - the shared inside of the analyses: the saved-signal resolution and
// the AC sweep that both solveAC and run() use.  Internal to the simulator core.
#pragma once
#include <complex>
#include <string>
#include <vector>
#include "analysis.h"
#include "sim_system.h"

namespace ohm::sim {

/// One signal of a Dataset: a node voltage or a part current, resolved against the System.
struct SavedSignal {
    bool current = false;  ///< true: I(part), a device current; false: V(node), a node voltage
    int index = -1;        ///< the device index, or the node unknown; -1 (ground) gives 0
    std::string name;      ///< "V(out)" or "I(R1)"
};

/// The signals of a Dataset: every node voltage but ground and every part current when `save` is
/// empty, otherwise exactly the names of `save`, each "V(node)" or "I(part)"; sorted by name.  A
/// malformed name, an unknown node or part, and anything that is neither is a CircuitError.
std::vector<SavedSignal> resolveSignals(const System& s, const std::vector<std::string>& save);

/// The node names of a System by unknown: entry k is the node of unknown k, "0" never appears.
std::vector<std::string> nodeNames(const System& s);

/// The value of one saved signal at a solved point: a node voltage or a device current.
inline double signalValue(const System& s, const SavedSignal& sig, const std::vector<double>& x,
                          const Pass& p) {
    return sig.current ? s.current(*s.devices[static_cast<size_t>(sig.index)], x, p)
                       : (sig.index >= 0 ? x[static_cast<size_t>(sig.index)] : 0.0);
}

/// The operating point: one point, x = {0}, every signal at the solved point.
Dataset runOP(System& s, const std::vector<SavedSignal>& signals);

/// The DC sweep: one operating point per sweep value, each starting from the solution of the one
/// before when the System has the same unknowns.
Dataset runDC(const Circuit& c, const Analysis& a, const std::vector<SavedSignal>& signals,
              const RunControl& control);

/// The AC sweep: the small-signal solutions of every frequency, re and im per signal.
Dataset runAC(System& s, const Analysis& a, const std::vector<SavedSignal>& signals, const RunControl& control);

/// The transient: from the operating point, or from the ic values with uic, to tstop with the
/// method of the Simulator; one point per step.
Dataset runTran(const Circuit& c, const Analysis& a, const std::vector<SavedSignal>& signals,
                const RunControl& control);

/// The AC matrix at f around the operating point x, factored in lu (made from s.pattern()); `src` is the excited source.
/// Throws CircuitError naming the frequency when it is singular.
void acFactor(System& s, SparseLU<std::complex<double>>& lu, const Device& src, const std::vector<double>& x, double f);
/// The AC matrix of acFactor into values (one per slot of s.pattern()), not factored.
void acLoad(System& s, std::vector<std::complex<double>>& values, const Device& src, const std::vector<double>& x, double f);
/// .sens: the sensitivities of the output to every numeric parameter of every part (sim_sens.cpp).
Dataset runSens(const Circuit& c, System& s, const Analysis& a, const RunControl& control);

/// The noise analysis (sim_noise.cpp): at every frequency the output noise of every device's noise sources, and the
/// gain from the input source that refers it to the input.
Dataset runNoise(System& s, const Analysis& a, const RunControl& control);
/// .tf: the small-signal transfer function and the impedances at the operating point (sim_tf.cpp).
Dataset runTF(System& s, const Analysis& a);
/// An AC sweep with an output port: adds "Zin(SOURCE)" and "Zout(port)" to d from the sweep's solutions.
void addImpedances(System& s, const Analysis& a, const std::vector<double>& x, const std::vector<std::vector<std::complex<double>>>& solutions, Dataset& d);

/// The AC solutions around the operating point x: one complex solution of every unknown per
/// frequency.  One implementation for solveAC and the analysis; throws CircuitError naming the
/// frequency a solve failed at.
std::vector<std::vector<std::complex<double>>> acSolutions(System& s, const Device& src,
                                                           const std::vector<double>& freqs,
                                                           const std::vector<double>& x);

}  // namespace ohm::sim