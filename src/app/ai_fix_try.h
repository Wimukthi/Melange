// src/app/ai_fix_try.h - what is wrong with a circuit, as Melange itself sees it, and whether a repair cures it: the
// circuit and the repaired copy are both run, away from the window (ai_fix.h).
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "ai_fix_lines.h"

namespace ohm {

/// One thing that is wrong.  key: what makes it the same one in another circuit, whatever its numbers.
struct FixProblem {
    std::string key, text;
    bool operator==(const FixProblem&) const = default;
};
FixProblem fixErrorProblem(const std::string& error);       ///< the circuit cannot run
FixProblem fixWarnProblem(const std::string& warning);
FixProblem fixStressProblem(const PartStress& s);           ///< over its rating, or burnt
FixProblem fixRunProblem(const std::string& title, const std::string& error);   ///< an analysis that failed

/// What a run of a circuit showed.
struct FixReport {
    std::vector<FixProblem> problems;
    std::vector<AiReading> readings;
    bool runs = false;                          ///< to its end, without an error
    bool has(const std::string& key) const;
};
FixReport fixRun(const Schematic& s, const std::vector<Analysis>& analyses, const RunControl& control);

/// A repair and its trial.  What is asked for first, then what came out: read that only once the job is done.
struct FixTrial {
    Schematic before;
    Library library;
    FixNames names;
    std::vector<FixLine> lines;
    std::vector<Analysis> analyses;             ///< those that failed: they are run again
    std::vector<std::string> wanted;            ///< the keys of what should be cured; empty: only the person can tell

    FixApplied made;
    FixReport was, now;
    std::vector<FixProblem> gone, still, fresh;
    bool changed = false;                       ///< some reading or problem differs from before
    bool cured = false;                         ///< it runs, all that was wanted is gone, nothing new is wrong
    std::string error;                          ///< why it could not be tried
    int score() const;                          ///< the smaller the better
};
void fixTry(FixTrial& t, const RunControl& control);

}  // namespace ohm
