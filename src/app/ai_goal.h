// src/app/ai_goal.h - the menu AI's "Reach a goal" (ai_work.h): its state.
#pragma once
#include <string>
#include <vector>

#include "ai_work.h"

namespace ohm {

struct AiGoalState {
    std::string typed;                          ///< what the person wrote
};
AiFeature goalFeature();

}  // namespace ohm
