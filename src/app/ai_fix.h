// src/app/ai_fix.h - the menu AI's "Fix a problem" (ai_work.h): its state.  The AI says what is wrong with the circuit
// and proposes a repair in lines Melange reads (ai_fix_lines.h); Melange does them on a copy and runs it
// (ai_fix_try.h) before the person sees the repair and takes it.  A repair that does not cure is sent back once by itself.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "ai_fix_try.h"
#include "ai_work.h"

namespace ohm {

struct AiFixAnswer {
    std::string prose;                          ///< the AI's words, without the lines
    std::shared_ptr<FixTrial> trial;            ///< null: it proposes no repair
};

struct AiFixState {
    std::vector<FixProblem> now;                ///< what is wrong with the circuit as it is, kept in step (tick)
    std::string chosen;                         ///< the key of the one to ask about, "" all of them, "other": typed
    std::string typed;                          ///< what the person wrote
    std::string selected;                       ///< the parts that were selected when the page was opened

    std::string about;                          ///< what was asked, for people
    std::string words;                          ///< the question that waits for its answer
    std::vector<std::string> talk;              ///< the questions answered and their answers
    std::shared_ptr<FixTrial> plan;             ///< the circuit asked about and what should be cured; copied for each trial
    std::string base;                           ///< that circuit as text
    int round = 0;                              ///< of the one or two questions one press of a button may send
    std::vector<AiFixAnswer> answers;           ///< of that press
    int best = -1;                              ///< the one shown
    std::vector<int> looking;                   ///< the parts "Show me where" selected, until the selection changes
    Job<bool> job;                              ///< the trial of the newest

    int seenStructure = -1, seenValue = -1;     ///< the revisions of the drawing that `fits` is about
    enum class Fits { Yes, Made, No } fits = Fits::Yes;   ///< the drawing is the one asked about, the repaired one, another
    const AiFixAnswer* shown() const { return best >= 0 && best < static_cast<int>(answers.size()) ? &answers[static_cast<size_t>(best)] : nullptr; }
};
AiFeature fixFeature();
void fixPage(PageRows& p, const UiState& s, const Editor& e, const Engine& g);   ///< ai_fix_page.cpp

}  // namespace ohm
