// src/app/ai_write.h - the menu AI's "Write it for me" (ai_work.h): from a wish in words the AI writes a formula of the
// live scope, a microcontroller's program in C, a B source's expression or a source's PWL points.  Melange reads it with its
// own parsers and tries it on a copy of the circuit before a person sees it.  ai_write.cpp: the questions and the trials;
// ai_write_page.cpp: the page; ai_write_text.cpp: what an answer holds, and its check;
// ai_write_place.cpp: the place it goes to.
#pragma once
#include <string>
#include <utility>
#include <vector>

#include "ai_work.h"

namespace ohm {

enum class AiWriteKind { Formula, Program, Expression, Waveform };
inline constexpr int kWriteQuestions = 3;       ///< for one wish at most: the first, and what did not work told back

struct AiWriteState {
    AiWriteKind kind = AiWriteKind::Formula;
    std::string part;                           ///< whose text it is, with the blocks it is in: "U1", "X1.B2"; "": the first
    std::string wish, change;                   ///< what the person wrote
    std::vector<std::string> turns;             ///< the talk so far, the question first
    int asked = 0;                              ///< the questions sent for this wish
    std::string text, says;                     ///< the AI's, for `kind` and `part`
    bool repeat = false;                        ///< Waveform: from its start again
    double watch = 0;                           ///< the seconds that show whether it works, 0: not said
    std::string problem;                        ///< why it does not work, "" when it does
    std::string cannot;                         ///< the AI says that it cannot be
    std::vector<std::string> numbers;           ///< what Melange measured
    bool ready = false, used = false;           ///< it may be used; it is in its place
    bool trying = false;
    std::vector<std::pair<std::string, std::string>> spots;   ///< the trial's own probes, and what each is called on the page
    Job<AiTrial> before, after;                 ///< the circuit as it is, and with the text
    int frame = 0;                              ///< counts to the next look at what a formula gives
};

/// An answer taken apart: the blocks of text it offers, and the lines around them.
struct AiWritten {
    std::vector<std::string> texts;
    std::string says, cannot;
    bool repeat = false;
    double watch = 0;
};
AiWritten aiWritten(const std::string& answer);

/// Names a text may use, each with the one Melange knows it by: Formula: the scope's traces; Expression: nets, probes and pins, and
/// after "i:" the parts whose current can be read.
using AiNames = std::vector<std::pair<std::string, std::string>>;
/// Reads the text with the parser it is for and brings it into the form it is kept in; "" or a sentence saying what is wrong.
/// chip: Program: the description of the microcontroller (AiPlace::chip).
std::string aiWriteProblem(AiWriteKind k, std::string& text, const AiNames& names, const std::string& chip = {});

/// Where the text goes, for the AI and for the check.
struct AiPlace {
    AiNames names;
    std::string about;                          ///< the traces, the pins or the nets in words
    std::string problem;                        ///< there is no such place
    std::string chip;                           ///< Program: the microcontroller's description (circuit.h's microCode)
    std::vector<std::pair<size_t, std::string>> pins;   ///< ... its pins with something on them, and what they are called: "D13"
};
AiPlace aiPlace(const App& a, AiWriteKind k, const std::string& part);

/// The parts of the sheet shown that take such a text, by their full names.
std::vector<std::string> aiWriteParts(const Editor& e, AiWriteKind k);
/// The part of that full name in the document, null for none; list: the parts of its sheet.
Part* aiWritePart(Schematic& s, const std::string& full, std::vector<Part>** list = nullptr);
/// The document with the text in that part; false: the part is gone.
bool aiWriteInto(Schematic& s, AiWriteKind k, const std::string& full, const std::string& text, bool repeat);
/// ... prepared for a trial: probes at the part's pins (AiWriteState::spots; pins: AiPlace's), and a time base that shows the first `seconds`.
void aiWriteTrial(Schematic& s, AiWriteKind k, const std::string& full, const std::vector<std::pair<size_t, std::string>>& pins, double seconds, std::vector<std::pair<std::string, std::string>>& spots);
/// The seconds to look at: what the waveform lasts, what the AI said, or what the scope shows.
double aiWriteWatch(const AiWriteState& w, double shown);

/// The part chosen, or the first there is; "" for a formula.
std::string aiWriteFor(const AiWriteState& w, const Editor& e);
void aiWritePage(PageRows& p, const UiState& s, const Editor& e, const Engine& g);
bool aiWriteBox(const App& a, const std::string& what, EditHelp& h, std::string& now);

AiFeature writeFeature();

}  // namespace ohm
