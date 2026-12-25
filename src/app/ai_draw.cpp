// src/app/ai_draw.cpp - the menu AI's "Draw a circuit" (ai_work.h).
#include "ai_draw.h"

#include "app_internal.h"
#include "page.h"

namespace ohm {

namespace {

void page(PageRows& p, const UiState& s, const Editor&, const Engine&) {
    p.text("You describe a circuit, and it is drawn and tried out.");
    (void)aiStatus(p, s, "draw");
}

}  // namespace

AiFeature drawFeature() {
    AiFeature f{};
    f.key = "draw";
    f.title = "Draw a circuit";
    f.menu = "Draw a circuit from words\xE2\x80\xA6";
    f.says = "You describe a circuit, and it is drawn and tried out.";
    f.page = page;
    return f;
}

}  // namespace ohm
