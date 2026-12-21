// src/core/sch_spread.h - runSchematic's part for builds within the tolerances (sch_spread.cpp).  Own header.
#pragma once
#include <functional>
#include "sch_analysis.h"

namespace ohm {

/// The analysis `once` (outputs already nodes) of the circuit as drawn and of its builds (a.step): Dataset::spread.
/// named: gives a result's probed nodes their probes' names.
Dataset runSpread(const Schematic& s, const Circuit& c, const Analysis& a, const Analysis& once,
                  const std::function<void(Dataset&)>& named, const RunControl& control);

}  // namespace ohm
