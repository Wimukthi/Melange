// src/core/sch_net.h - the geometry of placed parts and the translation to a Circuit.  Own header.
#pragma once
#include "schematic.h"

namespace ohm {

/// Pin positions in the order of Component::nodes; see schematic.h for the offsets at rot 0.
std::vector<Pt> pinPositions(const Part& p);

/// Connection rules: pins at the same point connect; a pin anywhere on a wire connects; a wire end
/// touching another wire anywhere connects; two wires that merely cross do NOT connect.  Every
/// Ground is node "0".  Throws CircuitError without a Ground or with duplicate ids.
Netlist buildNetlist(const Schematic& s);

}  // namespace ohm