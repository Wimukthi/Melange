// src/app/render_viewer.cpp - draws the Results tab's waveform viewer: the stacked panes with their grids, labels,
// traces and legends, the cursors and their readings, the zoom box, and the rows of the list of signals.
#include "render_internal.h"
#include "viewer_spread.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

namespace ohm {

namespace {

/// 1-2-5 steps for about `n` grid lines over [lo, hi].
double niceStep(double lo, double hi, int n) {
    const double raw = (hi - lo) / std::max(1, n);
    if (!(raw > 0)) return 1;
    const double p = std::pow(10.0, std::floor(std::log10(raw)));
    for (double m : { 1.0, 2.0, 5.0, 10.0 })
        if (raw <= m * p) return m * p;
    return 10 * p;
}

/// The grid values of an axis: 1-2-5 steps, or on a log axis the decades (with 2 and 5 when there are few).
std::vector<double> ticks(const Axis& a, int n) {
    std::vector<double> out;
    const double lo = std::min(a.v0, a.v1), hi = std::max(a.v0, a.v1);
    if (a.log) {
        const double d0 = std::floor(std::log10(lo)), d1 = std::ceil(std::log10(hi));
        const bool fine = d1 - d0 <= 3;
        for (double d = d0; d <= d1 && out.size() < 200; d += 1)
            for (double m : { 1.0, 2.0, 5.0 }) {
                if (m != 1 && !fine) continue;
                const double v = m * std::pow(10.0, d);
                if (v >= lo * (1 - 1e-9) && v <= hi * (1 + 1e-9)) out.push_back(v);
            }
        if (out.size() >= 2) return out;
        out.clear();   // less than a decade: linear steps
    }
    const double st = niceStep(lo, hi, n);
    for (double v = std::ceil(lo / st) * st; v <= hi + st * 1e-9 && out.size() < 200; v += st) out.push_back(std::abs(v) < st * 1e-6 ? 0.0 : v);
    return out;
}

constexpr int kNoColumn = std::numeric_limits<int>::min();

float clampPx(float v) { return std::clamp(v, -1e5f, 1e5f); }

/// One trace: every point when there are few, else per pixel column the lowest and highest point, joined.
void drawTrace(ID2D1RenderTarget& rt, ID2D1SolidColorBrush* ink, const Dataset& d, const Signal& s, const Pane& p, const Axis& ax,
               const Axis& ay, float width) {
    size_t k0 = 0, k1 = 0;
    visibleRange(d.x, std::min(ax.v0, ax.v1), std::max(ax.v0, ax.v1), k0, k1);
    k1 = std::min(k1, s.re.size() - 1);
    if (s.re.empty() || k0 > k1) return;
    const float w = std::abs(ax.p1 - ax.p0);
    auto ok = [&](size_t k, double& y) {
        y = traceValue(s, k, p.part);
        if (p.part == YPart::Phase && !s.im.empty() && s.re[k] == 0 && s.im[k] == 0) return false;   // no signal: no phase to draw
        return std::isfinite(y) && (!p.logY || y > 0) && (!ax.log || d.x[k] > 0);
    };
    D2D1_POINT_2F last{};
    bool have = false;
    if (static_cast<float>(k1 - k0) <= w * 2) {
        for (size_t k = k0; k <= k1; ++k) {
            double y = 0;
            if (!ok(k, y)) {
                have = false;
                continue;
            }
            const D2D1_POINT_2F pt{ clampPx(ax.px(d.x[k])), clampPx(ay.px(y)) };
            if (have) rt.DrawLine(last, pt, ink, width);
            last = pt;
            have = true;
        }
        return;
    }
    int col = kNoColumn;
    float lo = 0, hi = 0, first = 0, end = 0;
    auto flush = [&]() {
        if (col == kNoColumn) return;
        const float x = static_cast<float>(col) + 0.5f;
        if (have) rt.DrawLine(last, { x, first }, ink, width);
        if (hi - lo > 0.5f) rt.DrawLine({ x, lo }, { x, hi }, ink, width);
        last = { x, end };
        have = true;
    };
    for (size_t k = k0; k <= k1; ++k) {
        double y = 0;
        if (!ok(k, y)) {
            flush();
            col = kNoColumn;
            have = false;
            continue;
        }
        const float px = clampPx(ax.px(d.x[k])), py = clampPx(ay.px(y));
        const int c = static_cast<int>(std::floor(px));
        if (c != col) {
            flush();
            col = c;
            lo = hi = first = py;
        }
        lo = std::min(lo, py);
        hi = std::max(hi, py);
        end = py;
    }
    flush();
}

std::wstring label(double v, const std::string& unit) { return num(v, unit.c_str()); }

/// The colour of a trace: by its place in the pane; of a stepped analysis with one signal in the pane by the run (over
/// eight runs a ramp from the first colour to the second), with several from faint (the first run) to full.
uint32_t inkOf(const Dataset& d, size_t signals, size_t k, int run) {
    const int n = static_cast<int>(d.steps.size());
    if (n < 2 || isSpread(d)) return theme::traceColor(static_cast<int>(k));
    const double t = static_cast<double>(run) / (n - 1);
    if (signals > 1) return theme::mix(theme::mix(theme::kPlot, theme::traceColor(static_cast<int>(k)), 0.35), theme::traceColor(static_cast<int>(k)), t);
    return n <= 8 ? theme::traceColor(run) : theme::mix(theme::traceColor(0), theme::traceColor(5), t);
}

/// The runs of a stepped analysis below the legend: a chip each while they fit, or the first and the last.
void drawSteps(ID2D1RenderTarget& rt, StyleCache& sc, const Dataset& d, size_t signals, const Rc& r) {
    const std::vector<RunAt> runs = runsOf(d);
    const uint32_t back = (theme::kPlot & 0x00FFFFFFu) | 0xC0000000u;
    float x = r.x0 + 6;
    const float y = r.y0 + 19;
    const auto write = [&](const std::wstring& text, uint32_t ink) {
        float w = 0, h = 0;
        textSize(sc, text, theme::kFontSmall, DWRITE_FONT_WEIGHT_NORMAL, w, h);
        if (x + w + 6 > r.x1) return false;
        rt.FillRectangle(D2D1::RectF(x - 2, y, x + w + 6, y + 16), sc.brush(rt, back));
        drawText(rt, sc, text, x, y + 1, ink, theme::kFontSmall, w + 4);
        x += w + 10;
        return true;
    };
    write(wide(d.stepName) + L":", theme::kPlotText);
    float all = 0;
    for (const RunAt& run : runs) {
        float w = 0, h = 0;
        textSize(sc, wide(stepText(d, *run.data)), theme::kFontSmall, DWRITE_FONT_WEIGHT_NORMAL, w, h);
        all += w + 10;
    }
    const bool each = x + all < r.x1 && runs.size() <= 12;
    for (size_t k = 0; k < runs.size(); ++k) {
        if (!each && k > 0 && k + 1 < runs.size()) {
            if (k == 1) write(L"to", theme::kPlotText);
            continue;
        }
        if (!write(wide(stepText(d, *runs[k].data)), inkOf(d, signals, 0, runs[k].place))) break;
    }
}

void drawReadout(ID2D1RenderTarget& rt, StyleCache& sc, const Viewer& v, const Dataset& d, const Rc& r) {
    rt.FillRectangle(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), sc.brush(rt, theme::mix(theme::kPanel, theme::kText, 0.03)));
    float y = r.y0 + 4;
    const float x = r.x0 + 8, w = r.w() - 16;
    auto row = [&](const std::wstring& a, const std::wstring& b, uint32_t c) {
        if (y + 16 > r.y1) return;
        drawText(rt, sc, a, x, y, theme::kDim, theme::kFontSmall, 54);
        drawText(rt, sc, b, x + 56, y, c, theme::kFontSmall, w - 56);
        y += 17;
    };
    row(L"A", label(v.cursorA, d.xUnit), theme::kText);
    row(L"B", label(v.cursorB, d.xUnit), theme::kAccent);
    row(L"B - A", label(v.cursorB - v.cursorA, d.xUnit), theme::kText);
    if (v.logX && v.cursorA > 0) row(L"B / A", label(v.cursorB / v.cursorA, ""), theme::kText);
    else if (d.xUnit == "s" && v.cursorB != v.cursorA) row(L"1 / (B-A)", label(1 / std::abs(v.cursorB - v.cursorA), "Hz"), theme::kText);
    if (!d.samples.empty()) row(L"A to B", samplesBetween(d, v.cursorA, v.cursorB) + L" builds", theme::kText);
    y += 6;
    for (const Pane& p : v.panes)
        for (size_t i = 0; i < p.signals.size(); ++i) {
            const Signal* s = d.find(p.signals[i]);
            if (s == nullptr || y + 34 > r.y1) continue;
            const std::string u = traceUnit(*s, p.part);
            drawText(rt, sc, wide(traceName(p.signals[i], p.part, !s->im.empty())), x, y, theme::traceColor(static_cast<int>(i)), theme::kFontSmall, w);
            y += 16;
            for (const RunAt& run : runsOf(d)) {
                const Signal* one = run.data->find(p.signals[i]);
                if (one == nullptr || y + 18 > r.y1) continue;
                const double a = valueAt(*run.data, *one, p.part, v.cursorA, v.logX), b = valueAt(*run.data, *one, p.part, v.cursorB, v.logX);
                if (!d.steps.empty() && !isSpread(d)) {   // a line for each run: its value in its colour, then at A and at B
                    drawText(rt, sc, wide(stepText(d, *run.data)), x + 8, y, inkOf(d, p.signals.size(), i, run.place), theme::kFontTiny, 56);
                    drawText(rt, sc, std::isfinite(a) ? label(a, u) : L"-", x + 68, y, theme::kText, theme::kFontTiny, 66);
                    drawText(rt, sc, std::isfinite(b) ? label(b, u) : L"-", x + 138, y, theme::kText, theme::kFontTiny, w - 138);
                    y += 15;
                    continue;
                }
                const std::wstring t = (std::isfinite(a) ? label(a, u) : L"-") + L"   " + (std::isfinite(b) ? label(b, u) : L"-") +
                                       L"   Δ " + (std::isfinite(a) && std::isfinite(b) ? label(b - a, u) : L"-");
                drawText(rt, sc, t, x + 8, y, theme::kText, theme::kFontTiny, w - 8);
                y += 18;
            }
            if (isSpread(d) && y + 62 < r.y1) y = drawSpreadAt(rt, sc, d, p.signals[i], p.part, v, x + 8, y, w - 8);
        }
}

}  // namespace

