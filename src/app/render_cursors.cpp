// src/app/render_cursors.cpp - the scope's cursors on the screen: the X lines dashed across the plot with a tab at the
// bottom, the Y lines in their channel's colour with a tab at the right (clear of the trigger's level marker), the
// line under the mouse or being dragged drawn heavier; and the readout (scope_cursors.h) in a box at the top left.
#include "render_internal.h"

#include "scope_cursors.h"

#include <algorithm>

namespace ohm {

namespace {

using Microsoft::WRL::ComPtr;

/// A little tab with the line's name, filled in its colour.
void drawTab(ID2D1RenderTarget& rt, StyleCache& sc, const Rc& r, const wchar_t* name, uint32_t col) {
    rt.FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), 3, 3), sc.brush(rt, col));
    float w = 0, h = 0;
    textSize(sc, name, theme::kFontTiny, DWRITE_FONT_WEIGHT_SEMI_BOLD, w, h);
    drawText(rt, sc, name, (r.x0 + r.x1 - w) / 2, (r.y0 + r.y1 - h) / 2, theme::kPlot, theme::kFontTiny, w + 4, DWRITE_FONT_WEIGHT_SEMI_BOLD);
}

}  // namespace

uint32_t curveColour(const std::vector<Channel>& chans, size_t k) {
    if (k < chans.size() && chans[k].ref) return theme::mix(0xFFEDEDEDu, theme::traceColor(chans[k].refOf), 0.3);   // near white, as bench scopes' REF
    return theme::traceColor(static_cast<int>(k));
}

void drawCursors(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Engine& g,
                 const std::vector<Curve>& curves, const std::vector<Channel>& chans, const std::vector<TraceView>& views) {
    const ScopeCursors& c = s.cursors;
    if (!c.time && !c.volts) return;
    const Rc& plot = l.plot;
    const float divW = plot.w() / 10.0f, divH = plot.h() / 8.0f;
    double perDiv = 0, zeroDiv = 0;
    cursorTimeBase(s, g, perDiv, zeroDiv);
    const CursorReading r = cursorReading(c, curves, chans, views, perDiv, zeroDiv);
    ComPtr<ID2D1Factory> fac;
    rt.GetFactory(fac.GetAddressOf());
    ComPtr<ID2D1StrokeStyle> dash;
    const D2D1_STROKE_STYLE_PROPERTIES sp = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT,
                                                                        D2D1_LINE_JOIN_MITER, 10.0f, D2D1_DASH_STYLE_DASH, 0.0f);
    if (fac && FAILED(fac->CreateStrokeStyle(&sp, nullptr, 0, &dash))) dash.Reset();
    const bool inPlot = plot.has(s.mouseX, s.mouseY);
    const auto heavy = [&](int k, float d) { return c.drag == k || (c.drag == 0 && inPlot && d <= 5); };
    rt.PushAxisAlignedClip(D2D1::RectF(plot.x0, plot.y0, plot.x1, plot.y1), D2D1_ANTIALIAS_MODE_ALIASED);
    if (c.time) {
        const double xs[2] = {c.x1, c.x2};
        for (int i = 0; i < 2; ++i) {
            const float x = plot.x0 + static_cast<float>(xs[i]) * divW;
            const bool h = heavy(i + 1, std::abs(s.mouseX - x));
            rt.DrawLine({x, plot.y0}, {x, plot.y1}, sc.brush(rt, theme::kCursor), h ? 2.0f : 1.0f, dash.Get());
            drawTab(rt, sc, {x - 11, plot.y1 - 17, x + 11, plot.y1 - 3}, i == 0 ? L"X1" : L"X2", theme::kCursor);
        }
    }
    if (c.volts && r.source >= 0) {
        const uint32_t col = curveColour(chans, static_cast<size_t>(r.source));
        const double ys[2] = {c.y1, c.y2};
        for (int i = 0; i < 2; ++i) {
            const float y = plot.y0 + plot.h() / 2 - static_cast<float>(ys[i]) * divH;
            const bool h = heavy(i + 3, std::abs(s.mouseY - y));
            rt.DrawLine({plot.x0, y}, {plot.x1, y}, sc.brush(rt, col), h ? 2.0f : 1.0f, dash.Get());
            drawTab(rt, sc, {plot.x1 - 44, y - 7, plot.x1 - 20, y + 7}, i == 0 ? L"Y1" : L"Y2", col);
        }
    }
    rt.PopAxisAlignedClip();
    // The readout.
    const std::vector<std::pair<std::string, int>> lines = cursorLines(c, r);
    if (lines.empty()) return;
    std::vector<std::wstring> text;
    float maxW = 0, lineH = 0;
    for (const auto& [t, k] : lines) {
        text.push_back(wide(t));
        float w = 0, h = 0;
        textSize(sc, text.back(), theme::kFontTiny, DWRITE_FONT_WEIGHT_NORMAL, w, h);
        maxW = std::max(maxW, w);
        lineH = std::max(lineH, h);
    }
    const float x0 = plot.x0 + 18, y0 = plot.y0 + 16;
    const float x1 = std::min(plot.x1 - 4, x0 + maxW + 14), y1 = y0 + lineH * static_cast<float>(text.size()) + 8;
    rt.FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x0, y0, x1, y1), 4, 4), sc.brush(rt, (theme::mix(theme::kPlot, theme::kPlotText, 0.12f) & 0x00FFFFFFu) | 0xE6000000u));
    rt.DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x0 + 0.5f, y0 + 0.5f, x1 - 0.5f, y1 - 0.5f), 4, 4), sc.brush(rt, theme::kPlotGrid), 1.0f);
    for (size_t i = 0; i < text.size(); ++i)
        drawText(rt, sc, text[i], x0 + 7, y0 + 4 + lineH * static_cast<float>(i), lines[i].second < 0 ? theme::kText : curveColour(chans, static_cast<size_t>(lines[i].second)),
                 theme::kFontTiny, x1 - x0 - 10);
}

}  // namespace ohm
