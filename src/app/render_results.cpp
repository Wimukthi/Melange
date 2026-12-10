// src/app/render_results.cpp - the Results tab: the list of the document's analyses and the newest result of the
// chosen one: progress while it runs, its error, a table of values (operating point, transfer function,
// sensitivity) or a plot of its signals (sweeps and transients).  The full waveform viewer is Phase 4 step 3.
#include "render_internal.h"
#include "../core/sch_analysis.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace ohm {

namespace {

/// The signals a plot shows: the probes' voltages; else a noise run's two densities; else the first node voltages
/// (an AC run without its impedances); else the first signals.  At most six.
std::vector<const Signal*> chosenSignals(const Dataset& d, const Editor& e) {
    std::vector<const Signal*> out;
    for (const Part& p : e.doc().parts)
        if (p.type == Part::Type::Probe)
            if (const Signal* s = d.find("V(" + p.comp.id + ")"); s != nullptr && out.size() < 6) out.push_back(s);
    if (!out.empty()) return out;
    for (const char* n : { "onoise", "inoise" })
        if (const Signal* s = d.find(n)) out.push_back(s);
    if (!out.empty()) return out;
    for (const Signal& s : d.signals)
        if (s.name.rfind("V(", 0) == 0 && out.size() < 6) out.push_back(&s);
    for (const Signal& s : d.signals)
        if (out.empty() || (out.size() < 6 && out.front()->name.rfind("V(", 0) != 0)) out.push_back(&s);
    return out;
}

/// What a point of a signal shows: the value, or for a complex (AC) signal its magnitude in dB.
double shown(const Signal& s, size_t k) { return s.im.empty() ? s.re[k] : magnitudeDb(s, k); }

/// 1-2-5 steps for about `n` grid lines over [lo, hi].
double niceStep(double lo, double hi, int n) {
    const double raw = (hi - lo) / n;
    if (!(raw > 0)) return 1;
    const double p = std::pow(10.0, std::floor(std::log10(raw)));
    for (double m : { 1.0, 2.0, 5.0, 10.0 })
        if (raw <= m * p) return m * p;
    return 10 * p;
}

void drawTable(ID2D1RenderTarget& rt, StyleCache& sc, const Rc& r, const Dataset& d) {
    struct Row {
        std::string name;
        std::wstring value;
    };
    std::vector<Row> rows;
    for (int pass = 0; pass < 2; ++pass)   // the node voltages first, then the currents and the rest
        for (const Signal& s : d.signals)
            if (!s.re.empty() && (s.name.rfind("V(", 0) == 0) == (pass == 0)) rows.push_back({ s.name, num(s.re[0], s.unit.c_str()) });
    for (const auto& [name, v] : d.totals) {
        char buf[40];
        std::snprintf(buf, sizeof buf, "%.6g", v);
        rows.push_back({ name, wide(buf) });
    }
    const float rowH = 18, colW = 250;
    float x = r.x0, y = r.y0;
    for (const Row& row : rows) {
        if (y + rowH > r.y1) {
            y = r.y0;
            x += colW;
            if (x + colW > r.x1 + 40) break;   // the rest does not fit
        }
        drawText(rt, sc, wide(row.name), x, y, theme::kDim, theme::kFontSmall, colW * 0.55f);
        drawText(rt, sc, row.value, x + colW * 0.55f, y, theme::kText, theme::kFontSmall, colW * 0.42f);
        y += rowH;
    }
    if (rows.empty()) drawText(rt, sc, L"The analysis gave no values.", r.x0, r.y0, theme::kDim, theme::kFontSmall, r.w());
}

void drawPlot(ID2D1RenderTarget& rt, StyleCache& sc, const Rc& area, const Dataset& d, const Analysis* a, const Editor& e) {
    const std::vector<const Signal*> sigs = chosenSignals(d, e);
    if (sigs.empty() || d.x.empty()) {
        drawText(rt, sc, L"The analysis kept no signals.", area.x0, area.y0, theme::kDim, theme::kFontSmall, area.w());
        return;
    }
    const bool logX = a != nullptr && a->type != Analysis::Type::Tran && a->sweep.scale != Sweep::Scale::Linear && d.x.front() > 0;
    const bool db = !sigs.front()->im.empty();
    auto fx = [&](double x) { return logX ? std::log10(x) : x; };
    double x0 = fx(d.x.front()), x1 = fx(d.x.back()), y0 = 1e300, y1 = -1e300;
    for (const Signal* s : sigs)
        for (size_t k = 0; k < s->re.size(); ++k) {
            const double v = shown(*s, k);
            if (std::isfinite(v)) {
                y0 = std::min(y0, v);
                y1 = std::max(y1, v);
            }
        }
    if (!(y1 >= y0)) y0 = -1, y1 = 1;
    if (y1 - y0 < 1e-12 * (1 + std::abs(y0))) y0 -= 1, y1 += 1;
    const double pad = (y1 - y0) * 0.05;
    y0 -= pad;
    y1 += pad;
    if (x1 <= x0) x1 = x0 + 1;
    const Rc p{ area.x0 + 54, area.y0 + 18, area.x1 - 8, area.y1 - 18 };
    if (p.w() < 40 || p.h() < 30) return;
    auto px = [&](double x) { return static_cast<float>(p.x0 + (fx(x) - x0) / (x1 - x0) * p.w()); };
    auto py = [&](double y) { return static_cast<float>(p.y1 - (y - y0) / (y1 - y0) * p.h()); };
    ID2D1SolidColorBrush* grid = sc.brush(rt, theme::kLine);
    rt.DrawRectangle(D2D1::RectF(p.x0, p.y0, p.x1, p.y1), grid, 1.0f);
    // Grid and labels.
    const std::string yUnit = db ? "dB" : sigs.front()->unit;
    const double ys = niceStep(y0, y1, 5);
    for (double y = std::ceil(y0 / ys) * ys; y <= y1; y += ys) {
        const float yy = py(y);
        rt.DrawLine({ p.x0, yy }, { p.x1, yy }, grid, 0.6f);
        drawText(rt, sc, num(std::abs(y) < ys * 1e-6 ? 0.0 : y, yUnit.c_str()), area.x0, yy - 7, theme::kDim, theme::kFontTiny, 52);
    }
    if (logX) {
        for (double dec = std::floor(x0); dec <= x1; dec += 1) {
            if (dec < x0) continue;
            const float xx = static_cast<float>(p.x0 + (dec - x0) / (x1 - x0) * p.w());
            rt.DrawLine({ xx, p.y0 }, { xx, p.y1 }, grid, 0.6f);
            drawText(rt, sc, num(std::pow(10.0, dec), d.xUnit.c_str()), xx - 20, p.y1 + 3, theme::kDim, theme::kFontTiny, 60);
        }
    } else {
        const double xs = niceStep(x0, x1, 8);
        for (double x = std::ceil(x0 / xs) * xs; x <= x1 + xs * 1e-9; x += xs) {
            const float xx = static_cast<float>(p.x0 + (x - x0) / (x1 - x0) * p.w());
            rt.DrawLine({ xx, p.y0 }, { xx, p.y1 }, grid, 0.6f);
            drawText(rt, sc, num(std::abs(x) < xs * 1e-6 ? 0.0 : x, d.xUnit.c_str()), xx - 20, p.y1 + 3, theme::kDim, theme::kFontTiny, 60);
        }
    }
    // The traces, at most two points a pixel column, and the legend above.
    rt.PushAxisAlignedClip(D2D1::RectF(p.x0, p.y0, p.x1, p.y1), D2D1_ANTIALIAS_MODE_ALIASED);
    float lx = p.x0;
    for (size_t i = 0; i < sigs.size(); ++i) {
        const Signal& s = *sigs[i];
        ID2D1SolidColorBrush* ink = sc.brush(rt, theme::traceColor(static_cast<int>(i)));
        const size_t n = std::min(s.re.size(), d.x.size());
        const size_t stride = std::max<size_t>(1, n / static_cast<size_t>(std::max(1.0f, p.w() * 2)));
        D2D1_POINT_2F last{};
        bool have = false;
        for (size_t k = 0; k < n; k += stride) {
            const double v = shown(s, k);
            if (!std::isfinite(v) || (logX && d.x[k] <= 0)) {
                have = false;
                continue;
            }
            const D2D1_POINT_2F pt{ px(d.x[k]), py(v) };
            if (have) rt.DrawLine(last, pt, ink, 1.4f);
            last = pt;
            have = true;
        }
    }
    rt.PopAxisAlignedClip();
    for (size_t i = 0; i < sigs.size(); ++i) {
        const std::wstring name = wide(sigs[i]->name);
        float w = 0, h = 0;
        textSize(sc, name, theme::kFontSmall, DWRITE_FONT_WEIGHT_NORMAL, w, h);
        rt.FillRectangle(D2D1::RectF(lx, area.y0 + 5, lx + 10, area.y0 + 9), sc.brush(rt, theme::traceColor(static_cast<int>(i))));
        drawText(rt, sc, name, lx + 14, area.y0, theme::kText, theme::kFontSmall, 200);
        lx += 24 + std::min(w, 200.0f);
    }
}

}  // namespace

