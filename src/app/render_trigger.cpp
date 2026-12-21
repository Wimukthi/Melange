// src/app/render_trigger.cpp - the trigger on the scope: the level marker on the right edge in the source's colour, the
// position marker on the top edge, a dashed line while one is dragged, and the state beside the Single button: Trig'd,
// Auto, Waiting, Armed or Stopped.
#include "render_internal.h"

#include "engine_channels.h"

#include <algorithm>

namespace ohm {

namespace {

using Microsoft::WRL::ComPtr;

void triangle(ID2D1RenderTarget& rt, D2D1_POINT_2F a, D2D1_POINT_2F b, D2D1_POINT_2F c, ID2D1Brush* ink) {
    ComPtr<ID2D1Factory> fac;
    rt.GetFactory(fac.GetAddressOf());
    ComPtr<ID2D1PathGeometry> geo;
    ComPtr<ID2D1GeometrySink> sink;
    if (!fac || FAILED(fac->CreatePathGeometry(&geo)) || FAILED(geo->Open(&sink))) return;
    sink->BeginFigure(a, D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLine(b);
    sink->AddLine(c);
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    if (SUCCEEDED(sink->Close())) rt.FillGeometry(geo.Get(), ink);
}

void dashed(ID2D1RenderTarget& rt, D2D1_POINT_2F a, D2D1_POINT_2F b, ID2D1Brush* ink) {
    ComPtr<ID2D1Factory> fac;
    rt.GetFactory(fac.GetAddressOf());
    ComPtr<ID2D1StrokeStyle> dash;
    const D2D1_STROKE_STYLE_PROPERTIES sp = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT,
                                                                        D2D1_LINE_JOIN_MITER, 10.0f, D2D1_DASH_STYLE_DASH, 0.0f);
    if (fac) fac->CreateStrokeStyle(&sp, nullptr, 0, &dash);
    rt.DrawLine(a, b, ink, 1.0f, dash.Get());
}

}  // namespace

void drawTrigger(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Engine& g, const ScopeState& st,
                 const std::vector<Curve>& curves, const std::vector<Channel>& chans, const std::vector<TraceView>& views) {
    const Rc& plot = l.plot;
    const ScopeTrigger& t = g.trigger();
    // The state, beside Single.
    for (const Button& b : l.buttons) {
        if (b.act != Act::Single) continue;
        std::wstring text;
        uint32_t col = theme::kDim;
        if (s.singleArmed) text = L"Armed", col = theme::kAccent;
        else if (t.mode == ScopeTrigger::Mode::Roll && !s.scopePaused) text = L"Roll";
        else if (s.scopePaused && t.mode == ScopeTrigger::Mode::Single) text = L"Stopped", col = theme::kWarning;
        else if (s.scopePaused) text = L"Paused", col = theme::kAccent;
        else if (st.triggered) text = L"Trig'd", col = theme::kWirePos;
        else if (t.mode == ScopeTrigger::Mode::Normal) text = L"Waiting", col = theme::kWarning;
        else if (!curves.empty()) text = L"Auto";
        if (!text.empty()) drawText(rt, sc, text, b.r.x1 + 8, b.r.y0 + 3, col, theme::kFontSmall, 62.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    }
    if (s.xy.on) return;   // XY mode: the state only, the markers measure time
    // The level marker, in the source's colour and on its scale (none in Roll mode: there is no trigger).
    const bool marks = t.mode != ScopeTrigger::Mode::Roll;
    for (size_t k = 0; k < curves.size() && marks; ++k) {
        if (curves[k].probe != st.source || curves[k].points.empty()) continue;
        ID2D1SolidColorBrush* ink = sc.brush(rt, chans[k].shown ? theme::traceColor(static_cast<int>(k)) : theme::kPlotText);
        const float ly = std::clamp(plot.y0 + plot.h() / 2 - static_cast<float>(views[k].y(st.level) * (plot.h() / 8.0)), plot.y0, plot.y1);
        const float big = s.trigDrag == 1 ? 2.0f : 0.0f;
        triangle(rt, {plot.x1 - 11 - big, ly}, {plot.x1, ly - 6 - big}, {plot.x1, ly + 6 + big}, ink);
        if (s.trigDrag == 1) dashed(rt, {plot.x0, ly}, {plot.x1 - 12, ly}, ink);
    }
    // The position marker: where the trigger sits across the screen.
    const float px = plot.x0 + static_cast<float>(t.pos) * plot.w();
    ID2D1SolidColorBrush* ink = sc.brush(rt, s.trigDrag == 2 ? theme::kAccent : theme::kText);
    const float big = s.trigDrag == 2 ? 2.0f : 0.0f;
    if (marks) triangle(rt, {px - 6 - big, plot.y0}, {px + 6 + big, plot.y0}, {px, plot.y0 + 9 + big}, ink);
    if (marks && (s.trigDrag == 2 || (t.pos > 0 && st.triggered))) dashed(rt, {px, plot.y0 + 10}, {px, plot.y1}, sc.brush(rt, theme::mix(theme::kPlotGrid, theme::kText, 0.35)));
    // A paused scope: where its window is in the memory, a strip along the bottom of the plot.
    const ScopeCapture& m = s.memory;
    if (s.scopePaused && m.end > m.first && s.viewSpan > 0) {
        const float x0 = plot.x0 + 6, x1 = plot.x1 - 6, y = plot.y1 - 8;
        const double whole = m.end - m.first;
        const float a = x0 + static_cast<float>(std::clamp((s.viewT0 - m.first) / whole, 0.0, 1.0)) * (x1 - x0);
        const float b = x0 + static_cast<float>(std::clamp((s.viewT0 + s.viewSpan - m.first) / whole, 0.0, 1.0)) * (x1 - x0);
        rt.FillRectangle(D2D1::RectF(x0, y, x1, y + 4), sc.brush(rt, theme::mix(theme::kPlot, theme::kPlotGrid, 0.8)));
        rt.FillRectangle(D2D1::RectF(a, y - 1, std::max(b, a + 3), y + 5), sc.brush(rt, theme::kAccent));
        const std::wstring hint = L"Memory " + num(whole, "s") + L"  \u00B7  wheel zooms, drag pans, double-click returns";
        drawText(rt, sc, hint, x0, y - 18, theme::kDim, theme::kFontSmall, x1 - x0);
    }
}

}  // namespace ohm
