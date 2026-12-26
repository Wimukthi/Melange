// src/app/render_finder.cpp - the dialogs drawn over the window, which dims behind them: the part search (its text,
// the rows with their symbols) and the waveform editor of a source (its preview).
#include "render_internal.h"

#include "symbols.h"

#include <algorithm>

namespace ohm {

void dialogBox(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Rc& b, uint32_t shade) {
    rt.FillRectangle(D2D1::RectF(0, 0, s.w, s.h), sc.brush(rt, shade));
    for (int k = 4; k >= 1; --k) {
        const float o = static_cast<float>(k) * 3;
        rt.FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(b.x0 - o / 2, b.y0 + o / 2, b.x1 + o / 2, b.y1 + o), 10, 10), sc.brush(rt, 0x20000000u));
    }
    const D2D1_ROUNDED_RECT r = D2D1::RoundedRect(D2D1::RectF(b.x0, b.y0, b.x1, b.y1), 8, 8);
    rt.FillRoundedRectangle(r, sc.brush(rt, theme::kPanel));
    rt.DrawRoundedRectangle(r, sc.brush(rt, theme::mix(theme::kLine, theme::kText, 0.15)), 1.0f);
}

namespace {

void rowSymbol(ID2D1RenderTarget& rt, StyleCache& sc, const FinderRow& r, const Rc& at, uint32_t ink) {
    const float cx = at.x0 + 26, cy = (at.y0 + at.y1) / 2;
    if (r.what == Part::Type::Label || r.what == Part::Type::Note) {
        drawAnnotation(rt, sc, r.what, r.what == Part::Type::Label ? "net" : "Abc", cx - 11, cy, 0, 13, ink);
        return;
    }
    if (r.type == kNewComponentRow) {
        for (const auto& [dx, dy] : { std::pair{ 6.0f, 0.0f }, { 0.0f, 6.0f } }) rt.DrawLine({ cx - dx, cy - dy }, { cx + dx, cy + dy }, sc.brush(rt, theme::kAccent), 2.0f);
        return;
    }
    if (r.type == kBlockRow) {   // two parts and a wire
        ID2D1SolidColorBrush* k = sc.brush(rt, theme::mix(ink, theme::kAccent, 0.5));
        rt.DrawRectangle(D2D1::RectF(cx - 11, cy - 6, cx - 2, cy), k, 1.4f);
        rt.DrawRectangle(D2D1::RectF(cx + 2, cy + 1, cx + 11, cy + 7), k, 1.4f);
        rt.DrawLine({ cx - 2, cy - 3 }, { cx + 6, cy - 3 }, k, 1.4f);
        rt.DrawLine({ cx + 6, cy - 3 }, { cx + 6, cy + 1 }, k, 1.4f);
        return;
    }
    SymbolSpec d;
    d.cx = cx;
    d.cy = cy;
    d.scale = r.type == "X" ? 3.0 : 4.6;
    d.type = r.type;
    d.pins = std::clamp(r.pins, 2, 6);   // a box for a chip: more pins than that would leave the row
    d.led = r.type == "D" && ledLight(r.model, r.detail, standardLibrary().leds).led;
    d.probe = r.what == Part::Type::Probe;
    d.ground = r.what == Part::Type::Ground;
    d.ink = sc.brush(rt, ink);
    d.width = 1.3f;
    drawSymbol(rt, d);
}

void centred(ID2D1RenderTarget& rt, StyleCache& sc, const std::wstring& t, const Rc& r, uint32_t ink) {
    float w = 0, h = 0;
    textSize(sc, t, theme::kFont, DWRITE_FONT_WEIGHT_NORMAL, w, h);
    drawText(rt, sc, t, r.x0 + (r.w() - w) / 2, r.y0 + (r.h() - h) / 2, ink, theme::kFont, r.w());
}

void rightText(ID2D1RenderTarget& rt, StyleCache& sc, const std::wstring& t, float x, float y) {
    float w = 0, h = 0;
    textSize(sc, t, theme::kFontSmall, DWRITE_FONT_WEIGHT_NORMAL, w, h);
    drawText(rt, sc, t, x - w, y, theme::kDim, theme::kFontSmall, w + 2);
}

}  // namespace

