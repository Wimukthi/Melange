// src/app/ai_draw.h - the menu AI's "Draw a circuit" (ai_work.h): its state.
#pragma once
#include <string>
#include <vector>

#include "ai_work.h"

namespace ohm {

struct AiDrawState {
    std::string typed;                          ///< what the person wrote
};
AiFeature drawFeature();

}  // namespace ohm
