// src/app/render_spread.cpp - draws what the builds of a Monte Carlo or worst-case run say: the band around a trace, the
// line that explains it, the bars of a histogram, the cursors' figures, and the table of single values.
#include "render_internal.h"
#include "viewer_spread.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include <wrl/client.h>

namespace ohm {

namespace {

using Microsoft::WRL::ComPtr;

uint32_t faint(uint32_t c, uint32_t alpha) { return (c & 0x00FFFFFFu) | (alpha << 24); }

/// Between two curves over the same x: one shape, its edges the lowest and highest per pixel column.
void fillBetween(ID2D1RenderTarget& rt, ID2D1Brush* ink, const std::vector<double>& x, const Signal& lo, const Signal& hi, const Axis& ax, const Axis& ay) {
    if (lo.re.empty() || lo.re.size() != hi.re.size()) return;
    size_t k0 = 0, k1 = 0;
    visibleRange(x, std::min(ax.v0, ax.v1), std::max(ax.v0, ax.v1), k0, k1);
    k1 = std::min(k1, lo.re.size() - 1);
    ComPtr<ID2D1Factory> fac;
    rt.GetFactory(&fac);
    ComPtr<ID2D1PathGeometry> g;
    ComPtr<ID2D1GeometrySink> to;
    if (fac == nullptr || FAILED(fac->CreatePathGeometry(&g)) || FAILED(g->Open(&to))) return;
    struct Col { float x, top, bottom; };
    std::vector<Col> run;   // left to right, until a point without a value
    const auto flush = [&] {
        if (run.size() > 1) {
            to->BeginFigure({ run[0].x, run[0].top }, D2D1_FIGURE_BEGIN_FILLED);
            for (size_t k = 1; k < run.size(); ++k) to->AddLine({ run[k].x, run[k].top });
            for (size_t k = run.size(); k-- > 0;) to->AddLine({ run[k].x, run[k].bottom });
            to->EndFigure(D2D1_FIGURE_END_CLOSED);
        }
        run.clear();
    };
    const auto py = [&](double v) { return std::clamp(ay.px(v), -kFarPx, kFarPx); };
    const bool dense = k1 > k0 && static_cast<float>(k1 - k0) > 2 * std::abs(ax.p1 - ax.p0);
    for (size_t k = k0; k <= k1 && k < lo.re.size(); ++k) {
        if (!std::isfinite(lo.re[k]) || !std::isfinite(hi.re[k]) || (ax.log && !(x[k] > 0)) || (ay.log && !(hi.re[k] > 0))) {
            flush();
            continue;
        }
        Col c{ std::clamp(ax.px(x[k]), -kFarPx, kFarPx), py(hi.re[k]), ay.log && !(lo.re[k] > 0) ? ay.p0 : py(lo.re[k]) };
        if (dense) c.x = std::floor(c.x) + 0.5f;
        if (dense && !run.empty() && run.back().x == c.x) {
            run.back().top = std::min(run.back().top, c.top);
            run.back().bottom = std::max(run.back().bottom, c.bottom);
        } else {
            run.push_back(c);
        }
    }
    flush();
    if (SUCCEEDED(to->Close())) rt.FillGeometry(g.Get(), ink);
}

}  // namespace

void drawBand(ID2D1RenderTarget& rt, StyleCache& sc, const Dataset& d, const std::string& signal, YPart part, const Axis& ax, const Axis& ay, uint32_t colour) {
    const SpreadBand* b = bandOf(d, signal, part);
    if (b == nullptr) return;
    fillBetween(rt, sc.brush(rt, faint(colour, 0x30)), d.x, b->lo, b->hi, ax, ay);
    fillBetween(rt, sc.brush(rt, faint(colour, 0x38)), d.x, b->lo90, b->hi90, ax, ay);
}

void drawBars(ID2D1RenderTarget& rt, StyleCache& sc, const Dataset& d, const Rc& r, const Axis& ax, const Axis& ay, uint32_t colour) {
    const Signal& s = d.signals.front();
    const float base = std::clamp(ay.px(0), r.y0, r.y1);
    for (size_t k = 1; k + 1 < d.x.size() && k + 1 < s.re.size(); k += 2)
        if (s.re[k] > 0) rt.FillRectangle(D2D1::RectF(ax.px(d.x[k]), ay.px(s.re[k]), ax.px(d.x[k + 1]) - 1, base), sc.brush(rt, faint(colour, 0x60)));
    for (const auto& [name, v] : d.totals) {   // the circuit as drawn
        const float x = ax.px(v);
        if (name != "drawn" || !(x >= r.x0 && x <= r.x1)) continue;
        rt.DrawLine({ x, r.y0 }, { x, r.y1 }, sc.brush(rt, theme::kPlotText), 1.0f);
        const std::wstring text = L"as drawn: " + num(v, d.xUnit.c_str());
        float w = 0, h = 0;
        textSize(sc, text, theme::kFontSmall, DWRITE_FONT_WEIGHT_NORMAL, w, h);
        drawText(rt, sc, text, x + 6 + w > r.x1 ? x - 6 - w : x + 6, r.y0 + 20, theme::kPlotText, theme::kFontSmall, w + 4);
    }
}

void drawSpreadLine(ID2D1RenderTarget& rt, StyleCache& sc, const Dataset& d, const Rc& r) {
    const std::wstring n = std::to_wstring(d.steps.size());
    const std::wstring text = d.spread == Dataset::Spread::Corners ? L"Worst case of " + n + L" builds. Line: as drawn"
                              : d.steps.size() >= 20 ? n + L" random builds; 90 % of them in the darker band. Line: as drawn"
                                                     : n + L" random builds. Line: as drawn";
    float w = 0, h = 0;
    textSize(sc, text, theme::kFontSmall, DWRITE_FONT_WEIGHT_NORMAL, w, h);
    w = std::min(w, r.w() - 14);
    rt.FillRectangle(D2D1::RectF(r.x0 + 4, r.y0 + 19, r.x0 + 12 + w, r.y0 + 35), sc.brush(rt, faint(theme::kPlot, 0xC0)));
    drawText(rt, sc, text, r.x0 + 6, r.y0 + 20, theme::kPlotText, theme::kFontSmall, w + 4);
}

float drawSpreadAt(ID2D1RenderTarget& rt, StyleCache& sc, const Dataset& d, const std::string& signal, YPart part, const Viewer& v, float x, float y, float w) {
    const SpreadBand* b = bandOf(d, signal, part);
    if (b == nullptr) return y;
    const auto row = [&](const wchar_t* name, const Signal& s) {
        if (s.re.empty()) return;
        drawText(rt, sc, name, x, y, theme::kDim, theme::kFontTiny, 58);
        float at = 60;
        for (const double c : { v.cursorA, v.cursorB }) {
            const double value = valueAt(d, s, YPart::Value, c, v.logX);
            drawText(rt, sc, std::isfinite(value) ? num(value, s.unit.c_str()) : L"-", x + at, y, theme::kText, theme::kFontTiny, at > 100 ? w - at : 68.0f);
            at += 70;
        }
        y += 15;
    };
    row(L"highest", b->hi);
    row(L"95 % under", b->hi90);
    row(L"5 % under", b->lo90);
    row(L"lowest", b->lo);
    return y + 3;
}

std::wstring samplesBetween(const Dataset& d, double a, double b) {
    if (a > b) std::swap(a, b);
    const auto n = std::upper_bound(d.samples.begin(), d.samples.end(), b) - std::lower_bound(d.samples.begin(), d.samples.end(), a);
    const double share = 100.0 * static_cast<double>(n) / static_cast<double>(d.samples.size());
    return std::to_wstring(n) + L" of " + std::to_wstring(d.samples.size()) + L" (" + num(std::round(share * 10) / 10, "%") + L")";
}

void drawSpreadTable(ID2D1RenderTarget& rt, StyleCache& sc, const Rc& r, const Dataset& d) {
    std::vector<const SpreadFigure*> rows;
    for (int pass = 0; pass < 2; ++pass)   // the node voltages first, then the currents and the rest
        for (const Signal& s : d.signals)
            if ((s.name.rfind("V(", 0) == 0) == (pass == 0))
                for (const SpreadFigure& f : figuresOf(d, s.name)) rows.push_back(&f);
    for (const SpreadFigure& f : figuresOf(d, "")) rows.push_back(&f);
    const bool random = d.spread == Dataset::Spread::Random;
    const float nameW = 150, colW = 92;
    const std::vector<std::wstring> heads = random ? std::vector<std::wstring>{ L"As drawn", L"Lowest", L"Highest", L"Mean", L"\u03C3" } : std::vector<std::wstring>{ L"As drawn", L"Lowest", L"Highest" };
    float y = r.y0;
    for (size_t k = 0; k < heads.size(); ++k) drawText(rt, sc, heads[k], r.x0 + nameW + colW * static_cast<float>(k), y, theme::kDim, theme::kFontSmall, colW);
    y += 20;
    for (size_t i = 0; i < rows.size(); ++i) {
        const SpreadFigure& f = *rows[i];
        if (y + 36 > r.y1 && i + 1 < rows.size()) {
            drawText(rt, sc, L"and " + std::to_wstring(rows.size() - i) + L" more: make this panel taller", r.x0, y, theme::kDim, theme::kFontSmall, r.w());
            break;
        }
        drawText(rt, sc, wide(f.signal.empty() ? figureTitle(f) : f.signal), r.x0, y, theme::kDim, theme::kFontSmall, nameW - 6);
        float x = r.x0 + nameW;
        const std::vector<double> cells = random ? std::vector<double>{ f.drawn, f.lo, f.hi, f.mean, f.sigma } : std::vector<double>{ f.drawn, f.lo, f.hi };
        for (const double v : cells) {
            drawText(rt, sc, std::isfinite(v) ? num(v, f.unit.c_str()) : L"-", x, y, theme::kText, theme::kFontSmall, colW - 6);
            x += colW;
        }
        y += 18;
    }
}

}  // namespace ohm
