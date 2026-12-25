// src/app/ai_goal.cpp - the menu AI's "Reach a goal" (ai_work.h).
#include "ai_goal.h"

#include "app_internal.h"
#include "page.h"

namespace ohm {

namespace {

void page(PageRows& p, const UiState& s, const Editor&, const Engine&) {
    p.text("You say what the circuit should do, and it finds the values.");
    (void)aiStatus(p, s, "goal");
}

}  // namespace

AiFeature goalFeature() {
    AiFeature f{};
    f.key = "goal";
    f.title = "Reach a goal";
    f.menu = "Reach a goal\xE2\x80\xA6";
    f.says = "You say what the circuit should do, and it finds the values.";
    f.page = page;
    return f;
}

}  // namespace ohm
