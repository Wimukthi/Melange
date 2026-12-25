// src/app/ai_fix.h - the menu AI's "Fix a problem" (ai_work.h): its state.
#pragma once
#include <string>
#include <vector>

#include "ai_work.h"

namespace ohm {

struct AiFixState {
    std::string typed;                          ///< what the person wrote
};
AiFeature fixFeature();

}  // namespace ohm
