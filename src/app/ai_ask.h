// src/app/ai_ask.h - the menu AI's "Ask about this circuit" (ai_work.h): a talk about the circuit on the sheet.  Its
// state, the page and its buttons (ai_ask.cpp), and what is made of texts: the turns to send, the answer cleaned, the
// parts it names (ai_ask_talk.cpp).
#pragma once
#include <string>
#include <vector>

#include "ai_work.h"

namespace ohm {

/// A question and its answer.
struct AiAskRound {
    std::string question, selected;             ///< selected: "R1, C2", the parts selected as the page was opened, "" for none
    std::string circuit, now;                   ///< as it was then: the parts (aiCircuit), and the readings
    std::string answer;                         ///< cleaned; with its SET lines
    std::string shown;                          ///< ... for the page: without them, no word wider than the panel
    std::vector<std::string> parts;             ///< that it names
    bool moved = false;                         ///< the circuit was changed while the AI was answering
};

struct AiAskState {
    std::string typed;                          ///< what the box begins with: a question that has no answer yet
    std::vector<std::string> opened;            ///< the parts selected as the page was opened
    bool waiting = false;                       ///< next has no answer yet: it awaits a yes, is under way, or came to nothing
    AiAskRound next;
    std::vector<AiAskRound> rounds;             ///< oldest first
    /// The values the last answer proposes, against the document as it is now, and what Melange measured with them.
    std::vector<AiChange> changes;
    bool usable = false;                        ///< one of them can be made
    bool there = false;                         ///< all of those are in the circuit now
    bool tried = false;                         ///< ... by the button
    int structure = -1, value = -1;             ///< the document's revisions these are for
    int trialIn = 0;                            ///< frames until it is tried out: not at each notch of a wheel
    Job<AiTrial> before, after;
    std::vector<std::string> trial;             ///< what came of it, line by line
    bool fails = false;                         ///< it cannot run with them
};
AiFeature askFeature();

// ai_ask_talk.cpp
constexpr size_t kAskLetters = 90000;           ///< of all turns together, unless the last question alone is longer
constexpr size_t kAskRounds = 8;                ///< sent at most
/// The turns of the talk with `next` at its end: the oldest rounds are left out when they are too many or too long, and
/// the circuit goes along where it differs from the one before.  Empty (and a red message): the AI's words are missing.
std::vector<std::string> askTurns(App& a, const std::vector<AiAskRound>& rounds, const AiAskRound& next);
/// aiCircuit's words: the parts, and the rest (what the run reads now).
void askCircuit(App& a, std::string& circuit, std::string& now);
/// Text without what cannot be shown: broken UTF-8, control characters, marks that turn the writing around.
std::string askClean(const std::string& text, size_t most);
/// With spaces in words longer than the panel is wide.
std::string askBroken(const std::string& text);
/// The circuit's parts that a text names, in its order, at most 12.
std::vector<std::string> askParts(const Editor& e, const std::string& text);
/// An answer as a description of the circuit: one paragraph, whole sentences, about 400 letters at most.
std::string askDescription(const std::string& answer);
/// "R1", "R1 and C2", "R1, C2 and Q1".
std::string askList(const std::vector<std::string>& ids);
/// The trial's readings beside those without the changes.
std::vector<std::string> askTrial(const AiTrial& before, const AiTrial& after);
/// The talk for the clipboard.
std::string askCopy(const std::vector<AiAskRound>& rounds, const std::string& title);

}  // namespace ohm