void drawFinder(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s) {
    const Finder& f = s.finder;
    const FinderGeom g = finderGeom(s);
    dialogBox(rt, sc, s, g.box, 0x80000000u);
    drawText(rt, sc, f.part.empty() ? std::wstring(L"Find a part or a ready-made block") : L"Choose a model for " + wide(f.part), g.box.x0 + 16, g.box.y0 + 10, theme::kText, 14,
             g.box.w() - 32, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    const D2D1_ROUNDED_RECT in = D2D1::RoundedRect(D2D1::RectF(g.input.x0, g.input.y0, g.input.x1, g.input.y1), 4, 4);
    rt.FillRoundedRectangle(in, sc.brush(rt, theme::kBg));
    rt.DrawRoundedRectangle(in, sc.brush(rt, theme::kAccent), 1.2f);
    float tw = 0, th = 0;
    textSize(sc, wide(f.text.empty() ? "X" : f.text), 14, DWRITE_FONT_WEIGHT_NORMAL, tw, th);
    const float tx = g.input.x0 + 10, ty = (g.input.y0 + g.input.y1 - th) / 2, room = g.input.w() - 20;
    if (f.text.empty())
        drawText(rt, sc, f.part.empty() ? L"A part, or what you need: 2N3904, op-amp, divider 12V 5V, low-pass 1 kHz…" : L"Type a model's name…", tx + 3, ty, theme::kDim, 14, room);
    else
        drawText(rt, sc, wide(f.text), tx, ty, theme::kText, 14, room);
    // The caret, after the text (trailing blanks have no measured width).
    float caret = f.text.empty() ? tx : tx + std::min(tw, room) + 1;
    for (size_t k = f.text.size(); k > 0 && f.text[k - 1] == ' '; --k) caret += 4;
    caret = std::min(caret, g.input.x1 - 6);
    rt.DrawLine({ caret, g.input.y0 + 7 }, { caret, g.input.y1 - 7 }, sc.brush(rt, theme::kAccent), 1.4f);

    for (size_t k = 0; k < g.rows.size(); ++k) {
        const int i = g.top + static_cast<int>(k);
        const FinderRow& r = f.rows[static_cast<size_t>(i)];
        const Rc& at = g.rows[k];
        const bool hot = i == f.hot;
        if (hot)
            rt.FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(at.x0, at.y0 + 1, at.x1, at.y1 - 1), 4, 4),
                                    sc.brush(rt, theme::mix(theme::kPanel, theme::kAccent, 0.3)));
        const uint32_t ink = hot ? theme::bright() : theme::kText;
        rowSymbol(rt, sc, r, at, ink);
        const float col = r.type == kBlockRow ? 205.0f : 165.0f;
        drawText(rt, sc, wide(r.label), at.x0 + 60, at.y0 + 7, ink, theme::kFont, col);
        drawText(rt, sc, wide(r.detail), at.x0 + 67 + col, at.y0 + 9, hot ? theme::mix(theme::kDim, theme::kText, 0.7) : theme::kDim, theme::kFontSmall,
                 at.x1 - at.x0 - 75 - col);
    }
    if (const int n = static_cast<int>(f.rows.size()); n > g.capacity) {   // the scroll bar
        const float y0 = g.rows.front().y0, h = g.rows.back().y1 - y0, sx = g.box.x1 - 5;
        const float a = y0 + h * static_cast<float>(g.top) / static_cast<float>(n);
        rt.FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(sx - 4, a, sx, a + h * static_cast<float>(g.capacity) / static_cast<float>(n)), 2, 2),
                                sc.brush(rt, theme::mix(theme::kLine, theme::kText, 0.25)));
    }
    drawText(rt, sc, f.part.empty() ? L"Enter: place it      ↑ ↓: choose      Esc: close" : L"Enter: take it      ↑ ↓: choose      Esc: close",
             g.foot.x0 + 2, g.foot.y0 + 7, theme::kDim, theme::kFontSmall, 400);
    const size_t found = f.rows.size() - (!f.rows.empty() && f.rows.back().type == kNewComponentRow ? 1 : 0);
    rightText(rt, sc, std::to_wstring(found) + (found == 1 ? L" match" : L" matches"), g.foot.x1 - 2, g.foot.y0 + 7);
}

