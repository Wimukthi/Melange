// src/app/ai_write.h - the menu AI's "Write it for me" (ai_work.h): its state.
#pragma once
#include <string>
#include <vector>

#include "ai_work.h"

namespace ohm {

struct AiWriteState {
    std::string typed;                          ///< what the person wrote
};
AiFeature writeFeature();

}  // namespace ohm