void drawViewer(ID2D1RenderTarget& rt, StyleCache& sc, const Viewer& v, const Rc& plot, const Dataset& d, float width) {
    const ViewerGeom g = viewerGeom(v, plot);
    ID2D1SolidColorBrush* grid = sc.brush(rt, theme::kPlotGrid);
    for (size_t i = 0; i < g.panes.size(); ++i) {
        const Rc& r = g.panes[i];
        const Pane& p = v.panes[i];
        if (r.w() < 40 || r.h() < 24) continue;
        const Axis ax = xAxis(v, d, r), ay = yAxis(v, d, i, r);
        const bool active = static_cast<int>(i) == v.active && g.panes.size() > 1;
        rt.FillRectangle(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), sc.brush(rt, theme::kPlot));
        rt.DrawRectangle(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), active ? sc.brush(rt, theme::mix(theme::kLine, theme::kAccent, 0.6)) : grid, 1.0f);
        std::string yUnit;
        for (const std::string& n : p.signals)
            if (const Signal* s = d.find(n); s != nullptr && yUnit.empty()) yUnit = traceUnit(*s, p.part);
        for (double y : ticks(ay, std::max(2, static_cast<int>(r.h() / 36)))) {
            const float yy = ay.px(y);
            rt.DrawLine({ r.x0, yy }, { r.x1, yy }, grid, 0.6f);
            drawText(rt, sc, label(y, yUnit), r.x0 - 56, yy - 7, theme::kDim, theme::kFontTiny, 52);
        }
        for (double x : ticks(ax, std::max(2, static_cast<int>(r.w() / 90)))) {
            const float xx = ax.px(x);
            rt.DrawLine({ xx, r.y0 }, { xx, r.y1 }, grid, 0.6f);
            if (i + 1 == g.panes.size()) drawText(rt, sc, label(x, d.xUnit), xx - 24, r.y1 + 3, theme::kDim, theme::kFontTiny, 64);
        }
        rt.PushAxisAlignedClip(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), D2D1_ANTIALIAS_MODE_ALIASED);
        const std::vector<RunAt> all = runsOf(d);
        for (size_t k = 0; isSpread(d) && k < p.signals.size(); ++k) {
            const uint32_t ink = theme::traceColor(static_cast<int>(k));
            drawBand(rt, sc, d, p.signals[k], p.part, ax, ay, ink);
            if (p.part == YPart::Phase || p.signals.size() > 2) continue;   // a few of the curves in it
            for (size_t n = 0; n < d.steps.size() && n < 20; ++n)
                if (const Signal* s = d.steps[n].find(p.signals[k]))
                    drawTrace(rt, sc.brush(rt, (ink & 0x00FFFFFFu) | 0x38000000u), d.steps[n], *s, p, ax, ay, 0.8f);
        }
        if (!d.samples.empty() && !p.signals.empty()) drawBars(rt, sc, d, r, ax, ay, theme::traceColor(0));
        for (size_t k = 0; k < p.signals.size(); ++k)
            for (const RunAt& run : all)
                if (const Signal* s = run.data->find(p.signals[k]))
                    drawTrace(rt, sc.brush(rt, inkOf(d, p.signals.size(), k, run.place)), *run.data, *s, p, ax, ay, width);
        std::vector<Rc> labels;
        std::wstring dead;   // probes no signal reaches: named, as there is nothing to draw
        const bool gains = v.complex && (p.part == YPart::Db || p.part == YPart::Value);
        for (size_t k = 0; gains && k < p.signals.size(); ++k) {
            const Signal* s = d.find(p.signals[k]);
            if (s == nullptr || s->re.empty()) continue;
            bool any = false;
            for (size_t n = 0; n < s->re.size() && !any; ++n) any = std::isfinite(traceValue(*s, n, YPart::Db));
            if (!any) dead += (dead.empty() ? L"" : L", ") + wide(p.signals[k]);
            if (s->name[0] == 'Z') continue;   // an impedance has no bandwidth
            for (const RunAt& run : all) if (const Signal* one = run.data->find(p.signals[k])) for (const double f : corners(*run.data, *one)) {   // the -3 dB points
                const float x = ax.px(f), y = ay.px(valueAt(*run.data, *one, YPart::Db, f, v.logX));
                if (!(x >= r.x0 && x <= r.x1)) continue;
                const uint32_t ink = inkOf(d, p.signals.size(), k, run.place);
                rt.DrawEllipse(D2D1::Ellipse({ x, y }, 4.0f, 4.0f), sc.brush(rt, ink), 1.5f);
                // Its frequency beside it, a row lower for each label in the way; left out in a crowd (the panel has it).
                const std::wstring text = label(f, d.xUnit);
                float w = 0, h = 0;
                textSize(sc, text, theme::kFontTiny, DWRITE_FONT_WEIGHT_NORMAL, w, h);
                if (all.size() > 8) continue;   // rings only: the panel has the figures
                Rc at{ std::min(x + 7, r.x1 - w - 4), std::max(y + 3, r.y0 + (d.steps.empty() ? 20.0f : 37.0f)), 0, 0 };
                at.x1 = at.x0 + w, at.y1 = at.y0 + h;
                const auto hits = [&](const Rc& o) { return at.x0 < o.x1 + 4 && o.x0 < at.x1 + 4 && at.y0 < o.y1 && o.y0 < at.y1; };
                while (at.y1 < r.y1 && std::any_of(labels.begin(), labels.end(), hits)) at.y0 += h, at.y1 += h;
                if (at.y1 >= r.y1 || at.y0 > y + 3 + 3 * h + 20) continue;
                labels.push_back(at);
                drawText(rt, sc, text, at.x0, at.y0, ink, theme::kFontTiny, w + 2);
            }
        }
        if (!dead.empty())
            drawText(rt, sc, L"No signal reaches " + dead + L" (a multiplier or a switch at rest blocks it). The scope shows what the circuit does.",
                     r.x0 + 8, r.y0 + 24, theme::kPlotText, theme::kFontSmall, r.w() - 16);
        if (v.cursors) {
            rt.DrawLine({ ax.px(v.cursorA), r.y0 }, { ax.px(v.cursorA), r.y1 }, sc.brush(rt, theme::kCursor), 1.0f);
            rt.DrawLine({ ax.px(v.cursorB), r.y0 }, { ax.px(v.cursorB), r.y1 }, sc.brush(rt, theme::kAccent), 1.0f);
        }
        if (v.boxing && static_cast<int>(i) == v.active) {
            const D2D1_RECT_F b = D2D1::RectF(std::min(v.bx0, v.bx1), std::min(v.by0, v.by1), std::max(v.bx0, v.bx1), std::max(v.by0, v.by1));
            rt.FillRectangle(b, sc.brush(rt, (theme::kAccent & 0x00FFFFFFu) | 0x30000000u));
            rt.DrawRectangle(b, sc.brush(rt, theme::kAccent), 1.0f);
        }
        // The legend, top left inside the pane.
        float lx = r.x0 + 6;
        for (size_t k = 0; k < p.signals.size(); ++k) {
            const Signal* sg = d.find(p.signals[k]);
            const std::wstring name = wide(traceName(p.signals[k], p.part, sg != nullptr && !sg->im.empty()));
            float w = 0, h = 0;
            textSize(sc, name, theme::kFontSmall, DWRITE_FONT_WEIGHT_NORMAL, w, h);
            w = std::min(w, 180.0f);
            if (lx + w + 16 > r.x1) break;
            rt.FillRectangle(D2D1::RectF(lx - 2, r.y0 + 2, lx + w + 16, r.y0 + 18), sc.brush(rt, (theme::kPlot & 0x00FFFFFFu) | 0xC0000000u));
            const bool byRun = d.steps.size() > 1 && !isSpread(d) && p.signals.size() == 1;   // its colours are the runs'
            rt.FillRectangle(D2D1::RectF(lx, r.y0 + 8, lx + 10, r.y0 + 12), sc.brush(rt, byRun ? theme::kPlotText : theme::traceColor(static_cast<int>(k))));
            drawText(rt, sc, name, lx + 14, r.y0 + 3, theme::kPlotText, theme::kFontSmall, 180);
            lx += w + 24;
        }
        if (isSpread(d) && !p.signals.empty() && r.h() > 60) drawSpreadLine(rt, sc, d, r);
        else if (!d.steps.empty() && !p.signals.empty() && r.h() > 60) drawSteps(rt, sc, d, p.signals.size(), r);
        if (p.signals.empty()) drawText(rt, sc, L"Empty pane: click signals on the left to show them here.", r.x0 + 8, r.y0 + 6, theme::kPlotText, theme::kFontSmall, r.w() - 16);
        rt.PopAxisAlignedClip();
        if (v.cursors && i == 0) {
            drawText(rt, sc, L"A", ax.px(v.cursorA) - 4, r.y0 - 15, theme::kText, theme::kFontTiny, 12);
            drawText(rt, sc, L"B", ax.px(v.cursorB) - 4, r.y0 - 15, theme::kAccent, theme::kFontTiny, 12);
        }
    }
    if (v.cursors && g.readout.w() > 0) drawReadout(rt, sc, v, d, g.readout);
}

void drawSignalRow(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover, const Viewer& v) {
    if (hover) rt.FillRectangle(D2D1::RectF(b.r.x0, b.r.y0, b.r.x1, b.r.y1), sc.brush(rt, theme::mix(theme::kPanel, theme::kText, 0.08)));
    int index = -1;
    if (b.on && !v.panes.empty()) {
        const Pane& p = v.panes[static_cast<size_t>(std::clamp(v.active, 0, static_cast<int>(v.panes.size()) - 1))];
        index = static_cast<int>(std::find(p.signals.begin(), p.signals.end(), b.key) - p.signals.begin());
    }
    const D2D1_RECT_F box = D2D1::RectF(b.r.x0 + 4, b.r.y0 + 4, b.r.x0 + 13, b.r.y0 + 13);
    if (index >= 0) rt.FillRectangle(box, sc.brush(rt, theme::traceColor(index)));
    else rt.DrawRectangle(box, sc.brush(rt, theme::kDim), 1.0f);
    drawText(rt, sc, wide(b.label), b.r.x0 + 20, b.r.y0 + 2, b.on ? theme::kText : theme::kDim, theme::kFontSmall, b.r.w() - 24);
}

}  // namespace ohm
