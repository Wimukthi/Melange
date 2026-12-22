// src/core/sch_kicad.h - KiCad schematics (.kicad_sch, KiCad 6 and later) as Melange schematics.
//
// The whole hierarchy becomes one drawing, the sheets below each other.  The nets are worked out from KiCad's own
// drawing by KiCad's rules; Melange's drawing is made from KiCad's wires, checked against them with buildNetlist, and
// a net that does not come out the same is drawn with net labels at its pins instead of wires.
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>
#include "library.h"
#include "schematic.h"

namespace ohm {

struct KicadImport {
    Schematic schematic;
    std::vector<std::string> notes;     ///< what was left out, guessed or changed, one sentence each
    int parts = 0, left = 0;            ///< parts taken over, parts left out
};
/// Reads the file and the sheets and SPICE libraries it names, from its folder.  `lib`: the models and subcircuits a
/// part may take by its value.  Throws CircuitError when the file cannot be read.
/// The second half of every import: the design drawn.  `from`: the program it comes from, for the notes ("KiCad").
namespace kicad { struct Design; struct Parts; }
KicadImport drawDesign(kicad::Design d, const kicad::Parts& p, const std::string& title, const std::string& from);
KicadImport importKicad(const std::string& path, const Library& lib);

namespace kicad {

struct At {
    long long x = 0, y = 0;             ///< in 0.0001 mm, y down
    bool operator==(const At&) const = default;
    auto operator<=>(const At&) const = default;
};
struct Pin {
    std::string number, name, kind;     ///< kind: "passive", "input", "power_in" ...
    bool hidden = false;
    At at;
    int net = -1;
};
struct Symbol {
    int scope = 0;
    std::string ref, value, lib;        ///< lib: "Device:R"
    std::map<std::string, std::string> props;
    int unit = 1;
    bool power = false, localPower = false, skip = false, excluded = false;   ///< not populated; not simulated
    int down = 0;                       ///< the way its lower side points on the screen, as Part::rot of a ground
    At at;
    std::vector<Pin> pins;              ///< of its unit
    std::string prop(const std::string& name) const { const auto it = props.find(name); return it == props.end() ? std::string() : it->second; }
};
struct Segment {
    int scope = 0;
    At a, b;
    int net = -1;
};
struct Tag {
    int scope = 0;
    enum class Kind { Local, Global, Sheet } kind = Kind::Local;
    std::string name;
    At at;
    int rot = 0;                        ///< as Part::rot of a label
    int net = -1;
};
struct Text {
    int scope = 0;
    std::string text;
    At at;
};
struct Net {
    std::vector<std::string> names;     ///< KiCad's names for it, global ones first; may be empty
    bool ground = false;
};
struct Design {
    std::vector<std::string> scopes;    ///< the sheets: "" the root, "Amp/" one in it
    std::vector<Symbol> symbols;
    std::vector<Segment> wires;         ///< split where something joins them
    std::vector<Tag> tags;
    std::vector<Text> texts;
    std::vector<Net> nets;
    std::vector<std::string> notes;
};
/// The file and its sheets, with every net worked out (sch_kicad_read.cpp).
Design read(const std::string& path);

/// One Melange part and where its pins belong.
struct Placed {
    Component comp;
    struct Use {
        int net = -1;                   ///< -1: connected to nothing
        bool drawn = false;             ///< it is at `at` in KiCad's drawing
        At at;
    };
    std::vector<Use> pins;              ///< in Melange's order
    int scope = 0;
    At at;                              ///< the symbol's place
};
struct Parts {
    std::vector<Placed> placed;
    std::vector<Subcircuit> subckts;
    std::vector<std::string> left;      ///< "U3 (STM32F103)"
    int plugs = 0;                      ///< connectors, left out too
    std::vector<std::string> notes;
    std::vector<std::pair<std::string, std::pair<int, At>>> leftAt;   ///< the text and place of what was left out
};
/// The symbols that Melange has a part for (sch_kicad_parts.cpp).  `dir`: the folder of the design's library files.
Parts partsOf(const Design& d, const std::string& dir, const Library& lib);

/// Gives a library part its own drawing, so that its pins stand where they will be.
void dress(Part& q, const std::vector<Subcircuit>& subckts);
/// The way pin `k` of a part points, away from it, its offset being `o`: as Part::rot of a label.
int outward(const Part& q, size_t k, Pt o);
/// Turns and places a part so that its pins are as near as can be to where KiCad has them.
void fit(Part& q, const std::vector<Pt>& want, const std::vector<char>& known, Pt fallback);
void supplies(Schematic& s, const Design& d, const Parts& p, const std::vector<std::string>& names, std::vector<std::string>& notes);
void ownIds(Schematic& s);   ///< labels, grounds, probes and notes give way to a part of the same name (a coil LBL1, a pot P1)
void probes(Schematic& s, bool always);   ///< always: without such names, at the first source of a signal and where the output may be

/// "+5V" 5, "3V3" 3.3, "-12V" -12; false for a name that says no voltage.
/// The nets of the drawing that are not those of the design; a name a Melange label may have for every net.
std::set<int> wrongNets(const Schematic& s, const Parts& p, const Design& d);
std::vector<std::string> labelNames(const Design& d);
std::string listed(const std::vector<std::string>& all, size_t most);   ///< "a, b, c and 4 more"
void timeBase(Schematic& s, const Parts& p);   ///< by its transient analysis, or else two periods or so of its slowest source

bool railVoltage(const std::string& name, double& volts);

}  // namespace kicad
}  // namespace ohm
