// src/app/render_xy.cpp - the scope's XY mode: the y channel's voltage up against the x channel's across, each on its
// own channel's scale (volts per division, position, coupling, inversion), the x channel's divisions counted from the
// middle line as the y channel's are.  A sine against another makes a Lissajous figure: an ellipse for a phase shift,
// a circle at 90 degrees, a line in phase.
#include "render_internal.h"

#include "scope_math.h"

#include <algorithm>

namespace ohm {

using Microsoft::WRL::ComPtr;

void drawXY(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const std::vector<Curve>& curves,
            const std::vector<Channel>& chans, const std::vector<TraceView>& views) {
    const Rc& plot = l.plot;
    int ix = -1, iy = -1;
    xyInputs(s.xy, curves, ix, iy);
    if (ix < 0 || static_cast<size_t>(std::max(ix, iy)) >= views.size()) return;
    const TraceView& vx = views[static_cast<size_t>(ix)];
    const TraceView& vy = views[static_cast<size_t>(iy)];
    const float divW = plot.w() / 10.0f, divH = plot.h() / 8.0f;
    const float cx = plot.x0 + plot.w() / 2, cy = plot.y0 + plot.h() / 2;
    const auto at = [&](double x, double y) { return D2D1_POINT_2F{cx + static_cast<float>(vx.y(x)) * divW, cy - static_cast<float>(vy.y(y)) * divH}; };
    const uint32_t col = theme::traceColor(iy);
    const std::vector<std::pair<double, double>> pts = xyPoints(curves[static_cast<size_t>(ix)], curves[static_cast<size_t>(iy)]);
    rt.PushAxisAlignedClip(D2D1::RectF(plot.x0, plot.y0, plot.x1, plot.y1), D2D1_ANTIALIAS_MODE_ALIASED);
    ComPtr<ID2D1Factory> fac;
    rt.GetFactory(fac.GetAddressOf());
    const auto pathOf = [&](const std::vector<std::pair<double, double>>& p) {
        ComPtr<ID2D1PathGeometry> geo;
        ComPtr<ID2D1GeometrySink> sink;
        if (p.size() < 2 || !fac || FAILED(fac->CreatePathGeometry(&geo)) || FAILED(geo->Open(&sink))) return ComPtr<ID2D1PathGeometry>();
        sink->BeginFigure(at(p[0].first, p[0].second), D2D1_FIGURE_BEGIN_HOLLOW);
        for (size_t i = 1; i < p.size(); ++i)
            if (p[i].second == p[i].second) sink->AddLine(at(p[i].first, p[i].second));
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        sink->Close();
        return geo;
    };
    ComPtr<ID2D1StrokeStyle> round;
    const D2D1_STROKE_STYLE_PROPERTIES sp = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                                                        D2D1_LINE_JOIN_ROUND, 10.0f, D2D1_DASH_STYLE_SOLID, 0.0f);
    if (fac && FAILED(fac->CreateStrokeStyle(&sp, nullptr, 0, &round))) round.Reset();
    // The afterglow: the figure of each earlier screen, the oldest faintest.
    if (const double persist = afterglowSeconds(s.prefs); persist > 0)
        for (const ScopeGlow::Screen& gs : s.glow.screens) {
            const double f = 1 - (s.glow.clock - gs.at) / persist;
            const Curve *ox = nullptr, *oy = nullptr;
            for (const Curve& c : gs.curves) {
                if (c.probe == curves[static_cast<size_t>(ix)].probe) ox = &c;
                if (c.probe == curves[static_cast<size_t>(iy)].probe) oy = &c;
            }
            if (f <= 0 || ox == nullptr || oy == nullptr) continue;
            if (const ComPtr<ID2D1PathGeometry> og = pathOf(xyPoints(*ox, *oy)))
                rt.DrawGeometry(og.Get(), sc.brush(rt, (col & 0x00FFFFFFu) | (static_cast<uint32_t>(0x70 * f * f) << 24)), 1.2f, round.Get());
        }
    if (const ComPtr<ID2D1PathGeometry> geo = pathOf(pts)) {
        const float width = static_cast<float>(s.prefs.traceWidth);
        if (s.prefs.glow != 0)
            for (const float spread : {9.0f, 5.0f}) rt.DrawGeometry(geo.Get(), sc.brush(rt, (col & 0x00FFFFFFu) | 0x26000000u), width + spread, round.Get());
        rt.DrawGeometry(geo.Get(), sc.brush(rt, col), width, round.Get());
        // The newest point: where the beam is now.
        rt.FillEllipse(D2D1::Ellipse(at(pts.back().first, pts.back().second), 3.0f, 3.0f), sc.brush(rt, theme::kText));
    }
    rt.PopAxisAlignedClip();
    // What is shown, at the top left.
    const char* ux = unitOf(chans[static_cast<size_t>(ix)]);
    const char* uy = unitOf(chans[static_cast<size_t>(iy)]);
    const std::wstring head = L"XY   " + wide(curves[static_cast<size_t>(ix)].probe) + L" across " + wide(vdivText(vx, ux)) + L"   " +
                              wide(curves[static_cast<size_t>(iy)].probe) + L" up " + wide(vdivText(vy, uy));
    float hw = 0, hh = 0;
    textSize(sc, head, theme::kFontTiny, DWRITE_FONT_WEIGHT_NORMAL, hw, hh);
    rt.FillRectangle(D2D1::RectF(plot.x0 + 14, plot.y0 + 6, plot.x0 + 26 + hw, plot.y0 + 12 + hh), sc.brush(rt, theme::mix(theme::kPlot, theme::kPlotText, 0.12)));
    drawText(rt, sc, head, plot.x0 + 20, plot.y0 + 9, col, theme::kFontTiny, hw + 6);
    // The values at the mouse: the crosshair's x and y on their channels' scales.
    if (plot.has(s.mouseX, s.mouseY)) {
        ID2D1SolidColorBrush* hair = sc.brush(rt, theme::mix(theme::kPlotText, theme::kPlot, 0.4f));
        rt.DrawLine({s.mouseX, plot.y0}, {s.mouseX, plot.y1}, hair, 1.0f);
        rt.DrawLine({plot.x0, s.mouseY}, {plot.x1, s.mouseY}, hair, 1.0f);
        const double x = vx.value((s.mouseX - cx) / divW), y = vy.value((cy - s.mouseY) / divH);
        const std::wstring t = wide(curves[static_cast<size_t>(ix)].probe + " " + measureText(showV(x), MeasureUnit::Value, ux) + "   " +
                                    curves[static_cast<size_t>(iy)].probe + " " + measureText(showV(y), MeasureUnit::Value, uy));
        float w = 0, h = 0;
        textSize(sc, t, theme::kFontTiny, DWRITE_FONT_WEIGHT_NORMAL, w, h);
        float tx = s.mouseX + 12, ty = s.mouseY + 10;
        if (tx + w + 10 > plot.x1) tx = s.mouseX - w - 16;
        if (ty + h + 6 > plot.y1) ty = s.mouseY - h - 8;
        rt.FillRectangle(D2D1::RectF(tx - 5, ty - 3, tx + w + 6, ty + h + 3), sc.brush(rt, theme::mix(theme::kPlot, theme::kPlotText, 0.12)));
        drawText(rt, sc, t, tx, ty, theme::kText, theme::kFontTiny, w + 6);
    }
}

}  // namespace ohm
