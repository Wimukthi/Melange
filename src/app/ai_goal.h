// src/app/ai_goal.h - the menu AI's "Reach a goal" (ai_work.h): its state.  The person says what the circuit should do; the AI
// says how to measure that (ai_goal_check.h) and proposes values; Melange measures them on a copy in the background and,
// when they miss, asks again with the numbers (ai_goal_run.cpp).  The page is ai_goal.cpp.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "ai_goal_check.h"
#include "ai_work.h"

namespace ohm {

inline constexpr int kGoalRounds = 4;           ///< questions for one press of "Find values"

/// Values and what the circuit does with them.
struct GoalTry {
    std::vector<AiChange> changes;              ///< from the drawing's; empty: as it is drawn
    GoalRun run;
    std::string says;                           ///< the AI's reason
    int round = 0;                              ///< 0: none yet
};
/// What a job in the background brings.
struct GoalWork {
    GoalRun before, after;
    std::vector<AiChange> changes;              ///< of after: rounding to standard values makes its own
};

struct AiGoalState {
    std::string typed;                          ///< the goal, as the person wrote it
    std::vector<std::string> wishes;            ///< "but keep C1"
    std::map<std::string, bool> pick;           ///< may this part change: only those the person clicked, else goalMayChange's default

    enum class Doing { Nothing, Trying, Rounding, Again } doing = Doing::Nothing;   ///< in the background
    Job<GoalWork> job;
    int round = 0;                              ///< the question of this search under way or answered last, from 1
    bool searching = false;                     ///< a further question may follow
    std::string host;                           ///< whom the person agreed to ask for all rounds
    std::vector<std::string> turns;

    Schematic base;                             ///< the circuit it began with
    std::string baseText, usedText;             ///< as files: then, and with the values taken
    int seenStructure = -1, seenValue = -1;
    bool edited = false;                        ///< the drawing is no longer that one
    std::vector<GoalCheck> checks;
    bool missing = false;                       ///< a CHECK line of the AI could not be used: the goal is not whole
    bool haveBefore = false;
    GoalRun before;
    std::vector<AiChange> values;               ///< the last ones tried
    std::vector<std::string> problems;          ///< of the last answer, for the AI and the person
    std::string reason;                         ///< of the last answer

    GoalTry best, standard;                     ///< standard: best rounded to a series; round 0: none
    int series = 0;                             ///< 12 or 24: the page shows `standard`
    std::string cannot;                         ///< the AI: this circuit cannot, and why
    std::vector<std::string> needs;             ///< parts it would have to change
    std::string over;                           ///< how the search ended
    bool used = false;

    /// The live time base goes with the values, also when they are taken back.
    bool timed = false;
    double docDiv = 0, liveBefore = 0, liveAfter = 0;

    const GoalTry& shown() const { return series != 0 && standard.round > 0 ? standard : best; }
    bool busy() const { return doing != Doing::Nothing; }
};
AiFeature goalFeature();

/// The parts a person can allow to change: those of the main drawing that have a value.
std::vector<const Part*> goalParts(const Schematic& s);
bool goalMayChange(const AiGoalState& g, const Part& p);
bool goalIsSource(const Part& p);

/// ai_goal_run.cpp: the search.
void goalFind(App& a);                          ///< from the drawing as it is now
void goalAnswer(App& a, const std::string& text);
void goalTick(App& a);
void goalWait(App& a);
void goalFresh(App& a);
void goalStop(App& a);
void goalStandard(App& a, int series);          ///< 0: the exact values again
void goalAgain(App& a);                         ///< measures the values on the drawing as it is now
void goalUse(App& a);
/// ai_goal_round.cpp: `s` with the values of `changes` to the nearest of the series; runs in the background.
GoalWork goalRounded(Schematic s, std::vector<AiChange> changes, const std::vector<GoalCheck>& checks, int series, const RunControl& c);

}  // namespace ohm
