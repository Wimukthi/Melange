// src/app/render_math.cpp - the scope's math on the screen: each one's box in the channel bar, and the pane of the spectra
// above the traces, one over the other in their traces' colours: dB down from a top line in 20 dB divisions, frequency in decades (or linear from 0), the spectrum
// filled faintly under its line, the strongest bin marked with its frequency and level, and the values at the mouse.
#include "render_internal.h"

#include "scope_math.h"

#include <algorithm>
#include <cmath>

namespace ohm {

namespace {

using Microsoft::WRL::ComPtr;

/// One spectrum of the pane.
struct Shown {
    const ScopeMath* m = nullptr;
    ScopeSpectrum sp;
    uint32_t colour = 0;
    std::string unit, name;         ///< "dBV"; "FFT of P1"
};

}  // namespace

void drawMathBoxes(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e,
                   const std::vector<Curve>& curves, const std::vector<Channel>& chans, const std::vector<TraceView>& views) {
    const std::vector<std::string> ids = traceIds(s, e.probeIds());   // in the order of the traces' colours
    for (const Button& b : l.buttons) {
        if (b.act != Act::Math || b.key.rfind("mathbox|", 0) != 0) continue;
        const ScopeMath* m = mathNamed(s, b.key.substr(8));
        if (m == nullptr) continue;
        const bool fft = m->op == ScopeMath::Op::FFT, hover = b.r.has(s.mouseX, s.mouseY);
        const std::vector<std::string> from = mathSources(s, e.probeIds(), m->name);
        const auto at = std::find(ids.begin(), ids.end(), fft ? m->a : m->name);
        const uint32_t col = theme::traceColor(at == ids.end() ? 0 : static_cast<int>(at - ids.begin()));
        const uint32_t ink = m->shown ? col : theme::kPlotText;
        const Rc& r = b.r;
        const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(D2D1::RectF(r.x0 + 0.5f, r.y0 + 0.5f, r.x1 - 0.5f, r.y1 - 0.5f), 4, 4);
        rt.FillRoundedRectangle(rr, sc.brush(rt, theme::mix(theme::kPlot, col, m->shown ? (hover ? 0.22f : 0.13f) : (hover ? 0.07f : 0.03f))));
        rt.DrawRoundedRectangle(rr, sc.brush(rt, m->shown ? col : theme::kPlotGrid), b.kind.empty() ? 1.0f : 2.2f);
        const float cy = 0.5f * (r.y0 + r.y1);
        // The dot shows or hides it: a square, the math's mark.
        const D2D1_RECT_F dot = D2D1::RectF(r.x0 + 7, cy - 4, r.x0 + 15, cy + 4);
        if (m->shown) rt.FillRectangle(dot, sc.brush(rt, col));
        else rt.DrawRectangle(dot, sc.brush(rt, ink), 1.4f);
        std::string text = (fft ? "" : m->name + "  ") + mathLabel(*m, from);
        if (fft && r.w() > 150) text += std::string("  ") + windowName(m->window);
        for (size_t k = 0; !fft && k < curves.size(); ++k)
            if (chans[k].math && !chans[k].ref && curves[k].probe == m->name) {
                if (!chans[k].problem.empty()) text = m->name + ": " + chans[k].problem;
                else if (r.w() > 130 && !curves[k].points.empty()) text += "  " + vdivText(views[k], unitOf(chans[k]));
            }
        float tw = 0, th = 0;
        const std::wstring w = wide(text);
        textSize(sc, w, theme::kFontSmall, DWRITE_FONT_WEIGHT_SEMI_BOLD, tw, th);
        drawText(rt, sc, w, r.x0 + 22, cy - th / 2, ink, theme::kFontSmall, r.x1 - r.x0 - 26, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    }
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

void drawSpectra(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e,
                 const std::vector<Curve>& curves, const std::vector<Channel>& chans, double perDiv) {
    const Rc& r = l.fft;
    rt.FillRectangle(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), sc.brush(rt, theme::kPlot));
    ID2D1SolidColorBrush* grid = sc.brush(rt, theme::kPlotGrid);
    ID2D1SolidColorBrush* faint = sc.brush(rt, theme::mix(theme::kPlot, theme::kPlotGrid, 0.45f));
    for (int i = 0; i <= 5; ++i) {
        const float y = r.y0 + r.h() * static_cast<float>(i) / 5;
        rt.DrawLine({r.x0, y}, {r.x1, y}, grid, 1.0f);
    }
    std::vector<Shown> all;
    std::string first;   // the trace of the first, for the words of an empty pane
    double top = -200, fLo = 1, fHi = 10;
    bool logF = true;
    for (const ScopeMath& m : s.maths) {
        if (m.op != ScopeMath::Op::FFT || !m.shown) continue;
        if (first.empty()) logF = m.logFreq, first = mathLabel(m, traceIds(s, e.probeIds())).substr(7);
        Shown one;
        one.m = &m;
        if (!scopeSpectrum(m, curves, perDiv, one.sp)) continue;
        const size_t src = static_cast<size_t>(one.sp.source);
        const std::string unit = unitOf(chans[src]);
        one.unit = unit == "V" || unit == "A" ? "dB" + unit : "dB";
        one.colour = curveColour(chans, src);
        one.name = "FFT of " + curves[src].probe;
        top = std::max(top, one.sp.top);
        const double lo = one.sp.s.freq[1], hi = one.sp.s.freq.back();
        fLo = all.empty() ? lo : std::min(fLo, lo);
        fHi = all.empty() ? hi : std::max(fHi, hi);
        all.push_back(std::move(one));
    }
    const bool have = !all.empty();
    if (!logF) fLo = 0;
    const auto xOf = [&](double f) {
        const double u = logF ? std::log10(std::max(f, fLo) / fLo) / std::log10(fHi / fLo) : f / fHi;
        return r.x0 + static_cast<float>(u) * r.w();
    };
    const auto yOf = [&](double db) { return std::clamp(r.y0 + static_cast<float>((top - db) / 100.0) * r.h(), r.y0, r.y1); };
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
        drawText(rt, sc, L"The spectrum shows here once " + wide(first) + L" has a signal.", r.x0 + 12, r.y0 + r.h() / 2 - 8,
                 theme::kPlotText, theme::kFontSmall, r.w() - 24);
        return;
    }
    const std::string dbu = std::all_of(all.begin(), all.end(), [&](const Shown& o) { return o.unit == all[0].unit; }) ? all[0].unit : "dB";
    // The dB of each line at the left.
    for (int i = 0; i < 5; ++i) {
        char buf[32];
        const double db = top - 20.0 * i;
        std::snprintf(buf, sizeof(buf), "%.0f %s", db == 0 ? 0.0 : db, i == 0 ? dbu.c_str() : "");
        drawText(rt, sc, wide(buf), r.x0 + 4, r.y0 + r.h() * static_cast<float>(i) / 5 + 1, theme::kPlotText, theme::kFontTiny, 80.0f);
    }
    // Each spectrum: a line through the bins, the area under it filled faintly; its strongest bin marked.
    ComPtr<ID2D1Factory> fac;
    rt.GetFactory(fac.GetAddressOf());
    const size_t i0 = logF ? 1 : 0;
    rt.PushAxisAlignedClip(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), D2D1_ANTIALIAS_MODE_ALIASED);
    for (const Shown& o : all) {
        const ScopeSpectrum& sp = o.sp;
        ComPtr<ID2D1PathGeometry> line, area;
        ComPtr<ID2D1GeometrySink> ls, as;
        if (!fac || FAILED(fac->CreatePathGeometry(&line)) || FAILED(line->Open(&ls)) || FAILED(fac->CreatePathGeometry(&area)) || FAILED(area->Open(&as))) continue;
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
        rt.FillGeometry(area.Get(), sc.brush(rt, (o.colour & 0x00FFFFFFu) | (all.size() > 1 ? 0x1C000000u : 0x30000000u)));
        rt.DrawGeometry(line.Get(), sc.brush(rt, o.colour), 1.3f);
    }
    std::vector<Rc> taken;   // the peaks' words, kept off each other
    for (const Shown& o : all) {
        const ScopeSpectrum& sp = o.sp;
        if (sp.peak <= 0) continue;
        const size_t pk = static_cast<size_t>(sp.peak);
        const float px = xOf(sp.s.freq[pk]), py = yOf(sp.db[pk]);
        rt.FillEllipse(D2D1::Ellipse({px, py}, 3.5f, 3.5f), sc.brush(rt, all.size() > 1 ? o.colour : theme::kText));
        char buf[48];
        std::snprintf(buf, sizeof(buf), "  %.1f %s", sp.db[pk], o.unit.c_str());
        const std::wstring t = wide(measureText(sp.s.freq[pk], MeasureUnit::Freq, nullptr) + buf);
        float w = 0, h = 0;
        textSize(sc, t, theme::kFontTiny, DWRITE_FONT_WEIGHT_SEMI_BOLD, w, h);
        const float tx = px + 8 + w > r.x1 - 4 ? px - 8 - w : px + 8;
        float ty = std::max(r.y0 + 2, py - h - 2);
        for (const Rc& k : taken)
            if (tx < k.x1 && tx + w > k.x0 && ty < k.y1 && ty + h > k.y0) ty = k.y1;
        taken.push_back({tx, ty, tx + w, ty + h});
        drawText(rt, sc, t, tx, ty, all.size() > 1 ? o.colour : theme::kText, theme::kFontTiny, w + 4, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    }
    rt.PopAxisAlignedClip();
    // What they are, at the top right, one under the other.
    float hy = r.y0 + 3;
    for (const Shown& o : all) {
        const std::string head = o.name + "   " + windowName(o.m->window) +
                                 (&o == &all[0] ? "   20 dB/div   \xCE\x94" "f " + measureText(o.sp.s.binWidth, MeasureUnit::Freq, nullptr) : std::string());
        const std::wstring t = wide(head);
        float w = 0, h = 0;
        textSize(sc, t, theme::kFontTiny, DWRITE_FONT_WEIGHT_NORMAL, w, h);
        drawText(rt, sc, t, r.x1 - w - 8, hy, o.colour, theme::kFontTiny, w + 4);
        hy += h + 1;
    }
    // The values at the mouse: the nearest bin of the first, and the others there.
    if (r.has(s.mouseX, s.mouseY)) {
        const double u = (s.mouseX - r.x0) / r.w();
        const double f = logF ? fLo * std::pow(fHi / fLo, u) : u * fHi;
        const auto nearest = [&](const ScopeSpectrum& sp) {
            size_t best = i0;
            for (size_t i = i0; i < sp.s.freq.size(); ++i)
                if (std::abs(sp.s.freq[i] - f) < std::abs(sp.s.freq[best] - f)) best = i;
            return best;
        };
        const size_t at = nearest(all[0].sp);
        const float bx = xOf(all[0].sp.s.freq[at]);
        rt.DrawLine({bx, r.y0}, {bx, r.y1}, sc.brush(rt, theme::mix(theme::kPlotText, theme::kPlot, 0.4f)), 1.0f);
        std::vector<std::pair<std::wstring, uint32_t>> rows;
        for (const Shown& o : all) {
            char buf[48];
            std::snprintf(buf, sizeof(buf), "   %.1f %s", o.sp.db[nearest(o.sp)], o.unit.c_str());
            rows.emplace_back(wide((all.size() > 1 ? curves[static_cast<size_t>(o.sp.source)].probe + "   " : std::string()) + measureText(o.sp.s.freq[nearest(o.sp)], MeasureUnit::Freq, nullptr) + buf), o.colour);
        }
        float w = 0, h = 0;
        for (const auto& row : rows) {
            float rw = 0;
            textSize(sc, row.first, theme::kFontTiny, DWRITE_FONT_WEIGHT_NORMAL, rw, h);
            w = std::max(w, rw);
        }
        const float high = h * static_cast<float>(rows.size());
        float tx = s.mouseX + 12, ty = s.mouseY + 10;
        if (tx + w + 10 > r.x1) tx = s.mouseX - w - 16;
        if (ty + high + 6 > r.y1) ty = s.mouseY - high - 8;
        rt.FillRectangle(D2D1::RectF(tx - 5, ty - 3, tx + w + 6, ty + high + 3), sc.brush(rt, theme::mix(theme::kPlot, theme::kPlotText, 0.12)));
        for (const auto& row : rows) {
            drawText(rt, sc, row.first, tx, ty, row.second, theme::kFontTiny, w + 6);
            ty += h;
        }
    }
}

}  // namespace ohm
