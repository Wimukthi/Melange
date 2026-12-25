// src/core/schematic.h - the drawn circuit, its file format and its translation to a Circuit.  FIXED CONTRACT: do not edit.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "analysis.h"
#include "circuit.h"
#include "real.h"

namespace ohm {

/// Integer grid coordinates, y grows downwards.
struct Pt { int x = 0, y = 0; bool operator==(const Pt&) const = default; auto operator<=>(const Pt&) const = default; };

/// Where a pin of a chip is: on which side of the box (L R T B) and which place there, from the left or the top; what
/// is written at it, and its number on the package.
struct PinSpot {
    char side = 'L';
    int slot = 0;
    std::string label, number;
};
/// How a library chip is drawn, a pin each in its definition's order: "*.drawing shape=box place=L0,L1,R0 labels=IN,EN,OUT
/// numbers=1,2,5" in its text.  An op-amp's triangle has in- at L0, in+ at L1, out at R0 and the supplies at T0 and B0.
struct ChipDrawing {
    enum class Shape { Box, Amp } shape = Shape::Box;
    std::vector<PinSpot> pins;
    bool has() const { return !pins.empty(); }
};
/// Half the box's width and height, and how many places a side and the top have.  The pins are one step outside it.
struct ChipSize { int w = 2, h = 1, rows = 0, cols = 0; };
ChipSize chipSize(const ChipDrawing& d);
Pt chipPin(const ChipDrawing& d, const PinSpot& p);     ///< from the part's centre, unturned
/// True for an output of the subcircuit's own logic program (its U ... logic line): an unused one may stay open.
bool isLogicOutput(const Subcircuit& def, const std::string& pin);
ChipDrawing drawingOf(const Subcircuit& def);           ///< none (has() is false) without the line, or with one that does not fit its pins
std::string drawingLine(const ChipDrawing& d);
std::string pinTextError(const std::string& text);      ///< "" when a pin's label or number can be this, else a sentence

/// A placed part.  comp.type and comp.params are used; comp.nodes is ignored, except that an X part keeps its
/// definition's pin names there (their count places its pins).  Ground and Probe have no Component (comp.id only).
/// A Label (one pin) names its net with comp.expr: every net with a label of that name is one net, called by that
/// name ("0" is ground); its rot is the way its tag points from the pin (0 right, 1 down, 2 left, 3 up), the text
/// always upright.  A Note has no pin and takes no part in the circuit: comp.expr is its text; it is never turned.
struct Part {
    enum class Type { Component, Ground, Probe, Label, Note } type = Type::Component;
    Component comp;                 ///< comp.id is the part's unique id for all three types ("R1", "GND1", "P1")
    Pt pos;
    int rot = 0;                    ///< quarter turns clockwise on screen, 0..3: an offset (dx, dy) becomes (-dy, dx) per turn; a Component: + 4 when mirrored left to right before the turns
    int left = -1;                  ///< a block's pins on its left side (refreshBlocks); -1: the first half
    ChipDrawing drawing;            ///< a library chip's own drawing (refreshBlocks, from its definition); none: a plain box
};
/// Horizontal or vertical.  A bus carries several nets: it connects only buses, bus labels and bus pins of blocks; a
/// plain wire that ends on it is only drawn so, its label says which of the nets it is.
struct Wire { Pt a, b; bool bus = false; };

/// A sheet: a drawing that stands in another one as a block.  The block is an X part with model "sheet" and the sheet's
/// name in subckt; the sheet's ports - Labels with comp.type "port" - are its pins, by name.  A sheet's parts have ids
/// and its nets label names of their own: the simulator sees part R1 of block X1 as "X1.R1".  Ground is one everywhere.
struct Sheet {
    std::string name;
    std::vector<Part> parts;
    std::vector<Wire> wires;
};
inline bool isBlock(const Component& c) { return c.type == "X" && c.model == "sheet"; }
inline bool isBlock(const Part& p) { return p.type == Part::Type::Component && isBlock(p.comp); }
/// An X part drawn as an op-amp, with its supply pins at the top and the bottom: model "opamp", its definition's pins in
/// the order in+ in- v+ v- out.  Melange's library names these pins so: isOpAmp tells them.
inline bool isAmp(const Component& c) { return c.type == "X" && c.model == "opamp" && c.nodes.size() == 5; }
inline bool isOpAmp(const std::vector<std::string>& pins) { return pins == std::vector<std::string>{ "inp", "inn", "vcc", "vee", "out" }; }
bool drawnAsAmp(const Subcircuit& def);   ///< such pins, and no drawing of its own
inline bool isPort(const Part& p) { return p.type == Part::Type::Label && p.comp.type == "port"; }

/// The scope's trigger ("trigger" line in the file, only what differs from the default).
struct ScopeTrigger {
    enum class Slope { Rising, Falling, Either };
    /// Auto: untriggered when there is no edge; Normal: the last triggered screen stays; Single: one capture, then stop;
    /// Roll: no trigger, the newest at the right edge, the trace moving left.
    enum class Mode { Auto, Normal, Single, Roll };
    std::string source;             ///< the probe whose edge triggers ("" or one not there: the first)
    Slope slope = Slope::Rising;
    bool autoLevel = true;          ///< the middle of the source's range ...
    double level = 0;               ///< ... else this voltage
    Mode mode = Mode::Auto;
    double pos = 0;                 ///< where the trigger sits across the screen, 0 (left edge) to 1 (right edge)

