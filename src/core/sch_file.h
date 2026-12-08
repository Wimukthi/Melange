// src/core/sch_file.h - the .ohm text format.  Own header.
#pragma once
#include <string>
#include "schematic.h"

namespace ohm {

/// Human-readable, versioned first line, one fact per line.  Every double is written in the
/// shortest form that reads back exactly (std::to_chars), and every character of the title and
/// of the ids survives; loadSchematic(saveSchematic(s)) gives back s exactly.
std::string saveSchematic(const Schematic& s);

/// Throws CircuitError naming the line for bad input; never crashes and never hangs.
Schematic loadSchematic(const std::string& text);

}  // namespace ohm