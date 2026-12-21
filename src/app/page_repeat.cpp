// src/app/page_repeat.cpp - the right panel's rows of a part or an analysis (page.h PanelRows): its fields, and for an
// analysis "Parts" (ideal or real) and "Repeat it" (once, for several values of a part, for real builds) before the
// fields that belong to the repeating.
#include "page_parts.h"
#include "theme.h"

#include "../core/sch_analysis.h"

namespace ohm {

std::vector<PageChoice> partsChoices(bool real) {
    return { choice("Ideal", "rep:parts", !real, "Every part exactly as drawn, without losses: what the textbook says"),
             choice("Real", "rep:parts", real, "With the resistance, leakage and limits bought parts have: closer to the bench") };
}

static void repeatRows(PageRows& p, const Editor& e, const Analysis& a) {
    const float left = p.x0;   // Parts: the label and its two chips in one row
    p.add(PageItem::Kind::Label, "Parts", { left, p.y + 3, left + 58, p.y + 21 });
    p.x0 = left + 60;
    p.choices("", partsChoices(e.real()));
    p.x0 = left;
    const bool builds = spreads(a), values = !a.step.part.empty() && !builds;
    p.choices("Repeat it", { choice("Once", "rep:once", !values && !builds, "One run, with the values as drawn"),
                             { "Values", "rep:values|0", values, true, values ? "Choose another part" : "Choose a part: a curve for each of several of its values" },
                             choice("Real builds", "rep:real", builds, "Monte Carlo and the worst case: many circuits, each part a little off, as bought ones are") });
    p.text(builds ? "Many circuits, every part a little off."
           : values ? "Once for each of several values of a part."
                    : "One run, with the values as drawn.");
}

PanelRows panelRows(const UiState& s, const Editor& e, Rc panel) {
    PanelRows out;
    const std::vector<Field> fs = panelFields(s, e);
    const PanelTarget t = panelTarget(s, e);
    float y = panel.y0 + 30;
    const auto repeat = [&] {
        PageRows p;
        p.x0 = panel.x0 + 10;
        p.x1 = panel.x1 - 10;
        p.y = y + 4;
        repeatRows(p, e, e.doc().analyses[static_cast<size_t>(t.analysis)]);
        out.items = std::move(p.out);
        y = p.y + 2;
    };
    bool wanted = t.analysis >= 0;
    for (const Field& f : fs) {
        if (wanted && (f.key.rfind("step", 0) == 0 || f.key.rfind("tol", 0) == 0)) repeat(), wanted = false;
        out.fields.push_back({ panel.x0 + 8, y, panel.x1 - 8, y + theme::kFieldRowH - 4 });
        y += theme::kFieldRowH;
    }
    if (wanted) repeat();
    out.end = y;
    return out;
}

}  // namespace ohm
