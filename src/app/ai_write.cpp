// src/app/ai_write.cpp - the menu AI's "Write it for me" (ai_work.h).
#include "ai_write.h"

#include "app_internal.h"
#include "page.h"

namespace ohm {

namespace {

void page(PageRows& p, const UiState& s, const Editor&, const Engine&) {
    p.text("Formulas and programs from a description.");
    (void)aiStatus(p, s, "write");
}

}  // namespace

AiFeature writeFeature() {
    AiFeature f{};
    f.key = "write";
    f.title = "Write it for me";
    f.menu = "Write a formula or program\xE2\x80\xA6";
    f.says = "Formulas and programs from a description.";
    f.page = page;
    return f;
}

}  // namespace ohm