void drawAnalysisRow(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover) {
    const uint32_t bg = b.on ? theme::mix(theme::kPanel, theme::kAccent, 0.22) : theme::mix(theme::kPanel, theme::kText, hover ? 0.10f : 0.04f);
    rt.FillRectangle(D2D1::RectF(b.r.x0, b.r.y0, b.r.x1, b.r.y1), sc.brush(rt, bg));
    if (b.on) rt.DrawRectangle(D2D1::RectF(b.r.x0 + 0.5f, b.r.y0 + 0.5f, b.r.x1 - 0.5f, b.r.y1 - 0.5f), sc.brush(rt, theme::kAccent), 1.0f);
    drawText(rt, sc, wide(b.label), b.r.x0 + 6, b.r.y0 + 4, theme::kText, theme::kFontSmall, b.r.w() - 10);
}

void drawResultsPanel(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e,
                      const std::vector<SimRun>& runs) {
    drawText(rt, sc, L"Analyses", l.scope.x0 + 8, l.scope.y0 + 3, theme::kDim, theme::kFontSmall, 200);
    const Rc& r = l.plot;
    if (e.doc().analyses.empty()) {
        drawText(rt, sc, L"This circuit has no analyses yet.", r.x0, r.y0 + 4, theme::kText, theme::kFont, r.w());
        drawText(rt, sc, L"Choose one in the Simulate menu: it is added with settings that suit the circuit and runs at once.", r.x0,
                 r.y0 + 26, theme::kDim, theme::kFontSmall, r.w());
        return;
    }
    const SimRun* run = shownRun(s, runs);
    const Analysis* a = s.analysis >= 0 && s.analysis < static_cast<int>(e.doc().analyses.size()) ? &e.doc().analyses[static_cast<size_t>(s.analysis)] : nullptr;
    if (run == nullptr) {
        drawText(rt, sc, a == nullptr ? L"Choose an analysis on the left." : L"Not run yet: press Run (F5). Its settings are in the properties.", r.x0,
                 r.y0 + 4, theme::kDim, theme::kFontSmall, r.w());
        return;
    }
    if (run->running) {
        const float bw = std::min(r.w(), 320.0f);
        drawText(rt, sc, wide(run->title) + L": running", r.x0, r.y0 + 4, theme::kText, theme::kFont, r.w());
        rt.DrawRectangle(D2D1::RectF(r.x0 + 0.5f, r.y0 + 28.5f, r.x0 + bw - 0.5f, r.y0 + 40.5f), sc.brush(rt, theme::kLine), 1.0f);
        rt.FillRectangle(D2D1::RectF(r.x0 + 2, r.y0 + 30, r.x0 + 2 + (bw - 4) * static_cast<float>(std::clamp(run->progress, 0.0, 1.0)), r.y0 + 39),
                         sc.brush(rt, theme::kAccent));
        drawText(rt, sc, std::to_wstring(static_cast<int>(run->progress * 100)) + L" %   Cancel stops it", r.x0, r.y0 + 46, theme::kDim, theme::kFontSmall, r.w());
        return;
    }
    if (!run->error.empty()) {
        drawText(rt, sc, wide(run->title), r.x0, r.y0 + 4, theme::kText, theme::kFont, r.w());
        drawText(rt, sc, wide(run->error), r.x0, r.y0 + 26, run->cancelled ? theme::kDim : theme::kError, theme::kFontSmall, r.w());
        return;
    }
    char took[48];
    std::snprintf(took, sizeof took, "   %zu points, %.3g s", run->data.x.size(), run->seconds);
    drawText(rt, sc, wide(run->title + took), l.list.x1 + 8, l.scope.y0 + 3, theme::kDim, theme::kFontSmall, l.scope.x1 - l.list.x1 - 300);
    const Analysis* same = run->analysis == s.analysis ? a : nullptr;   // the settings, for the axis (they may have changed since)
    const bool table = run->type == Analysis::Type::OP || run->type == Analysis::Type::TF || (run->type == Analysis::Type::Sens && run->data.signals.empty());
    if (table) drawTable(rt, sc, r, run->data);
    else drawPlot(rt, sc, r, run->data, same, e);
}

}  // namespace ohm
