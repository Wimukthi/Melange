// src/app/ai_ask.h - the menu AI's "Ask about this circuit" (ai_work.h): its state.
#pragma once
#include <string>
#include <vector>

#include "ai_work.h"

namespace ohm {

struct AiAskState {
    std::string typed;                          ///< what the person wrote
};
AiFeature askFeature();

}  // namespace ohm
