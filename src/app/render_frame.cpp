// src/app/render_frame.cpp - draws what layout_frame.cpp places: the tabs (the shown one open to the panel below, a
// green dot on Live while the simulation runs), the texts between the controls, and under an analysis's plot the boxes
// of its traces and + Add; and what an analysis view says while there is nothing to plot.
#include "analyses.h"
#include "render_internal.h"

#include <algorithm>

namespace ohm {

namespace {

bool starts(const std::string& s, const char* with) { return s.rfind(with, 0) == 0; }

}  // namespace

bool isTabButton(const Button& b) {
    return b.act == Act::TabScope || b.act == Act::TabMessages || b.act == Act::PickAnalysis || b.act == Act::RemoveAnalysis ||
           (b.act == Act::Math && (b.key == "addtab" || b.key == "tabs"));
}

void drawTab(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover) {
    const Rc& r = b.r;
    if (b.on || hover) rt.FillRectangle(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), sc.brush(rt, theme::mix(theme::kPanel, theme::kText, b.on ? 0.11 : 0.06)));
    if (b.on) rt.FillRectangle(D2D1::RectF(r.x0, r.y0, r.x1, r.y0 + 2), sc.brush(rt, theme::kAccent));
    const uint32_t ink = b.on || hover ? theme::kText : theme::mix(theme::kPanel, theme::kText, 0.7);
    if (b.act == Act::TabScope) {   // the dot: green while the circuit runs
        const float cy = (r.y0 + r.y1) / 2 + 1;
        rt.FillEllipse(D2D1::Ellipse({r.x0 + 13, cy}, 4.0f, 4.0f), sc.brush(rt, b.kind == "running" ? theme::kWirePos : theme::kDim));
        drawCentered(rt, sc, wide(b.label), {r.x0 + 16, r.y0 + 1, r.x1, r.y1}, ink, theme::kFont);
        return;
    }
    drawCentered(rt, sc, wide(b.label), {r.x0, r.y0 + 1, r.x1, r.y1}, b.act == Act::RemoveAnalysis && !hover ? theme::kDim : ink, theme::kFont);
}

void drawAddBox(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover) {
    Microsoft::WRL::ComPtr<ID2D1Factory> fac;
    rt.GetFactory(fac.GetAddressOf());
    Microsoft::WRL::ComPtr<ID2D1StrokeStyle> dash;
    const D2D1_STROKE_STYLE_PROPERTIES sp = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT,
                                                                        D2D1_LINE_JOIN_MITER, 10.0f, D2D1_DASH_STYLE_DASH, 0.0f);
    if (fac) fac->CreateStrokeStyle(&sp, nullptr, 0, &dash);
    const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(D2D1::RectF(b.r.x0 + 0.5f, b.r.y0 + 0.5f, b.r.x1 - 0.5f, b.r.y1 - 0.5f), 4, 4);
    if (hover) rt.FillRoundedRectangle(rr, sc.brush(rt, theme::mix(theme::kPanel, theme::kAccent, 0.25)));
    rt.DrawRoundedRectangle(rr, sc.brush(rt, theme::kAccent), 1.0f, dash.Get());
    drawCentered(rt, sc, wide(b.label), b.r, hover ? theme::kText : theme::kAccent, theme::kFontSmall, DWRITE_FONT_WEIGHT_SEMI_BOLD);
}

void drawCaptions(ID2D1RenderTarget& rt, StyleCache& sc, const UiLayout& l) {
    for (const Caption& c : l.captions) {
        const uint32_t inks[] = { theme::kDim, theme::kText, theme::kWirePos, theme::kWarning, theme::kError, theme::kAccent };
        const DWRITE_FONT_WEIGHT weight = c.strong ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL;
        float w = 0, h = 0;
        textSize(sc, wide(c.text), theme::kFontSmall, weight, w, h);
        drawText(rt, sc, wide(c.text), c.r.x0 + 2, (c.r.y0 + c.r.y1 - h) / 2, inks[std::clamp(c.tone, 0, 5)], theme::kFontSmall, c.r.w(), weight);
    }
}

void drawTraceBoxes(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l) {
    const std::vector<TraceBox> all = traceBoxes(s.view);
    for (const Button& b : l.buttons) {
        if (b.act != Act::Math || !starts(b.key, "trace|")) continue;
        const auto t = std::find_if(all.begin(), all.end(), [&](const TraceBox& x) { return x.name == b.label; });
        if (t == all.end()) continue;
        const uint32_t col = theme::traceColor(t->index);
        const bool hover = b.r.has(s.mouseX, s.mouseY);
        const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(D2D1::RectF(b.r.x0 + 0.5f, b.r.y0 + 0.5f, b.r.x1 - 0.5f, b.r.y1 - 0.5f), 4, 4);
        rt.FillRoundedRectangle(rr, sc.brush(rt, theme::mix(theme::kPlot, col, t->shown ? (hover ? 0.22f : 0.13f) : (hover ? 0.07f : 0.03f))));
        rt.DrawRoundedRectangle(rr, sc.brush(rt, t->shown ? col : theme::kPlotGrid), b.kind.empty() ? 1.0f : 2.2f);
        const float cy = 0.5f * (b.r.y0 + b.r.y1);
        const D2D1_ELLIPSE dot = D2D1::Ellipse({b.r.x0 + 11, cy}, 4.5f, 4.5f);
        if (t->shown) rt.FillEllipse(dot, sc.brush(rt, col));
        else rt.DrawEllipse(dot, sc.brush(rt, theme::kPlotText), 1.2f);
        float w = 0, h = 0;
        textSize(sc, wide(b.label), theme::kFontSmall, DWRITE_FONT_WEIGHT_SEMI_BOLD, w, h);
        drawText(rt, sc, wide(b.label), b.r.x0 + 22, cy - h / 2, t->shown ? col : theme::kPlotText, theme::kFontSmall, b.r.w() - 26, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    }
}

void drawNoAnalyses(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Rc& r) {
    drawText(rt, sc, L"Ask the circuit a question: click one of these.", r.x0 + 4, r.y0 + 8, theme::kText, theme::kFont, r.w(), DWRITE_FONT_WEIGHT_SEMI_BOLD);
    float y = choiceRowY(r.y0, 0) + 2;
    for (size_t k = 0; k < analysisChoices().size() && choiceRowFits(r.y0, r.y1, k); ++k) {   // the buttons are layoutFrame's
        const AnalysisChoice& c = analysisChoices()[k];
        y = choiceRowY(r.y0, k) + 2;
        if (Rc{ r.x0, y - 2, r.x1, y + 18 }.has(s.mouseX, s.mouseY)) rt.FillRectangle(D2D1::RectF(r.x0, y - 2, r.x1, y + 18), sc.brush(rt, theme::mix(theme::kPanel, theme::kText, 0.08f)));
        drawText(rt, sc, wide(c.name), r.x0 + 4, y, theme::kAccent, theme::kFontSmall, 160);
        drawText(rt, sc, wide(c.asks), r.x0 + 164, y, theme::kDim, theme::kFontSmall, r.w() - 168);
    }
    y += 20;
    if (y + 16 <= r.y1) drawText(rt, sc, L"It runs at once. On the right you change its settings, or repeat it with other values of a part or with many real builds.", r.x0 + 4, y + 4, theme::kDim, theme::kFontSmall, r.w());
}

}  // namespace ohm
