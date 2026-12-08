// src/core/schematic.h - the drawn circuit, its file format and its translation to a Circuit.  FIXED CONTRACT: do not edit.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "circuit.h"

namespace ohm {

/// Integer grid coordinates, y grows downwards.
struct Pt { int x = 0, y = 0; bool operator==(const Pt&) const = default; auto operator<=>(const Pt&) const = default; };

/// A placed part.  comp.kind and the values are used; comp.nodes is ignored.  Ground and Probe have no Component.
struct Part {
    enum class Type { Component, Ground, Probe } type = Type::Component;
    Component comp;                 ///< comp.id is the part's unique id for all three types ("R1", "GND1", "P1")
    Pt pos;
    int rot = 0;                    ///< quarter turns clockwise on screen, 0..3: an offset (dx, dy) becomes (-dy, dx) per turn
};
struct Wire { Pt a, b; };           ///< horizontal or vertical

struct Schematic {
    std::string title;
    std::vector<Part> parts;
    std::vector<Wire> wires;
    double dt = 1e-6;               ///< simulation step
    double secondsPerDiv = 1e-3;    ///< scope time base
};

/// Pin positions in the order of Component::nodes.  Offsets at rot 0:
///   two-terminal parts: (-2,0) (2,0)      NPN / PNP / NMOS: (1,-2) (-2,0) (1,2)      OpAmp {out, in+, in-}: (3,0) (-3,1) (-3,-1)
///   Ground, Probe: (0,0)
std::vector<Pt> pinPositions(const Part& p);

struct Netlist {
    Circuit circuit;
    std::map<std::string, std::vector<std::string>> pinNodes;   ///< part id -> node of each pin (Ground and Probe included)
    std::map<std::string, std::string> probes;                  ///< probe id -> node
    std::vector<std::string> warnings;                          ///< e.g. "R3 has an unconnected pin"; not fatal
};
/// Connection rules: pins at the same point connect; a pin anywhere on a wire connects; a wire end touching another wire anywhere connects;
/// two wires that merely cross do NOT connect.  Every Ground is node "0".  Throws CircuitError without a Ground or with duplicate ids.
Netlist buildNetlist(const Schematic& s);

/// Text file format (your design, human-readable, versioned first line).  load(save(s)) gives back every field exactly.
std::string saveSchematic(const Schematic& s);
Schematic loadSchematic(const std::string& text);               ///< throws CircuitError with a line number for bad input, never crashes

/// The built-in examples, each ready to run: grounded, at least one probe, sensible dt and time base, tidy layout without overlapping parts.
/// Keys that must exist: "rc-charge" "rlc-ringing" "half-wave" "bridge" "inverting-amp" "ce-amp" "astable" "buck" "sallen-key" "diode-clipper"
struct Example { std::string key, name, description; Schematic schematic; };
const std::vector<Example>& examples();

}  // namespace ohm
