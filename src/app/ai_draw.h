// src/app/ai_draw.h - the menu AI's "Draw a circuit" (ai_work.h): its state, and what its files share.  The AI writes a
// SPICE netlist; ai_draw_read.cpp makes a drawing of it, ai_draw.cpp tries that out and sends the reasons back when it
// does not run, ai_draw_page.cpp shows it, ai_draw_apply.cpp opens it or puts it beside the drawing that is there.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "../core/library.h"
#include "ai_work.h"

namespace ohm {

/// A point of the circuit that the AI wants to be looked at: its line "PROBE: out moves 0 to 9".
struct DrawProbe {
    std::string node;                           ///< the deck's node; the part whose current it is
    bool current = false;
    int way = 0;                                ///< 1: it should move, 2: it should be steady, 0: not said
    bool ranged = false;
    double lo = 0, hi = 0;                      ///< what the AI expects there
    std::string id;                             ///< the probe in the drawing
};

/// An answer of the AI as a circuit.
struct AiDrawing {
    std::string answer;                         ///< as it came: it goes back with a further wish
    std::string title, about, sorry;            ///< sorry: why the AI says that it cannot be drawn
    Schematic sheet;
    int parts = 0;
    std::vector<DrawProbe> probes;
    std::vector<std::string> wrong;             ///< why it is not as wished, for the AI and for people
    std::vector<std::string> notes;             ///< what was guessed, taken from the library, or left out
    std::vector<std::string> readings;          ///< what Melange measured
    bool drawn = false;                         ///< the netlist was read, sheet has it
    bool runs = false;
    bool sure = true;                           ///< the measured values no longer changed, nor with a smaller step
    std::vector<std::string> pins;              ///< each chip's pins with their nodes, for the AI when it is wrong
};
/// What the trial makes of the drawing: its step, and the charge that its capacitors start with.
struct DrawTried {
    Schematic sheet;
    bool charged = false;
    bool sure = false;                          ///< it settled, and a smaller step measured the same
};
struct DrawPreview;                             ///< ai_draw_apply.cpp

struct AiDrawState {
    std::string wish, change;                   ///< the boxes
    bool engineer = false;                      ///< as an engineer would build it, else simple and easy to follow
    std::string asked;                          ///< the wish that is being drawn, or was
    std::vector<std::string> talk;              ///< the question, and with a further wish: the answer it changes, the wish
    int round = 0;                              ///< of kDrawRounds, 0: nothing was asked yet
    bool waiting = false;                       ///< for the AI's answer
    std::string host;                           ///< who the person agreed to ask, for all rounds
    AiDrawing now;                              ///< being tried out ...
    Job<AiTrial> trial;
    std::shared_ptr<DrawTried> tried;           ///< ... the worker's until the trial is done
    AiDrawing last;                             ///< what the page shows
    bool shown = false;
    std::vector<std::string> tries;             ///< why the rounds before the last failed
    std::string placed;                         ///< what became of it: "Opened.", "Added."
    int documents = 0;                          ///< counts the documents opened
    std::shared_ptr<const DrawPreview> preview;
};
AiFeature drawFeature();

inline constexpr int kDrawRounds = 3;
inline constexpr size_t kMostWish = 1500;       ///< letters

/// The answer read and drawn: nothing in it is trusted, no file is read for it.  Never throws.
AiDrawing readDrawing(const std::string& answer, const Library& lib);
/// As a person would leave it (ai_draw_tidy.cpp).
void tidyDrawing(Schematic& s, const std::vector<DrawProbe>& probes);
void plainNames(Schematic& s, std::string& about);
/// Runs it until it is settled (ai_draw_try.cpp).
AiTrial tryDrawing(DrawTried& d, const std::atomic<bool>* cancel);
/// What the trial says about it: its readings, and more reasons in wrong.
void judgeDrawing(AiDrawing& d, const AiTrial& t);
/// Melange's parts for the AI, each group with its pins; at most so many letters.
std::string drawParts(const Library& lib, size_t most);

void drawPage(PageRows& p, const UiState& s, const Editor& e);
std::shared_ptr<const DrawPreview> drawPreview(const Schematic& s, const UiState& like);
void drawPreviewRow(PageRows& p, const std::shared_ptr<const DrawPreview>& v);
void drawOpen(App& a);                          ///< as a new circuit
void drawAdd(App& a);                           ///< beside what is on the sheet
/// `more` put beside `base`: its names that are taken there get other ones, in its formulas too.
Schematic drawingBeside(const Schematic& base, const Schematic& more);

}  // namespace ohm
