// src/app/ai_tip.h - the menu AI's "Teach Melange a tip" (ai_work.h): from a wish in words the AI drafts one rule of the
// drawing assistant (assist.h, the language of lib/Hints.txt).  Melange reads it, tries it on every example and on the
// circuit of the sheet, and tells the AI what is wrong; the person reads the result and keeps it, or not.  A kept rule is
// a file in Documents\Melange\Hints and works from then on without any AI.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "ai_work.h"
#include "../core/sch_hints.h"

namespace ohm {

inline constexpr int kTipQuestions = 3;         ///< for one wish at most: the first, and what did not work told back

/// What came of trying a rule.
struct AiTipCheck {
    std::string key, name;
    std::string problem;                        ///< why it cannot be used, "" when it can
    std::vector<std::string> lines;             ///< what it does, for people
};
/// Reads and tries the text of one rule: `lib` is the assistant's own file, `here` the circuit of the sheet.
AiTipCheck aiTipCheck(const std::string& text, const std::string& lib, const Library& library, const Schematic& here, const std::string& prefix, const RunControl& control);
/// The part of lib/Hints.txt that explains the language and names the kinds of parts.
std::string aiTipLanguage(const std::string& lib);

struct AiTipState {
    std::string wish, change;                   ///< what the person wrote
    std::vector<std::string> turns;             ///< the talk so far, the question first
    int asked = 0;
    std::string text, says, cannot;             ///< the AI's
    std::shared_ptr<AiTipCheck> check;          ///< filled in the background
    Job<bool> job;
    bool trying = false, used = false;
};
AiFeature tipFeature();

}  // namespace ohm