void drawSource(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Editor& e) {
    const SourceGeom g = sourceGeom(s, e);
    if (g.part < 0) return;
    const Component& c = e.doc().parts[static_cast<size_t>(g.part)].comp;
    const char* unit = c.type == "V" ? "V" : "A";
    dialogBox(rt, sc, s, g.box, 0x80000000u);
    drawText(rt, sc, (c.type == "V" ? L"Voltage source " : L"Current source ") + wide(c.id), g.box.x0 + 18, g.box.y0 + 14, theme::kText, 14, g.box.w() - 36,
             DWRITE_FONT_WEIGHT_SEMI_BOLD);
    for (const Button& b : g.buttons) {
        const bool hover = b.r.has(s.mouseX, s.mouseY);
        if (b.act == Act::Field) {
            drawFieldRow(rt, sc, b, e, s, hover);
            continue;
        }
        const D2D1_ROUNDED_RECT r = D2D1::RoundedRect(D2D1::RectF(b.r.x0, b.r.y0, b.r.x1, b.r.y1), 4, 4);
        rt.FillRoundedRectangle(r, sc.brush(rt, b.on ? theme::mix(theme::kPanel, theme::kAccent, 0.25) : theme::mix(theme::kPanel, theme::kText, hover ? 0.14 : 0.07)));
        rt.DrawRoundedRectangle(r, sc.brush(rt, b.on || b.act == Act::CloseDialog ? theme::kAccent : theme::kLine), 1.0f);
        centred(rt, sc, wide(b.label), b.r, theme::kText);
    }
    // The preview: a grid, the zero line, the waveform, its scale.
    const Rc& r = g.plot;
    rt.FillRectangle(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), sc.brush(rt, theme::kPlot));
    WavePreview p;
    try {
        p = wavePreview(c.wave());
    } catch (const CircuitError& err) {
        drawText(rt, sc, wide(err.what()), r.x0 + 10, r.y0 + 10, theme::kError, theme::kFontSmall, r.w() - 20);
        return;
    }
    double lo = p.min, hi = p.max;
    if (c.get("wave") == 0) {   // a DC level against zero
        lo = std::min(lo, 0.0);
        hi = std::max(hi, 0.0);
    }
    if (!(hi - lo > 1e-12 * std::max(std::abs(hi), std::abs(lo)))) {
        lo -= 1;
        hi += 1;
    }
    const double pad = (hi - lo) * 0.1;
    const auto px = [&](double t) { return r.x0 + static_cast<float>(t / p.t1) * r.w(); };
    const auto py = [&](double v) { return r.y1 - static_cast<float>((v - lo + pad) / (hi - lo + 2 * pad)) * r.h(); };
    ID2D1SolidColorBrush* line = sc.brush(rt, theme::kPlotGrid);
    for (int k = 0; k <= 8; ++k) rt.DrawLine({ r.x0 + r.w() * k / 8, r.y0 }, { r.x0 + r.w() * k / 8, r.y1 }, line, 1.0f);
    for (int k = 0; k <= 6; ++k) rt.DrawLine({ r.x0, r.y0 + r.h() * k / 6 }, { r.x1, r.y0 + r.h() * k / 6 }, line, 1.0f);
    if (lo - pad < 0 && hi + pad > 0) rt.DrawLine({ r.x0, py(0) }, { r.x1, py(0) }, sc.brush(rt, theme::kDim), 1.0f);
    ID2D1SolidColorBrush* ink = sc.brush(rt, theme::traceColor(0));
    for (size_t i = 1; i < p.points.size(); ++i)
        rt.DrawLine({ px(p.points[i - 1].first), py(p.points[i - 1].second) }, { px(p.points[i].first), py(p.points[i].second) }, ink, 1.8f);
    rightText(rt, sc, num(hi, unit), r.x0 - 6, py(hi) - 7);
    rightText(rt, sc, num(lo, unit), r.x0 - 6, py(lo) - 7);
    drawText(rt, sc, L"0 s", r.x0, r.y1 + 5, theme::kDim, theme::kFontSmall, 60);
    rightText(rt, sc, num(p.t1, "s"), r.x1, r.y1 + 5);
    const double mean = std::abs(p.mean) < 1e-6 * (p.max - p.min) ? 0 : p.mean;
    drawText(rt, sc, L"Peak to peak " + num(p.max - p.min, unit) + L"      Mean " + num(mean, unit) + L"      RMS " + num(p.rms, unit), r.x0, r.y1 + 28,
             theme::kText, theme::kFontSmall, r.w());
}

}  // namespace ohm