    bool operator==(const ScopeTrigger&) const = default;
};
/// "source=P2 slope=1 level=2.5 mode=1 pos=0.5": the trigger's settings that differ from the default, "" for none.
std::string formatTrigger(const ScopeTrigger& t);
/// Reads them back; throws CircuitError naming what is wrong.
ScopeTrigger parseTrigger(const std::vector<std::string>& tokens);

/// One of the scope's math traces (a "math" line in the file): two traces combined point by point, or a typed formula,
/// drawn as a trace of its own; or the spectrum (FFT) of a trace, shown in a pane above the traces.
struct ScopeMath {
    enum class Op { Off, Add, Sub, Mul, Div, FFT, Formula };
    std::string name;               ///< "M1", "F1" for a spectrum: what the later ones, the cursors and measurements call it
    Op op = Op::Off;
    std::string a, b;               ///< the traces, probes or earlier maths ("" or one not there: the first and the second shown)
    std::string expr;               ///< Formula: of the traces' names, "2 * P1 - M1" (sim_expr.h's language)
    double vdiv = 0, pos = 0;       ///< its scale (0: automatic) and place, as a probe's
    bool shown = true;
    int window = 1;                 ///< the FFT's window, as fourier.h's Window: 0 rectangular, 1 Hann, 2 Hamming, 3 Blackman,
                                    ///< 4 Blackman-Harris, 5 flat top
    bool logFreq = true;            ///< the FFT's frequency axis in decades, else linear from 0
    bool operator==(const ScopeMath&) const = default;
};
inline constexpr size_t kMaxMaths = 8;
/// "op=fft a=P1 window=5": the op always, the rest when it differs from the default; "" when off.
std::string formatMath(const ScopeMath& m);
/// Reads them back; throws CircuitError naming what is wrong.
ScopeMath parseMath(const std::vector<std::string>& tokens);
/// The op's key in the file: "add", "sub", "mul", "div", "fft", "formula" ("" for Off), and the op of a key (Off: none).
const char* mathOpKey(ScopeMath::Op op);
ScopeMath::Op mathOpOf(const std::string& key);
/// The first of M1, M2 ... (F1, F2 ... for a spectrum) that neither these maths nor a name of `taken` has.
std::string freeMathName(const std::vector<ScopeMath>& maths, ScopeMath::Op op, const std::vector<std::string>& taken = {});

/// The scope's XY mode ("xy on [x=P1] [y=P2]" in the file, absent when off): one channel across, another up.
struct ScopeXY {
    bool on = false;
    std::string x, y;               ///< the probes ("" or one not there: the first and the second)
    bool operator==(const ScopeXY&) const = default;
};
std::string formatXY(const ScopeXY& xy);   ///< "on x=P1 y=P2"; "" when off
ScopeXY parseXY(const std::vector<std::string>& tokens);

/// One of the scope's automatic measurements ("measure KIND PROBE [PROBE2]" in the file).
struct ScopeMeasure {
    std::string kind;               ///< one of measureKinds(): "rise", "freq", ...
    std::string probe;              ///< the channel it measures
    std::string probe2;             ///< the second channel of delay and phase, else ""
    bool operator==(const ScopeMeasure&) const = default;
};
/// The keys of the measurements, in the order the Measure menu lists them; delay and phase take two probes.
const std::vector<std::string>& measureKinds();
inline bool measureTakesTwo(const std::string& kind) { return kind == "delay" || kind == "phase"; }
inline constexpr size_t kMaxMeasures = 8;

struct Schematic {
    std::string title;
    std::string description;        ///< what the circuit shows and what to try ("description" line, only when not empty)
    std::vector<Part> parts;
    std::vector<Wire> wires;
    double dt = 1e-6;               ///< simulation step
    double secondsPerDiv = 1e-3;    ///< scope time base
    ScopeTrigger trigger;
    std::vector<ScopeMeasure> measures;   ///< the scope's measurements, at most kMaxMeasures
    std::vector<ScopeMath> maths;     ///< the scope's math traces and spectra, at most kMaxMaths, each with its own name
    ScopeXY xy;                       ///< and its XY mode
    std::vector<Subcircuit> subckts;  ///< the definitions its X parts name, carried in the file so that it stands alone
    std::vector<Sheet> sheets;        ///< what its blocks hold ("sheet" lines: the parts and wires after one are that sheet's)
    std::vector<Analysis> analyses;   ///< the analyses the Simulate menu runs (sch_analysis.h), "analysis" lines in the file
    bool real = false;                ///< Real mode: R C L V I are built as real parts (real.h); "real on" in the file
    bool ghosts = false;              ///< Real mode: the scope also shows circuits with values spread by their tolerance; "ghosts on"
    std::vector<RealKind> realKinds;  ///< the real kinds it uses, carried in the file ("realkind" lines) like subckts
};
/// The scope's lines of the file: "trigger", "math" and "xy"; reads one into s (throws CircuitError).
bool isScopeLine(const std::string& key);
void readScopeLine(Schematic& s, const std::string& key, const std::vector<std::string>& kv);

/// Pin positions in the order of Component::nodes.  Offsets at rot 0:
///   two-terminal types: (-2,0) (2,0)      NPN / PNP / NMOS: (1,-2) (-2,0) (1,2)      OpAmp {out, in+, in-}: (3,0) (-3,1) (-3,-1)
///   Gate: (3,0) (-3,-1) (-3,1)   Inverter: (2,0) (-2,0)   DFF: (3,-1) (3,1) (-3,-1) (-3,1) (0,-3) (0,3), JKFF: the clock at (-3,0), k at (-3,1)
///   Clock: (2,0)   PWM {out, in}: (2,0) (-2,0)   MCU {out1..out4, in1..in4}: down the right at x 4, down the left at x -4, y -3 -1 1 3
///   X with n pins: the first (n+1)/2 down the left at x -3, the rest down the right at x 3, 2 apart, centred on y 0
///   an X drawn as an op-amp (isAmp) {in+, in-, v+, v-, out}: (-3,1) (-3,-1) (0,-2) (0,2) (3,0)
///   a block likewise, at x -5 and 5, with Part::left of them on the left
///   Ground, Probe, Label: (0,0)      Note: none
std::vector<Pt> pinPositions(const Part& p);

/// The nets of a bus name, "D[0..3]": D0 D1 D2 D3; empty for a plain name.  At most 64, numbers up to 999.
std::vector<std::string> busNets(const std::string& name);

/// Gives every block, in the main drawing and in the sheets, the pins its sheet's ports make (comp.nodes, left): the
/// ports whose tag points left down its left side, the others down its right, each from top to bottom.  An X part
/// gets the left of its definition (drawnLeft).
void refreshBlocks(Schematic& s);
/// How many of a definition's pins its box has on the left: its ".drawing left=N" line; -1 (the first half) without.
int drawnLeft(const Subcircuit& def);
/// The sheet of that name, null for none.
const Sheet* findSheet(const Schematic& s, const std::string& name);
/// True when `outer` is the sheet `inner` or holds it, at any depth.
bool sheetHolds(const Schematic& s, const std::string& outer, const std::string& inner);

/// "" when the text can name a net (1 to 40 letters, digits, _ + -; a bus ends in [0..7]), else a sentence saying why not.
std::string checkLabelName(const std::string& name);
/// A probe's scope channel, in its comp.params (only what differs from the default is kept): show 0/1 (1), vdiv volts per
/// division (0: automatic), pos the trace's offset in divisions (-8..8, 0), coupling 0 DC, 1 AC, 2 ground (0), invert 0/1
/// (0).  "" when the setting may have this value, else a sentence saying why not.
std::string probeSettingError(const std::string& name, double v);

struct Netlist {
    Circuit circuit;
    std::map<std::string, std::vector<std::string>> pinNodes;   ///< part id -> node of each pin (Ground and Probe included)
    std::map<std::string, std::string> probes;                  ///< probe id -> node
    std::vector<std::string> probeIds;                          ///< in part order, the main drawing's first; their colours follow it
    std::map<std::string, std::string> probeParts;              ///< current probes ("of=R1" on the probe, comp.model): probe id -> the part
    std::vector<std::string> warnings;                          ///< e.g. "R3 has an unconnected pin"; not fatal
};
/// Connection rules: pins at the same point connect; a pin anywhere on a wire connects; a wire end touching another wire anywhere connects;
/// two wires that merely cross do NOT connect; nets with labels of the same name connect.  Every Ground is node "0",
/// a labelled net is called by its label (the first label of it in part order).  A label "0" counts as a ground.  Throws CircuitError without a Ground or with duplicate ids.
Netlist buildNetlist(const Schematic& s);
/// The netlist as one sheet sees it: pinNodes and probes of the parts whose ids start with the prefix ("X1."), without it.
Netlist sheetView(const Netlist& n, const std::string& prefix);

/// Text file format, human-readable, first line "Melange 2"; each part line carries its type and every entry of comp.params by
/// name, so that load(save(s)) gives back every field exactly (the params maps compare equal).  Unknown types, unknown
/// parameter names and values that are not finite numbers are errors with a line number.
/// Files whose first line is "Melange 1" or "OhmBench 1" (every field of the old Component on each part line) still load:
/// each part keeps exactly those old fields that its type has as parameters ("phaseDeg" becomes "phase", "closed" 0 or 1).
std::string saveSchematic(const Schematic& s);
Schematic loadSchematic(const std::string& text);               ///< throws CircuitError with a line number for bad input, never crashes

/// The examples: .ohm files (examples/ in the source, sch_examples.cpp).  Each is ready to run: grounded, at least one probe,
/// sensible dt and time base, tidy layout without overlapping parts.  The key is the file's name without ".ohm" and
/// without a leading number ("01-rc-charge.ohm" is "rc-charge"); the group is its folder's name, likewise ("Filters");
/// the name is the file's title and the description its description line.
/// Keys that must exist: "rc-charge" "rlc-ringing" "half-wave" "bridge" "inverting-amp" "ce-amp" "astable" "buck" "sallen-key" "diode-clipper"
struct Example { std::string key, name, description, group; Schematic schematic; };
/// The examples in use: what addExamples added, in order.
const std::vector<Example>& examples();
/// An example from a file's text; relPath is its path below the examples folder with '/' ("01-Coils and capacitors/01-rc-charge.ohm"),
/// defaultGroup the group of a file that is in no folder.  Throws CircuitError when the text does not load.
Example exampleFromText(const std::string& relPath, const std::string& text, const std::string& defaultGroup);
/// The .ohm files in a folder and its folders, in path order; a file that cannot be read or does not load is a sentence in
/// warnings and is left out.  A folder that is not there gives nothing.
std::vector<Example> readExampleFolder(const std::string& folder, const std::string& defaultGroup, std::vector<std::string>& warnings);
/// Adds to the examples in use: one with the key of an example there takes its place, the others come at the end.
void addExamples(const std::vector<Example>& more);

}  // namespace ohm
