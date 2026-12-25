// src/app/ai_ask.cpp - the menu AI's "Ask about this circuit" (ai_work.h).
#include "ai_ask.h"

#include "app_internal.h"
#include "page.h"

namespace ohm {

namespace {

void page(PageRows& p, const UiState& s, const Editor&, const Engine&) {
    p.text("Questions about this circuit, answered.");
    (void)aiStatus(p, s, "ask");
}

}  // namespace

AiFeature askFeature() {
    AiFeature f{};
    f.key = "ask";
    f.title = "Ask about this circuit";
    f.menu = "Ask about this circuit\xE2\x80\xA6";
    f.says = "Questions about this circuit, answered.";
    f.page = page;
    return f;
}

}  // namespace ohm
