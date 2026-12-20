// src/core/real.h - real parts: what a real resistor, capacitor, inductor or source adds to the ideal one (ESR, ESL,
// leakage, winding resistance, self-resonance, a source's internal resistance) and its ratings.  The kinds are text
// (lib/Real parts.ini, read with the libraries), never compiled in; a circuit in Real mode keeps a copy of the kinds it
// uses (Schematic::realKinds), so its file runs the same anywhere.
//
//   [C: Ceramic X7R]                       a kind: the part type it fits (R C L V I) and its name
//   note = Multilayer ceramic ...          what it is, for the person choosing it
//   default = yes                          the kind a part of this type has until one is chosen (V: dc or signal)
//   esr = 0.005 + 2e-10 / value            each number is an expression (sim_expr.h) of `value`, the part's main value
//
// The numbers each type takes (all >= 0; 0 leaves it out):
//   R  esl (series inductance, H)  cpar (parallel capacitance, F)  power (rating, W)  tol (tolerance, fraction)
//      tc (temperature coefficient, 1/degC, may be negative: the part's tc1)  rth  tau (below)
//   C  esr (series resistance)  esl  leak (parallel resistance, 0: none)  volts (rating, V)  tol
//      vh (a ceramic's DC bias where about half its capacitance is left, V; 0: none)
//   L  dcr (winding resistance)  cpar  rpar (core loss as a parallel resistance, 0: none)  isat (30 % less inductance, A:
//      it saturates)  tol
//   V  rint (internal resistance)  amps (rating, A)  limit (constant-current limit, A; 0: none)
//   I  rpar (output resistance, 0: none)
//   D  NPN  PNP  NMOS  PMOS: ratings alone, nothing added but 1 mOhm leads where the model has no series resistance
//      (so that a burnt part can open) - amps (D: average forward current; transistors: collector
//      or drain current, A)  power (W)  rth  tau.
//   rth: degrees C per watt from the part to the air (self-heating; 0: none)  tau: its thermal time constant (s)
//   tmax: the hottest it survives, degrees C (a junction's 150; 0: no limit)  Their part's model is the library's, so a kind is found by its model's name:
//   models = LED*, 1N400*                  the library models it fits (* any letters, case ignored), before default
#pragma once
#include <map>
#include <string>
#include <vector>

#include "circuit.h"

namespace ohm {

struct RealKind {
    std::string type;                           ///< R C L V I
    std::string name;                           ///< "Ceramic X7R"
    std::string note;
    std::string def;                            ///< "" or "yes"; V: "dc" or "signal"
    std::string models;                         ///< "LED*, 1N400*": the library models it fits (ratings-only types)
    std::map<std::string, std::string> values;  ///< key -> expression text

    bool operator==(const RealKind&) const = default;
};

/// The kinds of a file ("[TYPE: NAME]" sections).  Never throws: a section or line that cannot be read is skipped with
/// a warning naming its line.
std::vector<RealKind> readRealKinds(const std::string& text, std::vector<std::string>& warnings);
/// The text of one kind as the file writes it; readRealKinds reads it back exactly.
std::string formatRealKind(const RealKind& k);

/// Whether the type has real kinds at all.
bool hasRealKinds(const std::string& type);
/// Whether its kinds are ratings alone (D, transistors): found by model name, nothing added, no Real part field.
bool ratingsOnly(const std::string& type);
/// Whether "LED-RED" fits "LED*, 1N400*" (* any letters, case ignored).
bool modelFits(const std::string& model, const std::string& patterns);
/// The kind a part takes: its Component::model when a kind of its type has that name, else its type's default (a V
/// source: the one for DC or for signals by its waveform), else the type's first; nullptr when there is none.
const RealKind* realKindOf(const Component& c, const std::vector<RealKind>& kinds);
/// The kind's numbers for this part, by key (every key of its type; 0 where the kind has none).  Throws CircuitError
/// naming the kind when an expression cannot be read or gives a negative or non-finite number.
std::map<std::string, double> realValues(const RealKind& k, const Component& c);

/// The part as a real one: the part itself (same id, so its current, value changes and readings work as before) and
/// the parts it adds, ids "<id>#esr" and so on, joined through internal nodes "<id>#1", "<id>#2".  A part with no kind
/// comes back alone.
std::vector<Component> realParts(const Component& c, const std::vector<RealKind>& kinds);
/// Every part of the circuit as realParts makes it.
Circuit realCircuit(const Circuit& c, const std::vector<RealKind>& kinds);

}  // namespace ohm
