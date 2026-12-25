// src/app/ai_fix_lines.h - the repair in an AI's answer (ai_fix.h): the lines Melange reads, the names of nets and pins
// in them, and the repaired circuit they make (ai_fix_apply.cpp).
//   GROUND pin                    CONNECT pin to pin          DISCONNECT pin        PROBE pin
//   ADD R 10k between pin and pin                              INSERT R 330 at pin
//   REMOVE R3                     SWAP D1                     SWAP U1.in+ U1.in-    SET R1 value = 4.7k
// A pin is "R1.a", "Q1.base"; for a pin a net can stand, by its label, by the name it was told by ("N3"), or GROUND.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "../core/library.h"
#include "ai_work.h"

namespace ohm {

inline constexpr size_t kMostFixLines = 24;

struct FixLine {
    enum class Kind { Set, Ground, Connect, Disconnect, Add, Insert, Remove, Swap, Probe } kind = Kind::Set;
    std::string text;                           ///< as the AI wrote it
    std::string type, name, value;              ///< Add, Insert: "R", "" or "R7", "10k"
    std::string a, b;                           ///< the pins, nets or part, as written
    std::string error;                          ///< why it cannot be done, "" when it can
    std::string says;                           ///< what it does, for people
    std::vector<std::string> parts;             ///< the parts it is about: "R1", "X1.R1"
};
/// The lines of an answer that Melange reads, at most kMostFixLines; one that is not complete has an error.
std::vector<FixLine> fixLines(const std::string& answer);
/// The answer without them, for people.
std::string fixProse(const std::string& answer);

/// The nets nobody named have a pin's name in Melange ("R1.0"), which reads as a pin: the AI is told "N1", "N2" ...
struct FixNames {
    std::map<std::string, std::string> toAi;    ///< "R1.0" -> "N1"
    std::map<std::string, std::string> toNode;
    std::map<std::string, std::string> toPerson;   ///< "N1" -> "R1 pin 1"
    std::string wiring;                         ///< a line for each net: its pins; "" when the drawing cannot be read
};
FixNames fixNames(const Schematic& whole);
/// A text with every whole word that the map has replaced.
std::string fixWords(const std::string& text, const std::map<std::string, std::string>& map);

struct FixApplied {
    Schematic after;
    std::vector<FixLine> lines;
    bool any = false;                           ///< a line of it was done
    std::vector<std::string> fresh;             ///< the ids of new parts, on the main drawing
};
/// The circuit with these lines done, one after the other; those with an error are left out.
FixApplied fixApply(const Schematic& whole, const Library& library, const FixNames& names, std::vector<FixLine> lines);

}  // namespace ohm
