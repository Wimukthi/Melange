// src/app/ai_fix.cpp - the menu AI's "Fix a problem" (ai_work.h).
#include "ai_fix.h"

#include "app_internal.h"
#include "page.h"

namespace ohm {

namespace {

void page(PageRows& p, const UiState& s, const Editor&, const Engine&) {
    p.text("What is wrong with this circuit, and how to put it right.");
    (void)aiStatus(p, s, "fix");
}

}  // namespace

AiFeature fixFeature() {
    AiFeature f{};
    f.key = "fix";
    f.title = "Fix a problem";
    f.menu = "Fix a problem\xE2\x80\xA6";
    f.says = "What is wrong with this circuit, and how to put it right.";
    f.page = page;
    return f;
}

}  // namespace ohm
