// src/app/analyses.h - what Melange can work out about a circuit, in one list with one set of names: + Analysis, the
// toolbar's Analyze, the Simulate menu and the empty analyses panel all show it.  No Windows headers.
#pragma once
#include <string>
#include <vector>

namespace ohm {

struct AnalysisChoice {
    std::string name;               ///< "AC sweep (Bode plot)"
    std::string says;               ///< what it shows, in a few words
    std::string asks;               ///< the question it answers
    std::string cmd;                ///< the menu command that adds it, shows it and runs it: "an:2", "an:spectrum"
};
const std::vector<AnalysisChoice>& analysisChoices();

/// Without any analysis the panel lists them as rows to click: the top of row k, and whether it fits over `bottom`.
inline float choiceRowY(float top, size_t k) { return top + 32 + 20 * static_cast<float>(k); }
inline bool choiceRowFits(float top, float bottom, size_t k) { return choiceRowY(top, k) + 38 <= bottom; }

}  // namespace ohm
