// src/app/formula.h - the formulas a person types for a math trace, the same on the live scope and on an analysis's plot:
// the language of B sources (core sim_expr.h) in which a trace may also be named as it is on the screen, P1 for v(P1),
// and the unit of what they give.  No Windows headers.
#pragma once
#include <string>
#include <vector>

#include "../core/schematic.h"
#include "../core/sim_expr.h"

namespace ohm {

/// The text with each of `names` standing by itself (any case) as v(name): "2*P1" -> "2*v(P1)".  What is a function's
/// name or already in v( ) or i( ) stays.
std::string formulaText(const std::string& typed, const std::vector<std::string>& names);

/// The unit of a formula, found by doubling its inputs at some points of the traces: "V", "W" for volts times amperes,
/// "\xCE\xA9" for volts over amperes, "" for a ratio or what has no simple unit.  units: of the formula's vars;
/// samples: their values at a few points.
std::string formulaUnit(const sim::Expression& e, const std::vector<std::string>& units, const std::vector<std::vector<double>>& samples);

/// A sum, difference, product or ratio as one would type it: "P1 - P2"; a formula's own text.  names: what a and b fall
/// back to, as mathLabel's.
std::string mathText(const ScopeMath& m, const std::vector<std::string>& names);

/// True when the formula reads and every trace in it is one of these signals ("V(P1)", "I(R1)").
bool formulaFits(const std::string& typed, const std::vector<std::string>& signals);

/// The names without V( ) of the voltages among a run's signals: what may stand by itself.
std::vector<std::string> plainNames(const std::vector<std::string>& signals);

bool sameName(const std::string& a, const std::string& b);   ///< in any case

}  // namespace ohm
