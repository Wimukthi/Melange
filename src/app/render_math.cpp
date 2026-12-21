// src/app/render_math.cpp - the scope's math channel on the screen: its box in the channel bar, and the FFT's pane
// above the traces: dB down from a top line in 20 dB divisions, frequency in decades (or linear from 0), the spectrum
// filled faintly under its line, the strongest bin marked with its frequency and level, and the values at the mouse.
#include "render_internal.h"

#include "scope_math.h"

#include <algorithm>
#include <cmath>

namespace ohm {

namespace {

using Microsoft::WRL::ComPtr;

/// The colour of the math: the trace M's (after the probes'), or the FFT's source's.
uint32_t mathColour(const UiState& s, size_t probes, int source) {
    return s.math.op == ScopeMath::Op::FFT ? theme::traceColor(source < 0 ? 0 : source) : theme::traceColor(static_cast<int>(probes));
}

}  // namespace

void drawMathBox(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e,
                 const std::vector<Curve>& curves, const std::vector<Channel>& chans, const std::vector<TraceView>& views) {
    const Button* box = nullptr;
    for (const Button& b : l.buttons)
        if (b.act == Act::Math && b.key == "box") box = &b;
    if (box == nullptr) return;
    const bool m = !chans.empty() && chans.back().math;
    int a = -1, b2 = -1;
    mathInputs(s.math, curves, a, b2);
    const uint32_t col = mathColour(s, m ? curves.size() - 1 : curves.size(), a);
    const Rc& r = box->r;
    const bool hover = r.has(s.mouseX, s.mouseY);
    const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(D2D1::RectF(r.x0 + 0.5f, r.y0 + 0.5f, r.x1 - 0.5f, r.y1 - 0.5f), 4, 4);
    rt.FillRoundedRectangle(rr, sc.brush(rt, theme::mix(theme::kPlot, col, hover ? 0.22f : 0.13f)));
    rt.DrawRoundedRectangle(rr, sc.brush(rt, col), box->kind.empty() ? 1.0f : 2.2f);
    const float cy = 0.5f * (r.y0 + r.y1);
    // The dot turns the math off: drawn as a filled square, the math's mark.
    rt.FillRectangle(D2D1::RectF(r.x0 + 7, cy - 4, r.x0 + 15, cy + 4), sc.brush(rt, col));
    const bool fft = s.math.op == ScopeMath::Op::FFT;
    std::string text = (fft ? "" : "M ") + mathLabel(s.math, e.probeIds());
    if (fft) text += std::string("  ") + windowName(s.math.window);
    else if (m) text += "  " + vdivText(views.back(), unitOf(chans.back()));
    float tw = 0, th = 0;
    const std::wstring w = wide(text);
    textSize(sc, w, theme::kFontSmall, DWRITE_FONT_WEIGHT_SEMI_BOLD, tw, th);
    drawText(rt, sc, w, r.x0 + 22, cy - th / 2, col, theme::kFontSmall, r.x1 - r.x0 - 26, DWRITE_FONT_WEIGHT_SEMI_BOLD);
}

void drawRefBoxes(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const std::vector<Curve>& curves,
                  const std::vector<Channel>& chans, const std::vector<TraceView>& views) {
    for (const Button& b : l.buttons) {
        if (b.act != Act::Math || b.key.rfind("refbox|", 0) != 0) continue;
        const std::string name = b.key.substr(7);
        size_t k = 0;
        while (k < curves.size() && !(chans[k].ref && curves[k].probe == name)) ++k;
        if (k == curves.size()) continue;
        const bool shown = chans[k].shown, hover = b.r.has(s.mouseX, s.mouseY);
        const uint32_t col = curveColour(chans, k);
        const Rc& r = b.r;
        const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(D2D1::RectF(r.x0 + 0.5f, r.y0 + 0.5f, r.x1 - 0.5f, r.y1 - 0.5f), 4, 4);
        rt.FillRoundedRectangle(rr, sc.brush(rt, theme::mix(theme::kPlot, col, shown ? (hover ? 0.18f : 0.09f) : (hover ? 0.07f : 0.03f))));
        rt.DrawRoundedRectangle(rr, sc.brush(rt, shown ? col : theme::kPlotGrid), b.kind.empty() ? 1.0f : 2.2f);
        const float cy = 0.5f * (r.y0 + r.y1);
        // The dot shows or hides it: a ring, the reference's mark.
        rt.DrawEllipse(D2D1::Ellipse({r.x0 + 11, cy}, 4.0f, 4.0f), sc.brush(rt, shown ? col : theme::kPlotText), 1.6f);
        std::string text = refLabel(s.refs, name);
        if (r.w() > 150) text += "  " + vdivText(views[k], unitOf(chans[k]));
        float tw = 0, th = 0;
        const std::wstring w = wide(text);
        textSize(sc, w, theme::kFontSmall, DWRITE_FONT_WEIGHT_SEMI_BOLD, tw, th);
        drawText(rt, sc, w, r.x0 + 22, cy - th / 2, shown ? col : theme::kPlotText, theme::kFontSmall, r.x1 - r.x0 - 26, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    }
}

void drawSpectrum(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e,
                  const std::vector<Curve>& curves, const std::vector<Channel>& chans, double perDiv) {
    const Rc& r = l.fft;
    rt.FillRectangle(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), sc.brush(rt, theme::kPlot));
    ID2D1SolidColorBrush* grid = sc.brush(rt, theme::kPlotGrid);
    ID2D1SolidColorBrush* faint = sc.brush(rt, theme::mix(theme::kPlot, theme::kPlotGrid, 0.45f));
    for (int i = 0; i <= 5; ++i) {
        const float y = r.y0 + r.h() * static_cast<float>(i) / 5;
        rt.DrawLine({r.x0, y}, {r.x1, y}, grid, 1.0f);
    }
    ScopeSpectrum sp;
    const bool have = scopeSpectrum(s.math, curves, perDiv, sp);
    const bool logF = s.math.logFreq;
    const double fLo = have ? (logF ? sp.s.freq[1] : 0.0) : 1, fHi = have ? sp.s.freq.back() : 10;
    const auto xOf = [&](double f) {
        const double u = logF ? std::log10(std::max(f, fLo) / fLo) / std::log10(fHi / fLo) : f / fHi;
        return r.x0 + static_cast<float>(u) * r.w();
    };
    const auto yOf = [&](double db) { return std::clamp(r.y0 + static_cast<float>((sp.top - db) / 100.0) * r.h(), r.y0, r.y1); };
    // The frequency lines and their labels under the pane: decades (and faint 2 .. 9), or 10 divisions.
    const auto label = [&](double f, float x) {
        const std::wstring t = wide(measureText(f, MeasureUnit::Freq, nullptr));
        float w = 0, h = 0;
        textSize(sc, t, theme::kFontTiny, DWRITE_FONT_WEIGHT_NORMAL, w, h);
        drawText(rt, sc, t, std::clamp(x - w / 2, r.x0, r.x1 - w), r.y1 + 2, theme::kPlotText, theme::kFontTiny, w + 4);
    };
    if (have && logF) {
        for (double dec = std::pow(10.0, std::floor(std::log10(fLo))); dec <= fHi; dec *= 10)
            for (int k = 1; k <= 9; ++k) {
                const double f = dec * k;
                if (f < fLo || f > fHi) continue;
                const float x = xOf(f);
                rt.DrawLine({x, r.y0}, {x, r.y1}, k == 1 ? grid : faint, 1.0f);
                if (k == 1) label(f, x);
            }
    } else {
        for (int i = 0; i <= 10; ++i) {
            const float x = r.x0 + r.w() * static_cast<float>(i) / 10;
            rt.DrawLine({x, r.y0}, {x, r.y1}, grid, 1.0f);
            if (have && i % 2 == 0) label(fHi * i / 10, x);
        }
    }
    rt.DrawRectangle(D2D1::RectF(r.x0 + 0.5f, r.y0 + 0.5f, r.x1 - 0.5f, r.y1 - 0.5f), grid, 1.0f);
    if (!have) {
        drawText(rt, sc, L"The spectrum shows here once " + wide(mathLabel(s.math, e.probeIds()).substr(7)) + L" has a signal.", r.x0 + 12, r.y0 + r.h() / 2 - 8,
                 theme::kPlotText, theme::kFontSmall, r.w() - 24);
        return;
    }
    const char* dbu = static_cast<size_t>(sp.source) < chans.size() && std::string(unitOf(chans[static_cast<size_t>(sp.source)])) == "A" ? "dBA" : "dBV";
    const uint32_t col = mathColour(s, 0, sp.source);
    // The dB of each line at the left.
    for (int i = 0; i < 5; ++i) {
        char buf[32];
        const double db = sp.top - 20.0 * i;
        std::snprintf(buf, sizeof(buf), "%.0f %s", db == 0 ? 0.0 : db, i == 0 ? dbu : "");
        drawText(rt, sc, wide(buf), r.x0 + 4, r.y0 + r.h() * static_cast<float>(i) / 5 + 1, theme::kPlotText, theme::kFontTiny, 80.0f);
    }
    // The spectrum: a line through the bins, the area under it filled faintly.
    ComPtr<ID2D1Factory> fac;
    rt.GetFactory(fac.GetAddressOf());
    ComPtr<ID2D1PathGeometry> line, area;
    ComPtr<ID2D1GeometrySink> ls, as;
    const size_t i0 = logF ? 1 : 0;
    rt.PushAxisAlignedClip(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), D2D1_ANTIALIAS_MODE_ALIASED);
    if (fac && SUCCEEDED(fac->CreatePathGeometry(&line)) && SUCCEEDED(line->Open(&ls)) && SUCCEEDED(fac->CreatePathGeometry(&area)) &&
        SUCCEEDED(area->Open(&as))) {
        ls->BeginFigure({xOf(sp.s.freq[i0]), yOf(sp.db[i0])}, D2D1_FIGURE_BEGIN_HOLLOW);
        as->BeginFigure({xOf(sp.s.freq[i0]), r.y1}, D2D1_FIGURE_BEGIN_FILLED);
        as->AddLine({xOf(sp.s.freq[i0]), yOf(sp.db[i0])});
        for (size_t i = i0 + 1; i < sp.db.size(); ++i) {
            const D2D1_POINT_2F p{xOf(sp.s.freq[i]), yOf(sp.db[i])};
            ls->AddLine(p);
            as->AddLine(p);
        }
        as->AddLine({xOf(sp.s.freq.back()), r.y1});
        ls->EndFigure(D2D1_FIGURE_END_OPEN);
        as->EndFigure(D2D1_FIGURE_END_CLOSED);
        ls->Close();
        as->Close();
        rt.FillGeometry(area.Get(), sc.brush(rt, (col & 0x00FFFFFFu) | 0x30000000u));
        rt.DrawGeometry(line.Get(), sc.brush(rt, col), 1.3f);
    }
    // The strongest bin.
    if (sp.peak > 0) {
        const size_t pk = static_cast<size_t>(sp.peak);
        const float px = xOf(sp.s.freq[pk]), py = yOf(sp.db[pk]);
        rt.FillEllipse(D2D1::Ellipse({px, py}, 3.5f, 3.5f), sc.brush(rt, theme::kText));
        char buf[48];
        std::snprintf(buf, sizeof(buf), "  %.1f %s", sp.db[pk], dbu);
        const std::wstring t = wide(measureText(sp.s.freq[pk], MeasureUnit::Freq, nullptr) + buf);
        float w = 0, h = 0;
        textSize(sc, t, theme::kFontTiny, DWRITE_FONT_WEIGHT_SEMI_BOLD, w, h);
        const float tx = px + 8 + w > r.x1 - 4 ? px - 8 - w : px + 8;
        drawText(rt, sc, t, tx, std::max(r.y0 + 2, py - h - 2), theme::kText, theme::kFontTiny, w + 4, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    }
    rt.PopAxisAlignedClip();
    // What it is, at the top right.
    {
        const std::string head = mathLabel(s.math, e.probeIds()) + "   " + windowName(s.math.window) + "   20 dB/div   \xCE\x94" "f " +
                                 measureText(sp.s.binWidth, MeasureUnit::Freq, nullptr);
        const std::wstring t = wide(head);
        float w = 0, h = 0;
        textSize(sc, t, theme::kFontTiny, DWRITE_FONT_WEIGHT_NORMAL, w, h);
        drawText(rt, sc, t, r.x1 - w - 8, r.y0 + 3, col, theme::kFontTiny, w + 4);
    }
    // The value at the mouse: the nearest bin.
    if (r.has(s.mouseX, s.mouseY)) {
        const double u = (s.mouseX - r.x0) / r.w();
        const double f = logF ? fLo * std::pow(fHi / fLo, u) : u * fHi;
        size_t best = i0;
        for (size_t i = i0; i < sp.s.freq.size(); ++i)
            if (std::abs(sp.s.freq[i] - f) < std::abs(sp.s.freq[best] - f)) best = i;
        const float bx = xOf(sp.s.freq[best]);
        rt.DrawLine({bx, r.y0}, {bx, r.y1}, sc.brush(rt, theme::mix(theme::kPlotText, theme::kPlot, 0.4f)), 1.0f);
        char buf[48];
        std::snprintf(buf, sizeof(buf), "   %.1f %s", sp.db[best], dbu);
        const std::wstring t = wide(measureText(sp.s.freq[best], MeasureUnit::Freq, nullptr) + buf);
        float w = 0, h = 0;
        textSize(sc, t, theme::kFontTiny, DWRITE_FONT_WEIGHT_NORMAL, w, h);
        float tx = s.mouseX + 12, ty = s.mouseY + 10;
        if (tx + w + 10 > r.x1) tx = s.mouseX - w - 16;
        if (ty + h + 6 > r.y1) ty = s.mouseY - h - 8;
        rt.FillRectangle(D2D1::RectF(tx - 5, ty - 3, tx + w + 6, ty + h + 3), sc.brush(rt, theme::mix(theme::kPlot, theme::kPlotText, 0.12)));
        drawText(rt, sc, t, tx, ty, col, theme::kFontTiny, w + 6);
    }
}

}  // namespace ohm
