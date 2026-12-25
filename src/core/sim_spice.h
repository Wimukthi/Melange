// src/core/sim_spice.h - the inside of the SPICE reader: the shared parsing helpers and the deck
// builder that sim_spice.cpp, sim_spice_elements.cpp and sim_spice_dot.cpp work with.  Internal
// to the simulator core.
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>
#include "spice.h"

namespace ohm {

std::string spiceLower(const std::string& s);
/// A .model line without the parameters that the reader does not know, whose names go to `ignored`: a vendor's library
/// is better read in part than not at all.
std::string spiceTidyModel(const std::string& line, std::vector<std::string>& ignored);
std::string spiceTrim(const std::string& s);
bool spiceStartsWith(const std::string& s, const std::string& p);

/// A SPICE number: [sign] digits [. digits] [e [sign] digits] [suffix]; the suffixes f p n u m k
/// meg g t mil are case-insensitive, so "M" and "m" are milli and "MEG" is mega.  Letters after
/// the number or the suffix are ignored ("10uF", "1kOhm", "4p7").  False for anything else.
bool spiceNumber(const std::string& word, double& out);

/// The words inside a "name(...)" token, or false when the token has no closing parenthesis.
bool spiceParenContents(const std::string& tok, std::vector<std::string>& out);

/// One logical line: its text and the number of its first physical line.
struct SpiceLogical {
    int number;
    std::string text;
};

/// The reader's state across the lines: the deck being built, the models, and the checks that
/// happen once every line is read.
struct SpiceDeckBuilder {
    SpiceDeck deck;

    struct ModelDef {
        std::string type;
        std::map<std::string, double> params;
    };
    std::map<std::string, ModelDef> models;  ///< by model name, lower case

    std::vector<std::string> ids;  ///< every part id, for the "a name used twice" check

    /// A D, Q or M element waiting for its model.
    struct Pending {
        size_t comp;
        char letter;
        std::string model;
        int line;
        std::vector<std::pair<std::string, double>> inst;   ///< M: w l ad as pd ps, as given
    };
    std::vector<Pending> pending;
    std::vector<int> compLines;  ///< the line of every component, for the error messages

    std::string acSource;  ///< the part marked AC, "" when none is
    std::vector<std::string> programs;   ///< the programs of the logic blocks (U lines), which a U line names as program=#k
    std::map<std::string, std::string> micros;   ///< .program lines: the instance ("x1", "x1.x2") and what its microcontroller runs
    std::string dir;       ///< the deck's folder, for PWL FILE=
    std::vector<size_t> pulseDefaults;   ///< the PULSE sources whose left-out TR TF PW PER come from the .tran (finish())
    double tnom = 27;      ///< .options tnom: the TNOM of every model that gives none
    bool gear = false;     ///< .options method=gear: every .tran integrates with Gear-2

    using Scope = std::map<std::string, double>;
    Scope params;                          ///< .param values given from outside (stepping); they replace the deck's
    std::set<std::string> globalParams;    ///< the names of the deck's top-level .param lines
    std::vector<int> stepLines;            ///< the line of every .step axis, for the checks of finish()

    /// A .dc or .ac line whose source is checked once every part is known.
    struct SrcRef {
        size_t analysis;
        int line;
        bool needAc;  ///< true: the source must carry an AC mark
    };
    std::vector<SrcRef> srcRefs;

    /// Throws CircuitError "line N: ..." naming what is wrong or not supported yet.
    static void fail(int line, const std::string& what);

    /// The SPICE number in a token, or a CircuitError naming the token.
    std::set<std::string> resistorModels;   ///< the names of the .model lines of type R
    double number(const std::string& tok, int line, const std::string& who);

    /// Adds a component, checking that its id is new; returns its index.
    size_t addComponent(Component comp, int line);

