// src/core/sch_layout.h - helpers that place parts and route wires for the example circuits.  Own header.
#pragma once
#include "schematic.h"

namespace ohm {

/// A thin builder over a Schematic: place a part, then route wires between its pins.  Wires stay
/// straight when pins align and otherwise take a single corner; degenerate wires are dropped.
/// The vectors are reserved, so references to placed parts stay valid while more are added.
struct Layout {
    explicit Layout(Schematic& schematic) : s(schematic) {
        s.parts.reserve(s.parts.size() + 64);
        s.wires.reserve(s.wires.size() + 128);
    }
    Schematic& s;

    /// `type` is a TypeInfo name ("R", "NPN", ...); parameters are set on the returned part.
    Part& comp(const char* id, const char* type, int x, int y, int rot = 0);
    Part& ground(const char* id, int x, int y);
    Part& probe(const char* id, int x, int y);

    static Pt pin(const Part& p, int k);

    /// Straight wire from a to b; dropped when a == b.
    void wire(Pt a, Pt b);
    /// Wire from a to b: straight when aligned, otherwise one corner.  horizFirst picks the corner.
    void route(Pt a, Pt b, bool horizFirst = true);
    /// Wire from a pin, leaving it in the natural direction of the part (along the pin offset).
    void wireFrom(const Part& p, int k, Pt to);
    /// Wire between two pins, each leaving along the natural direction of its part where possible.
    void connect(const Part& a, int ka, const Part& b, int kb);
};

}  // namespace ohm