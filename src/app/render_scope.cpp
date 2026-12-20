// src/app/render_scope.cpp - the oscilloscope: grid, filled curve bands shown as their channels say (engine_channels.h),
// trace markers, readouts, the value at the mouse and the channel bar.  The Bode plot is in render_bode.cpp.
#include "render_internal.h"

#include "engine_channels.h"
#include "scope_cursors.h"
#include "scope_math.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace ohm {

namespace {

using Microsoft::WRL::ComPtr;

/// Fills the triangle a-b-c with a path geometry (the render target has no polygon fill).
void fillTriangle(ID2D1RenderTarget& rt, const D2D1_POINT_2F& a, const D2D1_POINT_2F& b, const D2D1_POINT_2F& c,
                  ID2D1Brush* ink) {
    ComPtr<ID2D1Factory> fac;
    rt.GetFactory(fac.GetAddressOf());
    if (!fac) return;
    ComPtr<ID2D1PathGeometry> geo;
    if (FAILED(fac->CreatePathGeometry(&geo))) return;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(geo->Open(&sink))) return;
    sink->SetFillMode(D2D1_FILL_MODE_WINDING);
    sink->BeginFigure(a, D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLine(b);
    sink->AddLine(c);
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    sink->Close();
    rt.FillGeometry(geo.Get(), ink);
}

/// The channel bar: per probe a box in its colour with the dot that shows or hides it, its name, volts per division,
/// coupling and INV.  A hidden channel is drawn faint.
void drawChannelBar(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const std::vector<Curve>& curves,
                    const std::vector<Channel>& chans, const std::vector<TraceView>& views) {
    int index = 0;
    for (const Button& b : l.buttons) {
        if (b.act != Act::Channel) continue;
        const int order = index++;
        size_t k = 0;
        while (k < curves.size() && curves[k].probe != b.key) ++k;
        const bool found = k < curves.size();
        const Channel ch = found ? chans[k] : Channel{};
        const uint32_t col = found ? curveColour(chans, k) : theme::traceColor(order);
        const bool hover = b.r.has(s.mouseX, s.mouseY);
        const D2D1_ROUNDED_RECT box = D2D1::RoundedRect(D2D1::RectF(b.r.x0 + 0.5f, b.r.y0 + 0.5f, b.r.x1 - 0.5f, b.r.y1 - 0.5f), 4, 4);
        rt.FillRoundedRectangle(box, sc.brush(rt, theme::mix(theme::kPlot, col, ch.shown ? (hover ? 0.22f : 0.13f) : (hover ? 0.08f : 0.03f))));
        rt.DrawRoundedRectangle(box, sc.brush(rt, ch.shown ? col : theme::kPlotGrid), 1.0f);
        const float cy = 0.5f * (b.r.y0 + b.r.y1);
        const D2D1_ELLIPSE dot = D2D1::Ellipse({b.r.x0 + 11, cy}, 4.5f, 4.5f);
        if (ch.shown) rt.FillEllipse(dot, sc.brush(rt, col));
        else rt.DrawEllipse(dot, sc.brush(rt, theme::kPlotText), 1.2f);
        const uint32_t ink = ch.shown ? theme::kText : theme::kPlotText;
        std::wstring text = wide(b.key);
        float tw = 0, th = 0;
        textSize(sc, text, theme::kFontSmall, DWRITE_FONT_WEIGHT_SEMI_BOLD, tw, th);
        const float tx = b.r.x0 + 22, ty = cy - th / 2;
        drawText(rt, sc, text, tx, ty, ch.shown ? col : theme::kPlotText, theme::kFontSmall, b.r.x1 - tx - 4, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        std::wstring rest;
        if (found && !curves[k].points.empty()) rest = wide(vdivText(views[k], unitOf(ch)));
        else rest = ch.vdiv > 0 ? num(ch.vdiv, unitOf(ch)) + L"/div" : L"Auto";
        if (b.r.w() < 120 && rest.rfind(L"Auto ", 0) == 0) rest = rest.substr(5);
        std::wstring tags = wide(couplingText(ch.coupling));
        if (ch.invert) tags += tags.empty() ? L"INV" : L" INV";
        const float rx = tx + tw + 8;
        drawText(rt, sc, rest, rx, ty, ink, theme::kFontSmall, std::max(0.0f, b.r.x1 - rx - 4));
        if (!tags.empty() && b.r.w() >= 120) {
            float gw = 0, gh = 0;
            textSize(sc, tags, theme::kFontTiny, DWRITE_FONT_WEIGHT_SEMI_BOLD, gw, gh);
            drawText(rt, sc, tags, b.r.x1 - gw - 7, cy - gh / 2, theme::kWarning, theme::kFontTiny, gw + 4, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        }
    }
}

}  // namespace

void drawScopePanel(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e,
                    const Engine& g) {
    const Rc& panel = l.scope;
    const Rc& plot = l.plot;
    // The time base in the header, and PAUSED while the scope is paused.
    const bool zoomed = s.scopePaused && s.viewSpan > 0;   // a paused scope shows its window of the memory
    const std::wstring tbText = num(zoomed ? s.viewSpan / 10 : g.secondsPerDiv(), "s") + L"/div";
    float tbW = 0, tbH = 0;
    textSize(sc, tbText, theme::kFontSmall, DWRITE_FONT_WEIGHT_NORMAL, tbW, tbH);
    drawText(rt, sc, L"Time base  ", panel.x0 + 8, panel.y0 + 3, theme::kDim, theme::kFontSmall, 200.0f);
    drawText(rt, sc, tbText, panel.x0 + 86, panel.y0 + 3, theme::kText, theme::kFontSmall, 300.0f);
    if (s.scopePaused)
        drawText(rt, sc, L"PAUSED", panel.x0 + 86 + tbW + 14, panel.y0 + 3, theme::kAccent, theme::kFontSmall,
                 200.0f);

    // The plot background and the 10 x 8 grid.
    rt.FillRectangle(D2D1::RectF(plot.x0, plot.y0, plot.x1, plot.y1), sc.brush(rt, theme::kPlot));
    const float divW = plot.w() / 10.0f, divH = plot.h() / 8.0f;
    ID2D1SolidColorBrush* gridInk = sc.brush(rt, theme::kPlotGrid);
    ID2D1SolidColorBrush* midInk = sc.brush(rt, theme::kPlotAxis);
    for (int i = 0; i <= 10; ++i) {
        const float x = plot.x0 + i * divW;
        rt.DrawLine({x, plot.y0}, {x, plot.y1}, i == 5 ? midInk : gridInk, 1.0f);
    }
    for (int i = 0; i <= 8; ++i) {
        const float y = plot.y0 + i * divH;
        rt.DrawLine({plot.x0, y}, {plot.x1, y}, i == 4 ? midInk : gridInk, 1.0f);
    }
    rt.DrawRectangle(D2D1::RectF(plot.x0 + 0.5f, plot.y0 + 0.5f, plot.x1 - 0.5f, plot.y1 - 0.5f), gridInk, 1.0f);

    // Paused or a Single capture: the frozen screen; Normal mode without an edge: the last triggered one.
    ScopeState st;
    const std::vector<Curve> live = g.scope(&st);
    const bool waiting = !s.scopePaused && g.trigger().mode == ScopeTrigger::Mode::Normal && !st.triggered;
    static const std::vector<Curve> none;
    const std::vector<Curve>& probed = s.scopePaused ? s.frozen : !waiting ? live : s.held.empty() ? none : s.held;
    // Each curve as its channel shows it; a marker being dragged shows its new place at once.
    const Schematic& whole = e.whole();
    std::vector<Channel> chans(probed.size());
    std::vector<TraceView> views(probed.size());
    for (size_t k = 0; k < probed.size(); ++k) {
        chans[k] = channelFor(whole, probed[k].probe);
        if (s.chanDrag == probed[k].probe) chans[k].pos = s.chanDragPos;
        views[k] = traceView(probed[k], chans[k]);
    }
    // The math trace M after the probes' curves; the FFT in its pane above.
    const double perDiv = zoomed ? s.viewSpan / 10 : g.secondsPerDiv();
    std::vector<Curve> withMath;
    Curve mc;
    Channel mch;
    if (mathCurve(s.math, probed, chans, perDiv, mc, mch)) {
        withMath = probed;
        withMath.push_back(std::move(mc));
        chans.push_back(mch);
        views.push_back(traceView(withMath.back(), mch));
    }
    if (!s.refs.empty()) {   // the references after them
        if (withMath.empty()) withMath = probed;
        appendRefs(s.refs, perDiv, probed.size(), withMath, chans, views);
    }
    const std::vector<Curve>& curves = withMath.empty() ? probed : withMath;
    drawChannelBar(rt, sc, s, l, curves, chans, views);
    drawMathBox(rt, sc, s, l, e, curves, chans, views);
    drawRefBoxes(rt, sc, s, l, curves, chans, views);
    if (l.fft.h() > 0) drawSpectrum(rt, sc, s, l, e, probed, chans, perDiv);
    bool any = false;
    for (size_t k = 0; k < curves.size(); ++k)
        if (!curves[k].points.empty() && chans[k].shown) any = true;
    if (!any) {
        drawText(rt, sc, waiting && !live.empty() ? L"Waiting for an edge of " + wide(st.source) + L" through the trigger level (Normal mode)."
                         : curves.empty() ? L"No signal yet.  Place a probe with T, then press Run." : L"Every channel is hidden: click a dot below to show one.", plot.x0 + 12,
                 plot.y0 + plot.h() / 2 - 8, theme::kPlotText, theme::kFontSmall, plot.w() - 24);
        return;
    }

    // Every curve is a polygon: the points connected with straight lines, the area between the hi
    // line and the lo line filled in one path geometry, its outline stroked 1.5 wide with round
    // joins, all clipped to the plot rectangle.
    if (s.xy.on) {   // XY mode: one channel across, another up, instead of the traces in time
        drawXY(rt, sc, s, l, probed, chans, views);
    } else {
        rt.PushAxisAlignedClip(D2D1::RectF(plot.x0, plot.y0, plot.x1, plot.y1), D2D1_ANTIALIAS_MODE_ALIASED);
        {
            ComPtr<ID2D1Factory> fac;
            rt.GetFactory(fac.GetAddressOf());
            ComPtr<ID2D1StrokeStyle> stroke;
            const D2D1_STROKE_STYLE_PROPERTIES sp = D2D1::StrokeStyleProperties(
                D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND, 10.0f,
                D2D1_DASH_STYLE_SOLID, 0.0f);
            if (fac && FAILED(fac->CreateStrokeStyle(&sp, nullptr, 0, &stroke))) stroke.Reset();
            for (size_t k = 0; k < curves.size(); ++k) {
                const Curve& c = curves[k];
                if (c.points.empty() || !fac || !chans[k].shown) continue;
                const TraceView& view = views[k];
                const auto xFor = [&](const Curve::Point& p) {
                    return plot.x0 + static_cast<float>(p.x) * divW;
                };
                const auto yFor = [&](double v) {
                    return plot.y0 + plot.h() / 2 - static_cast<float>(view.y(v) * (plot.h() / 8.0));
                };
                ID2D1SolidColorBrush* ink = sc.brush(rt, curveColour(chans, k));
                const auto shape = [&](const std::vector<Curve::Point>& pts) {   // the hi line out, the lo line back
                    ComPtr<ID2D1PathGeometry> g;
                    ComPtr<ID2D1GeometrySink> sk;
                    if (pts.empty() || FAILED(fac->CreatePathGeometry(&g)) || FAILED(g->Open(&sk))) return ComPtr<ID2D1PathGeometry>();
                    sk->SetFillMode(D2D1_FILL_MODE_WINDING);
                    sk->BeginFigure({xFor(pts.front()), yFor(pts.front().hi)}, D2D1_FIGURE_BEGIN_FILLED);
                    for (size_t i = 1; i < pts.size(); ++i) sk->AddLine({xFor(pts[i]), yFor(pts[i].hi)});
                    for (size_t i = pts.size(); i-- > 0;) sk->AddLine({xFor(pts[i]), yFor(pts[i].lo)});
                    sk->EndFigure(D2D1_FIGURE_END_CLOSED);
                    sk->Close();
                    return g;
                };
                // The afterglow: this probe in the earlier screens, the oldest faintest.
                if (const double persist = afterglowSeconds(s.prefs); persist > 0 && stroke)
                    for (const ScopeGlow::Screen& gs : s.glow.screens)
                        for (const Curve& old : gs.curves) {
                            const double f = 1 - (s.glow.clock - gs.at) / persist;
                            if (old.probe != c.probe || f <= 0) continue;
                            const uint32_t alpha = static_cast<uint32_t>(0x70 * f * f) << 24;
                            if (const ComPtr<ID2D1PathGeometry> og = shape(old.points))
                                rt.DrawGeometry(og.Get(), sc.brush(rt, (curveColour(chans, k) & 0x00FFFFFFu) | alpha), 1.2f, stroke.Get());
                        }
                // Real mode's tolerance ghosts first, faint, so the real trace runs through the spread they show.
                ID2D1SolidColorBrush* ghostInk = sc.brush(rt, (curveColour(chans, k) & 0x00FFFFFFu) | 0x60000000u);
                for (const std::vector<Curve::Point>& gp : c.ghosts)
                    if (const ComPtr<ID2D1PathGeometry> gg = shape(gp); gg && stroke) rt.DrawGeometry(gg.Get(), ghostInk, 1.0f, stroke.Get());
                const ComPtr<ID2D1PathGeometry> geo = shape(c.points);
                if (!geo) continue;
                rt.FillGeometry(geo.Get(), ink);
                const float width = static_cast<float>(s.prefs.traceWidth);
                if (stroke && s.prefs.glow != 0)
                    for (const float spread : { 9.0f, 5.0f }) rt.DrawGeometry(geo.Get(), sc.brush(rt, (curveColour(chans, k) & 0x00FFFFFFu) | 0x26000000u), width + spread, stroke.Get());
                if (stroke) rt.DrawGeometry(geo.Get(), ink, width, stroke.Get());
                // The trace's marker at the left edge, where its zero is; drag it to move the trace.  Off the screen: an
                // arrow at the top or bottom edge.
                const float zy = plot.y0 + plot.h() / 2 - static_cast<float>(view.zeroY() * (plot.h() / 8.0));
                const float big = s.chanDrag == c.probe ? 2.0f : 0.0f;
                if (chans[k].ref) {   // a reference has no marker to drag
                } else if (zy < plot.y0 + 4)
                    fillTriangle(rt, {plot.x0 + 1, plot.y0 + 9}, {plot.x0 + 6, plot.y0 + 1}, {plot.x0 + 11, plot.y0 + 9}, ink);
                else if (zy > plot.y1 - 4)
                    fillTriangle(rt, {plot.x0 + 1, plot.y1 - 9}, {plot.x0 + 6, plot.y1 - 1}, {plot.x0 + 11, plot.y1 - 9}, ink);
                else
                    fillTriangle(rt, {plot.x0, zy - 6 - big}, {plot.x0 + 10 + big, zy}, {plot.x0, zy + 6 + big}, ink);
            }
        }
        rt.PopAxisAlignedClip();
    }
    if (!s.xy.on) drawTrigger(rt, sc, s, l, g, st, curves, chans, views);   // also the paused scope's memory strip
    drawMeasures(rt, sc, s, l, g, e, curves);
    if (!s.xy.on) drawCursors(rt, sc, s, l, g, curves, chans, views);

    // One block per probe: the name and the volts per division in the trace colour, then the
    // measurements in kText.  When the blocks do not fit into the height, one line per probe with
    // the name, the volts per division and the peak-to-peak.
    const float colAll = theme::scopeReadoutWidth(panel.w());
    const float colX = panel.x1 - colAll + 8;
    const float colW = colAll - 16;
    const float lineH = 15.0f;
    const float blockH = 3 * lineH + 6;
    size_t visible = 0;
    for (const Channel& ch : chans) visible += ch.shown;
    const bool compact = visible * blockH > plot.h();
    float ry = plot.y0 + 4;
    for (size_t k = 0; k < curves.size(); ++k) {
        if (!chans[k].shown) continue;
        const Curve& c = curves[k];
        const Measurement m = shownMeasurement(c, views[k]);
        const uint32_t col = curveColour(chans, k);
        const double pp = m.max - m.min;
        const double noise = std::max(1e-9, 1e-5 * pp);
        const auto shown = [&](double v) { return std::abs(v) < noise ? 0.0 : v; };
        const char* u = unitOf(chans[k]);
        const std::wstring vdiv = num(views[k].vpd, u) + L"/div";
        const std::wstring name = wide(chans[k].math ? "M = " + mathLabel(s.math, e.probeIds()) : chans[k].ref ? refLabel(s.refs, c.probe) : traceName(c.probe, chans[k]));
        if (compact) {
            drawText(rt, sc, name + L"   " + vdiv + L"   p-p " + num(pp, u), colX, ry, col, theme::kFontSmall, colW);
            ry += lineH;
            continue;
        }
        drawText(rt, sc, name + L"   " + vdiv + (m.hasFreq ? L"   " + num(m.freq, "Hz") : std::wstring()),
                 colX, ry, col, theme::kFontSmall, colW);
        const std::wstring l2 = L"min " + num(shown(m.min), u) + L"   max " + num(shown(m.max), u);
        const std::wstring l3 = L"p-p " + num(pp, u) + L"   mean " + num(shown(m.mean), u);
        drawText(rt, sc, l2, colX, ry + lineH, theme::kText, theme::kFontSmall, colW);
        drawText(rt, sc, l3, colX, ry + 2 * lineH, theme::kText, theme::kFontSmall, colW);
        ry += blockH;
    }

    // The values at the mouse.
    if (!s.xy.on && s.mouseX >= plot.x0 && s.mouseX < plot.x1 && s.mouseY >= plot.y0 && s.mouseY < plot.y1) {
        const float xd = s.mouseX;
        rt.DrawLine({xd, plot.y0}, {xd, plot.y1}, sc.brush(rt, theme::mix(theme::kPlotText, theme::kPlot, 0.4f)), 1.0f);
        const double div = (xd - plot.x0) / divW;
        std::wstring head = num(div, "") + L" div";
        std::vector<std::wstring> rows;
        rows.reserve(curves.size());
        std::vector<int> rowCol;
        for (size_t k = 0; k < curves.size(); ++k) {
            if (!chans[k].shown) continue;
            const double v = valueAtDiv(curves[k], div);
            rows.push_back(wide(curves[k].probe) + L"  " + (v == v ? num(showV(v), unitOf(chans[k])) : std::wstring(L"--")));
            rowCol.push_back(static_cast<int>(k));
        }
        float maxW = 60;
        float hh = 0;
        for (const std::wstring& r : rows) {
            float w = 0, h = 0;
            textSize(sc, r, theme::kFontTiny, DWRITE_FONT_WEIGHT_NORMAL, w, h);
            maxW = std::max(maxW, w);
            hh = std::max(hh, h);
        }
        float tx = xd + 12, ty = s.mouseY + 12;
        if (tx + maxW + 12 > panel.x1) tx = xd - maxW - 16;
        if (ty + hh * static_cast<float>(rows.size() + 1) + 10 > panel.y1) ty = s.mouseY - hh * static_cast<float>(rows.size() + 1) - 10;
        rt.FillRectangle(D2D1::RectF(tx - 5, ty - 3, tx + maxW + 8, ty + hh * static_cast<float>(rows.size() + 1) + 6),
                         sc.brush(rt, theme::mix(theme::kPlot, theme::kPlotText, 0.12)));
        drawText(rt, sc, head, tx, ty, theme::kPlotText, theme::kFontTiny, maxW + 10);
        for (size_t k = 0; k < rows.size(); ++k)
            drawText(rt, sc, rows[k], tx, ty + hh * static_cast<float>(k + 1),
                     curveColour(chans, static_cast<size_t>(rowCol[k])), theme::kFontTiny, maxW + 10);
    }
}

}  // namespace ohm
