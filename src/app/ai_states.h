// src/app/ai_states.h - the state of the menu AI's features, in the window's state (UiState::room).
#pragma once
#include "ai_ask.h"
#include "ai_draw.h"
#include "ai_fix.h"
#include "ai_goal.h"
#include "ai_work.h"
#include "ai_tip.h"
#include "ai_write.h"

namespace ohm {

struct AiRoom {
    AiWork work;
    AiAskState ask;
    AiFixState fix;
    AiGoalState goal;
    AiDrawState draw;
    AiWriteState write;
    AiTipState tip;
};

}  // namespace ohm
