// src/app/assist.h - the drawing assistant: marks on parts with something wrong and light-bulb fixes that were tried out
// first, what a part does here, and what can come next at the end of a wire.  Its knowledge is lib/Hints.txt
// (sch_hints.h); no AI is involved, and nothing leaves the computer.
//   assist.cpp       what is known about the drawing now, kept in step with it (FrameDesk::assistTick)
//   assist_try.cpp   a fix done on a copy, and both run
//   assist_next.cpp  the next part, put at the end of a wire
//   assist_block.cpp ready-made blocks from lib/Blocks.txt: found in the part search, placed as one piece
//   assist_card.cpp  the card: what it says and where everything in it is
//   assist_act.cpp   clicks, keys and commands
#pragma once
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "../core/jobs.h"
#include "../core/sch_blocks.h"
#include "../core/sch_hints.h"
#include "editor.h"
#include "ui_parts.h"

namespace ohm {

struct UiState;
inline constexpr char kPlaceBlock[] = "block:";

/// How much the assistant says (Settings::helpLevel).
enum class HelpLevel { Learning, Normal, Quiet };

/// Something wrong with a part.
struct AssistMark {
    std::string id;                             ///< the same for the same trouble at the same parts
    std::string part, text, title;
    HintLevel level = HintLevel::Advice;
    int found = -1;                             ///< the rule's: an index into AssistState::found; -1: the simulator's own message
};

/// Parts and wires that are not there yet, drawn faintly.
struct AssistGhost {
    std::vector<Part> parts;
    std::vector<Wire> wires;
    bool there() const { return !parts.empty() || !wires.empty(); }
};

/// A fix, done on a copy.  Read it only once its job is done.
struct AssistTrial {
    std::string error;                          ///< why it cannot be done, "" when it can
    Schematic after;
    bool good = false;                          ///< the trouble is gone and nothing new is wrong
    std::string says;                           ///< "tested: current through D1 9.2 A -> 10 mA"
};
/// Does the lines on a copy of the circuit (names as in the whole document).
AssistTrial assistDo(const Schematic& before, const Library& library, const std::vector<std::string>& lines);
/// ... and runs both, comparing what the rule measures.  `mark`: the rule's key and part, which should be gone.
AssistTrial assistTry(const Schematic& before, const HintBook& book, const Library& library, const std::string& prefix,
                      const HintFound& mark, size_t fix, const RunControl& control);

/// Where a wire was let go: the free end, the pin its net comes from, and the way it was pulled (one step).
struct AssistEnd {
    HintPin from;
    std::string prefix;                         ///< of the sheet shown
    Pt at, way{ 1, 0 };
    Schematic before;                           ///< the document without that wire
    bool wire = false;                          ///< a wire was pulled; false: at the pin itself
};
/// One thing that can come next.
struct AssistNext {
    HintFound found;
    size_t fix = 0;
    Schematic after;                            ///< the document with it
    AssistGhost ghost;
};
/// The document with a pull's steps done at that end; the sheet shown has the name `sheet` ("" the main drawing).  An
/// empty title in error when it worked.
Schematic assistPut(const Schematic& now, const Library& library, const std::string& sheet, const AssistEnd& end,
                    const std::vector<std::string>& steps, std::string& error);
/// A new part as the palette makes it, at 0, 0, with its value or model; false with the reason when it cannot be.
bool assistMake(Part& out, bool real, const Library& library, const std::string& type, const std::string& what, std::string& error);
/// The parts and wires of a block's lines ("R 0 2 1 10k", "WIRE 0 0 4 0"), with the definitions they need.
Schematic assistBlock(const std::vector<std::string>& lines, bool real, const Library& library, std::string& error);
/// What is new on a sheet.
AssistGhost assistNew(const Schematic& before, const Schematic& after, const std::string& sheet);

struct AssistRow {
    enum class Tone { Plain, Good, Bad } tone = Tone::Plain;
    std::string label, note, cmd;
    bool enabled = true;
};

struct AssistCard {
    enum class What { None, Mark, About, Next } what = What::None;
    std::string part;                           ///< the part it is about
    std::string mark;                           ///< AssistMark::id
    int hot = -1;                               ///< the row chosen with the arrow keys or under the mouse
    bool why = false;                           ///< the explanation is unfolded
    AssistEnd end;
    std::vector<AssistNext> next;
    bool open() const { return what != What::None; }
};

struct AssistState {
    std::shared_ptr<const HintBook> book;       ///< read at the first tick
    std::shared_ptr<const BlockBook> blocks;    ///< read at the first search
    Schematic block;                            ///< the block being placed (UiState::placeModel is kPlaceBlock)
    std::string blockTitle;
    bool blockAlone = false;                    ///< on an empty sheet: with its sources, and the scope set for it
    double blockTime = 0;                       ///< BlockFound::time
    std::vector<HintFound> found;               ///< on the sheet shown
    std::vector<AssistMark> marks;              ///< those shown now
    int structure = -1, value = -1;             ///< the document's revisions `found` is for
    std::string prefix;
    std::shared_ptr<std::vector<HintFound>> looked;   ///< being found in the background for the drawing as it is now
    Job<bool> looking;
    bool due = false;                           ///< the drawing changed since `found`
    double quiet = 0;                           ///< seconds since the drawing changed
    std::set<std::string> seen;                 ///< marks that were shown before the last change: they do not wait again
    std::set<std::string> hidden;               ///< marks the person does not want in this circuit
    struct Trying {
        std::string mark;
        size_t fix = 0;
        std::shared_ptr<AssistTrial> trial;
        Job<bool> job;
    };
    std::vector<Trying> trials;
    AssistCard card;
    AssistGhost ghost;                          ///< what the chosen row would add

    const AssistMark* markOf(const std::string& part) const;
    const AssistMark* mark(const std::string& id) const;
    const Trying* trying(const std::string& mark, size_t fix) const;
    /// The first rule that says what the part does here.
    const HintFound* aboutOf(const std::string& part) const;
};

/// The card, laid out.
struct AssistGeom {
    struct Line { std::string text; float y = 0; int tone = 0; };   ///< 0 text, 1 dim, 2 a mistake, 3 advice, 4 the formula
    Rc card;
    std::string title;
    std::vector<Line> lines;
    std::vector<std::pair<Rc, AssistRow>> rows;
};
AssistGeom assistGeom(const UiState& s, const Editor& e);
/// What resting on a part shows; no card (its width is 0) when there is nothing to say.
AssistGeom assistHover(const UiState& s, const Editor& e);
/// The light bulb of a marked part.
Rc assistBulb(const UiState& s, const Part& p);
/// How often the person accepted a rule's tip; after a few times it is said more briefly.
int assistTimes(const UiState& s, const std::string& rule);
void assistCount(UiState& s, const std::string& rule);
bool assistOff(const UiState& s, const std::string& rule);   ///< "Never show this tip"
/// What the value being typed would do ("About 9 mA through D1"), "" when no rule knows.
std::string assistTyped(const UiState& s, const Editor& e, int part, const std::string& key, const std::string& text, bool& wrong);

}  // namespace ohm