    /// The finished deck: the models resolved, the sources of the .dc and .ac lines checked, every
    /// component checked.  Throws CircuitError for anything the subset does not allow.
    SpiceDeck finish();
};

// --- sim_spice_lines.cpp: the text as lines and tokens, and the files .include and .lib bring in.

/// The logical lines of a text; the first one goes to *title when title is not null.
std::vector<SpiceLogical> spiceLogicalLines(const std::string& text, std::string* title);
/// Puts the functions of .func lines in where they are used and takes those lines out (sim_spice_func.cpp); a .func that is
/// written wrong stays, for the reader to complain about.  spiceLogicalLines does it.
void spiceUseFunctions(std::vector<SpiceLogical>& lines);
/// A microcontroller's program as one word of a line, ".program x1 68656c6c6f": in a file it is a comment, "*.program X1"
/// and its lines after it with "*|" before them.
std::string spiceHex(const std::string& s);
std::string spiceUnhex(const std::string& s);
/// The tokens of a lower-case line; a parenthesised group ("sin(...)", "npn(...)") stays one token.
std::vector<std::string> spiceTokens(const std::string& low);
std::string spiceReadFile(const std::string& path, int line);              ///< throws "line N: cannot read"
std::string spiceResolve(const std::string& name, const std::string& dir);  ///< a (quoted) file name against a folder
std::string spiceDirOf(const std::string& path);
/// The lines between ".lib section" and ".endl"; throws when there is no such section.
std::vector<SpiceLogical> spiceLibSection(const std::vector<SpiceLogical>& lines, const std::string& section, int line);
/// A name as SPICE can say it: letters, digits, _ and '.', the others made _.
std::string spiceName(const std::string& s);
/// A program as .code lines: a ; begins a comment in SPICE, so each statement gets a line of its own.
std::string spiceProgram(const std::string& text);
/// The parts of a circuit as lines, with a .model for each semiconductor.  `own`: for Melange itself, the digital parts as
/// they are; else those SPICE has no word for throw.  `parts` and `nodes` get the names it gave; nodes in it already keep theirs.
std::string writeSpiceParts(const Circuit& c, const std::string& acSource, bool own, std::map<std::string, std::string>& parts, std::map<std::string, std::string>& nodes);
std::string spiceFmt(double v);                                            ///< the shortest exact text
std::string spiceTightEquals(const std::string& s);                        ///< "a = 1" -> "a=1"
std::string spiceJoin(const std::vector<std::string>& t, size_t from = 0);
std::vector<std::string> spiceSplitPairs(const std::vector<std::string>& t);   ///< "(3,0)" -> "3" "0"
/// A PULSE (pulse) or PWL source that is one of Melange's waves: a square PULSE, a repeating (R=0) triangle PWL.
bool spiceWaveOf(bool pulse, const std::vector<double>& v, bool repeats, Wave& w);
/// SPICE's POLY polynomial of the controls x as an expression: p0 + p1 x1 + ... + p11 x1^2 + p12 x1 x2 + ...
std::string spicePoly(const std::vector<std::string>& x, const std::vector<double>& coef);

// --- sim_spice_subckt.cpp

/// The deck's lines with .include and .lib files spliced in (relative to dir), .param and {expressions} evaluated
/// and every X line replaced by its subcircuit's lines, renamed (node x1.n, part r.x1.r1, model x1.m).
std::vector<SpiceLogical> spiceExpand(SpiceDeckBuilder& b, const std::vector<SpiceLogical>& lines, const std::string& dir);

/// A .step line, and an axis of .step or a .temp list added to the deck (at most three).
void spiceStepLine(SpiceDeckBuilder& b, const std::vector<std::string>& tokens, int line);
void spiceAddStep(SpiceDeckBuilder& b, const StepAxis& ax, int line);

/// One element line (R C L V I D Q M); throws on anything the subset does not allow.
void spiceElement(SpiceDeckBuilder& b, const std::vector<std::string>& tokens, int line);
void spiceCable(SpiceDeckBuilder& b, const std::vector<std::string>& tokens, int line);   ///< T and O
void spiceLogicElement(SpiceDeckBuilder& b, const std::vector<std::string>& tokens, int line);
/// Where a U line's nodes end: at the word logic, or at the name of one of Melange's own digital parts (gate inverter dff
/// jkff clock pwm mcu), the last word that is not name=value; the line's end without one.  `type`: the part's type.
size_t spiceLogicWord(const std::vector<std::string>& tokens, std::string* type = nullptr);

/// One dot line; true when the deck ends there (.end).
bool spiceDotLine(SpiceDeckBuilder& b, const std::vector<std::string>& tokens, int line);
/// .four .noise .tf .sens (sim_spice_dot_out.cpp): true when the line was one of those.
bool spiceOutputLine(SpiceDeckBuilder& b, const std::vector<std::string>& tokens, int line);

/// An element line as LTspice writes it, as lines that the reader knows: itself, mostly (sim_spice_ltspice.cpp).
std::vector<std::vector<std::string>> spiceDialect(const std::vector<std::string>& tokens, int line);
/// A diode whose model is LTspice's ideal one (RON ROFF VFWD VREV) becomes a B source; false for any other.
/// The area of a D or Q element: its currents and capacitances times it, its resistances divided by it.
void spiceLine(const SpiceDeckBuilder::Pending& pe, const SpiceDeckBuilder::ModelDef& md, Component& comp);   ///< an O element with its LTRA model
void spiceArea(const SpiceDeckBuilder::Pending& pe, Component& comp);
bool spiceIdealDiode(const SpiceDeckBuilder::ModelDef& md, Component& comp);

/// i(R1) in an expression becomes v(a,b)/R, i(B1) of a current source B1 (a switch too) its expression.
void spiceCurrents(std::vector<Component>& all);

/// A MOSFET whose .model is a VDMOS: the part's type and parameters; and the keys such a model has (sim_spice_vdmos.cpp).
void spiceVdmos(const SpiceDeckBuilder::Pending& pe, const SpiceDeckBuilder::ModelDef& md, Component& comp);
const std::vector<std::string>& spiceVdmosKeys();
/// A switch S or W, whose expr is its control, with its model SW or CSW: the B source of its conductance (sim_spice_vdmos.cpp).
void spiceSwitch(SpiceDeckBuilder& b, const SpiceDeckBuilder::Pending& pe, const SpiceDeckBuilder::ModelDef& md, Component& comp);

}  // namespace ohm