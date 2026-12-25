// src/core/sch_deck.h - drawings and netlists of SPICE programs as Melange schematics: LTspice's drawings (.asc) and
// netlists (.cir .net .sp).  What a drawing uses - symbols, models, subcircuits - is looked for beside it, then in
// LTspice's own folder, then in Melange's library; the subcircuits and models found go into the schematic, which needs
// none of these files any more.
#pragma once
#include "sch_kicad.h"

namespace ohm {

/// Where LTspice keeps its files, and Melange's own list of LTspice's usual symbols.
struct LtspiceFiles {
    std::vector<std::string> folders;   ///< each holds sym, sub and cmp
    std::string symbols;                ///< a file of symbols, each after a line "SYMBOL name"
};
const LtspiceFiles& ltspiceFiles();
void setLtspiceFiles(LtspiceFiles f);

KicadImport importLtspice(const std::string& path, const Library& lib);   ///< throws CircuitError
KicadImport importNetlist(const std::string& path, const Library& lib);
/// The same of a text.  folder: where the files it names are; "": it is a stranger's, and no file is read for it.
KicadImport importNetlistText(std::string text, const std::string& folder, const std::string& name, const Library& lib);

namespace deck {

// sch_deck_files.cpp
/// A file's text as UTF-8, whatever LTspice wrote it in, its micro signs as u; false when it cannot be read.
bool readText(const std::string& path, std::string& out);
std::string lower(const std::string& s);
std::string joinPath(const std::string& dir, const std::string& name);
std::string folderOf(const std::string& path);
std::string stemOf(const std::string& path);
bool fileThere(const std::string& path);
/// The .asy files below LTspice's sym folders, by their names in lower case without ".asy".
const std::map<std::string, std::string>& symbolIndex();
/// A model in LTspice's own model files, as a .model line; "" when none has it.
std::string ltspiceModel(const std::string& name);

/// The definitions of subcircuits, from texts and files.
class Definitions {
public:
    std::string dir;                        ///< the drawing's folder
    std::string text;                       ///< the deck's own .subckt, .model and .param lines
    std::vector<std::string> files;         ///< of its .lib and .include lines

    /// The one of that name; `file`: where it should be.  A parameter given that the definition has no default for gets
    /// the value given as one.  Null when there is none, or it cannot be read: then why() says so, or is "".
    const Subcircuit* find(const std::string& name, const std::string& file, const std::map<std::string, std::string>& params);
    /// The .model line of that name in the deck's files; "" for none.
    std::string model(const std::string& name);
    const std::string& why() const { return why_; }

private:
    const std::string* text_of(const std::string& path);
    std::map<std::string, Subcircuit> known_;
    std::map<std::string, std::string> texts_;
    std::string why_;
};

/// An element of a deck: its line, and where its nodes are.
struct Item {
    struct Pin { std::string node; kicad::Placed::Use use; };
    std::string ref;                        ///< the part's name as its drawing writes it: "R1"
    std::string line;                       ///< as SPICE writes it: "R1 in out 1k"
    std::vector<Pin> pins;                  ///< in the order of its line; the nodes in lower case
    kicad::Symbol symbol;                   ///< its scope and place; for an X the pin names, to find a part by
    std::vector<std::pair<long long, long long>> shape;   ///< X: where its symbol has the pins, before it is turned
    std::string file;                       ///< X: the file its definition should be in
};

/// Reads the elements and directives of a deck into Melange's parts.
class Reader {
public:
    Reader(kicad::Design& design, std::string folder, const Library& library) : d(design), lib(library) { defs_.dir = std::move(folder); }

    void directive(const std::string& text, int scope = 0, kicad::At at = {});   ///< one or more lines: .model .param .tran K1 ...
    void add(Item item) { items_.push_back(std::move(item)); }
    int net(const std::string& name);       ///< the net of a deck's node, made when it is new
    kicad::Parts parts(std::vector<Analysis>& analyses);   ///< everything read: the parts, the analyses

    kicad::Design& d;
    const Library& lib;
    std::vector<std::string> notes;
    bool named = false;                     ///< a net has the name of its node, unless that is a letter, a number or n and a number

private:
    friend class Placer;                    // sch_deck_parts.cpp
    struct Line { std::string text; size_t item = SIZE_MAX; int weak = 0; };
    std::vector<Line> deckLines();
    void modelLines(std::vector<Line>& lines);
    void refuse(Line& l, const std::string& why);

    std::map<std::string, int> nets_;       ///< a deck's node, lower case -> its net
    std::vector<Item> items_;
    std::vector<std::string> lines_;        ///< the directives for the SPICE reader
    Definitions defs_;
    std::map<std::string, std::string> programs_;   ///< of the microcontrollers, by the instance's name
    std::map<std::string, double> params_;  ///< the deck's .param values
    std::map<std::string, LibraryModel> bound_;   ///< a model taken from Melange's library, by its name in the deck
    std::map<std::string, std::string> models_;   ///< the models that LTspice's files gave: the names they have there
    std::map<std::string, std::string> stepped_;  ///< a stepped parameter -> its first value
    StepOver step_;                         ///< the first .step that Melange can take over; part: the deck's name
    std::string stepParam_;                 ///< its .param, whose part is still to be found
    void readStep(const std::vector<std::string>& t);   ///< sch_deck_step.cpp: a .step line
    void placeStep();                       ///< the part whose value is the stepped .param; none: noted
    std::set<std::string> ignored_, generic_;
    std::vector<std::string> left_;         ///< "U1 (LT1234: why)"
    int depth_ = 0;                         ///< inside .subckt
};

// sch_ltspice_sym.cpp
/// A symbol: where its pins are, in LTspice's units, and its attributes.
struct Shape {
    struct Pin { long long x = 0, y = 0; int order = 0; std::string name; };
    std::vector<Pin> pins;
    std::map<std::string, std::string> attrs;
    bool block = false;                 ///< stands for a drawing
};
std::vector<std::string> linesOf(const std::string& text);
/// The words of a line; the last of `most` takes the rest.
std::vector<std::string> wordsOf(const std::string& line, size_t most);
long long num(const std::string& s);

/// The symbols by name: beside the drawing, in LTspice's folders, in Melange's own list.
class Shapes {
public:
    const Shape* find(const std::string& dir, const std::string& name);   ///< null when there is none

private:
    std::map<std::string, Shape> shapes_;
    std::map<std::string, std::string> own_;   ///< Melange's list
    bool ownRead_ = false;
};

/// The names that expressions and analyses read: the deck's nodes become the drawing's labels, its parts their ids; a net that
/// is read gets a label.  `nets`: a deck's node -> its net; `places`: a deck's part -> its place in parts.placed.
void rename(kicad::Design& d, kicad::Parts& parts, const std::map<std::string, int>& nets, const std::map<std::string, size_t>& places, std::vector<Analysis>& analyses);

/// The pins of a symbol in the order of Melange's block: the left half of them from top to bottom, then the right half.
std::vector<size_t> sides(const std::vector<std::pair<long long, long long>>& at);
/// The pins of an op-amp's symbol in the order in+ in- v+ v- out; empty when it is none.
std::vector<size_t> amplifier(const kicad::Symbol& s);
/// A definition with its pins in another order: the new first one is the old order[0].
Subcircuit reordered(const Subcircuit& s, const std::vector<size_t>& order);

/// The deck's parts with places: from a .cir, which has none (sch_deck_place.cpp).
void arrange(kicad::Design& d, kicad::Parts& p);

}  // namespace deck
}  // namespace ohm
