// src/app/render_help.cpp - what helps while working: the frame of the text box being typed into and the card beside
// it, the tip of the button under the mouse, the hint of the tool in hand, and how to start on an empty sheet.
#include "help_text.h"
#include "render_internal.h"

#include <algorithm>

namespace ohm {

namespace {

D2D1_ROUNDED_RECT rounded(const Rc& r, float k) { return D2D1::RoundedRect(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), k, k); }

void plate(ID2D1RenderTarget& rt, StyleCache& sc, const Rc& r, uint32_t fill, uint32_t line, float width = 1.0f) {
    for (int k = 3; k >= 1; --k) {
        const float o = static_cast<float>(k) * 2;
        rt.FillRoundedRectangle(rounded({ r.x0 - o / 2, r.y0, r.x1 + o / 2, r.y1 + o }, 7), sc.brush(rt, 0x28000000u));
    }
    rt.FillRoundedRectangle(rounded(r, 6), sc.brush(rt, fill));
    rt.DrawRoundedRectangle(rounded(r, 6), sc.brush(rt, line), width);
}

void middle(ID2D1RenderTarget& rt, StyleCache& sc, const std::wstring& t, const Rc& r, uint32_t ink) {
    float w = 0, h = 0;
    textSize(sc, t, 12, DWRITE_FONT_WEIGHT_NORMAL, w, h);
    drawText(rt, sc, t, r.x0 + std::max(4.0f, (r.w() - w) / 2), r.y0 + (r.h() - h) / 2, ink, 12, r.w() - 8);
}

/// The tip of a button, beside or below it.
void tipBox(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const std::vector<std::string>& lines, const Button& b) {
    float w = 0;
    for (const std::string& t : lines) {
        float tw = 0, th = 0;
        textSize(sc, wide(t), 12, DWRITE_FONT_WEIGHT_NORMAL, tw, th);
        w = std::max(w, tw);
    }
    w += 20;
    const float h = 17 * static_cast<float>(lines.size()) + 10;
    const Rc area = surfaceRect(s, surfaceAt(s, b.r.x0, b.r.y0));
    float x = b.r.x0, y = b.r.y1 + 6;
    if (b.act == Act::Field) {   // beside the row: the next rows stay in sight
        x = b.r.x0 - w - 10;
        y = b.r.y0;
        if (x < area.x0 + 4) {
            x = b.r.x0;
            y = b.r.y1 + 4;
        }
    } else if (const Rc pr = dockGeom(s).palette; pr.has(b.r.x0 + 1, b.r.y0 + 1) && b.r.y0 >= pr.y0 + theme::kPanelHeadH) {   // the palette: beside it
        x = s.docks.palette.side == Dock::Right ? pr.x0 - w - 6 : pr.x1 + 6;
        y = b.r.y0 + 8;
    } else if (y + h > area.y1 - 4) {
        y = b.r.y0 - h - 6;
    }
    x = std::clamp(x, area.x0 + 4, std::max(area.x0 + 4, area.x1 - w - 4));
    y = std::clamp(y, area.y0 + 4, std::max(area.y0 + 4, area.y1 - h - 4));
    plate(rt, sc, { x, y, x + w, y + h }, theme::mix(theme::kPanel, theme::kText, 0.1), theme::mix(theme::kLine, theme::kText, 0.35));
    for (size_t k = 0; k < lines.size(); ++k) drawText(rt, sc, wide(lines[k]), x + 10, y + 5 + 17 * static_cast<float>(k), theme::kText, 12, w);
}

}  // namespace

uint32_t boxColour() { return theme::dark() ? theme::mix(theme::kBg, 0xFF000000u, 0.45) : 0xFFFFFFFFu; }

void drawValueBox(ID2D1RenderTarget& rt, StyleCache& sc, const Rc& r, const std::wstring& value, BoxLook look, bool hover) {
    const bool typed = look == BoxLook::Text || look == BoxLook::Editing;
    rt.FillRoundedRectangle(rounded(r, 4), sc.brush(rt, typed ? boxColour() : theme::mix(theme::kPanel, theme::kText, hover ? 0.2 : 0.12)));
    const uint32_t line = look == BoxLook::Editing ? theme::kAccent : theme::mix(theme::kPanel, hover ? theme::kAccent : theme::kText, hover ? 0.8 : 0.35);
    const float lw = look == BoxLook::Editing ? 2.0f : 1.0f;
    rt.DrawRoundedRectangle(rounded({ r.x0 + 0.5f, r.y0 + 0.5f, r.x1 - 0.5f, r.y1 - 0.5f }, 4), sc.brush(rt, line), lw);
    if (look == BoxLook::Editing) return;   // the edit control is there
    float w = 0, h = 0;
    textSize(sc, value.empty() ? L"X" : value, theme::kFont, DWRITE_FONT_WEIGHT_NORMAL, w, h);
    drawText(rt, sc, value, r.x0 + 8, r.y0 + (r.h() - h) / 2, theme::kText, theme::kFont, r.w() - (typed ? 14.0f : 28.0f));
    if (!typed) drawText(rt, sc, look == BoxLook::Choice ? L"▾" : L"…", r.x1 - 17, r.y0 + (r.h() - h) / 2, theme::kDim, theme::kFont, 14);
}

void drawEditCard(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s) {
    if (s.editPart < 0 || s.edit.title.empty()) return;
    const EditHelp& h = s.edit;
    const EditCardGeom g = editCardGeom(s);
    plate(rt, sc, g.card, theme::mix(theme::kPanel, theme::kText, 0.06), theme::kAccent, 1.4f);
    const float x = g.card.x0 + 12, w = g.card.w() - 24;
    drawText(rt, sc, wide(h.title), x, g.card.y0 + 9, theme::kText, 13, w, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    if (h.own) drawValueBox(rt, sc, g.input, L"", BoxLook::Editing, false);
    if (!g.live.empty()) {   // what this value would do here
        const uint32_t ink = h.liveWrong ? theme::kWarning : theme::mix(theme::kText, theme::kAccent, 0.6);
        const float lh = 16 * static_cast<float>(g.live.size());
        rt.FillRoundedRectangle(rounded({ x - 4, g.liveY - 2, x + w + 4, g.liveY + lh + 4 }, 4), sc.brush(rt, theme::mix(theme::kPanel, h.liveWrong ? theme::kWarning : theme::kAccent, 0.16)));
        for (size_t k = 0; k < g.live.size(); ++k) drawText(rt, sc, wide(g.live[k]), x + 4, g.liveY + 16 * static_cast<float>(k), ink, 12, w - 8);
    }
    for (size_t k = 0; k < g.error.size(); ++k) drawText(rt, sc, wide(g.error[k]), x, g.errorY + 16 * static_cast<float>(k), theme::kError, 12, w);
    for (size_t k = 0; k < g.hint.size(); ++k)
        drawText(rt, sc, wide(g.hint[k]), x, g.hintY + 16 * static_cast<float>(k), theme::mix(theme::kDim, theme::kText, 0.5), 12, w);
    if (!g.rows.empty()) drawText(rt, sc, L"Examples (click one to use it)", x, g.exampleY, theme::kDim, theme::kFontSmall, w);
    float col = 60;   // the meanings in one column
    for (const EditHelp::Example& e : h.examples) {
        float tw = 0, th = 0;
        textSize(sc, wide(e.text), 13, DWRITE_FONT_WEIGHT_NORMAL, tw, th);
        col = std::max(col, tw + 18);
    }
    col = std::min(col, w * 0.55f);
    for (size_t k = 0; k < g.rows.size(); ++k) {
        const Rc& r = g.rows[k];
        const bool hover = r.has(s.mouseX, s.mouseY);
        rt.FillRoundedRectangle(rounded(r, 4), sc.brush(rt, theme::mix(theme::kPanel, hover ? theme::kAccent : theme::kText, hover ? 0.3 : 0.1)));
        drawText(rt, sc, wide(h.examples[k].text), r.x0 + 6, r.y0 + 3, hover ? theme::bright() : theme::mix(theme::kText, theme::kAccent, 0.6), 13, col - 10);
        drawText(rt, sc, wide(h.examples[k].meaning), r.x0 + col, r.y0 + 4, theme::kText, 12, r.w() - col - 6);
    }
    if (!g.chips.empty()) drawText(rt, sc, L"Signals (click one to insert it)", x, g.chipY, theme::kDim, theme::kFontSmall, w);
    for (size_t k = 0; k < g.chips.size(); ++k) {
        const bool hover = g.chips[k].has(s.mouseX, s.mouseY);
        rt.FillRoundedRectangle(rounded(g.chips[k], 10), sc.brush(rt, theme::mix(theme::kPanel, hover ? theme::kAccent : theme::kText, hover ? 0.35 : 0.14)));
        middle(rt, sc, wide(h.names[k]), g.chips[k], theme::kText);
    }
    if (!h.own) return;
    drawText(rt, sc, L"Enter: keep   Esc: cancel", x, g.ok.y0 + 7, theme::kDim, theme::kFontSmall, 180);
    for (const Rc* r : { &g.ok, &g.cancel }) {
        const bool hover = r->has(s.mouseX, s.mouseY), ok = r == &g.ok;
        rt.FillRoundedRectangle(rounded(*r, 4), sc.brush(rt, theme::mix(theme::kPanel, ok ? theme::kAccent : theme::kText, hover ? 0.4 : ok ? 0.28 : 0.1)));
        rt.DrawRoundedRectangle(rounded(*r, 4), sc.brush(rt, ok ? theme::kAccent : theme::kLine), 1);
        middle(rt, sc, ok ? L"OK" : L"Cancel", *r, theme::kText);
    }
}

void drawTip(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, Surface surface) {
    if (s.still < kTipDelay || s.editPart >= 0 || s.menu.open || s.finder.open || s.gallery.open || s.component.open || s.settings.open || s.aboutOpen || s.sourceOpen || s.mouseX < 0) return;
    for (const Button& b : l.buttons) {
        if (!b.r.has(s.mouseX, s.mouseY) || b.tip.empty() || b.act == Act::Splitter) continue;
        if (surfaceAt(s, b.r.x0, b.r.y0) != surface) return;
        std::vector<std::string> lines = wrapLines(b.tip, 60);
        if (!b.shortcut.empty() && b.act != Act::PickMessage) lines.push_back("Key: " + b.shortcut);
        tipBox(rt, sc, s, lines, b);
        return;
    }
}

void drawToolHint(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Rc& canvas) {
    const std::wstring t = wide(toolHint(s));
    if (t.empty()) return;
    float w = 0, h = 0;
    textSize(sc, t, 12, DWRITE_FONT_WEIGHT_NORMAL, w, h);
    w = std::min(w + 28, canvas.w() - 20);
    const float x = (canvas.x0 + canvas.x1 - w) / 2;
    const Rc r{ x, canvas.y1 - 38, x + w, canvas.y1 - 12 };
    plate(rt, sc, r, theme::mix(theme::kPanel, theme::kAccent, 0.18), theme::kAccent);
    middle(rt, sc, t, r, theme::kText);
}

void drawStart(ID2D1RenderTarget& rt, StyleCache& sc, const Rc& canvas, const Editor& e) {
    if (!e.doc().parts.empty() || !e.doc().wires.empty() || !e.prefix().empty()) return;
    static const struct {
        const wchar_t *step, *what;
    } kSteps[] = {
        { L"1", L"Click a part on the left, then click here to place it" },
        { L"2", L"Choose Wire (or press W) and join the pins" },
        { L"3", L"Add a Ground (G): every circuit needs one" },
        { L"4", L"Add a Probe (T) where you want to see the voltage" },
    };
    const float w = std::min(440.0f, canvas.w() - 30), h = 200;
    const float x = (canvas.x0 + canvas.x1 - w) / 2, y = (canvas.y0 + canvas.y1 - h) / 2;
    if (w < 200 || canvas.h() < h + 10) return;
    rt.FillRoundedRectangle(rounded({ x, y, x + w, y + h }, 8), sc.brush(rt, theme::mix(theme::kCanvas, theme::kPanel, 0.8)));
    rt.DrawRoundedRectangle(rounded({ x, y, x + w, y + h }, 8), sc.brush(rt, theme::kLine), 1);
    drawText(rt, sc, L"Draw your first circuit", x + 20, y + 14, theme::kText, 16, w - 40, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    float ly = y + 48;
    for (const auto& k : kSteps) {
        rt.FillEllipse(D2D1::Ellipse({ x + 31, ly + 9 }, 10, 10), sc.brush(rt, theme::mix(theme::kPanel, theme::kAccent, 0.35)));
        drawText(rt, sc, k.step, x + 28, ly + 1, theme::kText, 12, 12);
        drawText(rt, sc, k.what, x + 52, ly, theme::kText, theme::kFont, w - 64);
        ly += 27;
    }
    drawText(rt, sc, L"It runs at once. Or press Ctrl+E and open one of the finished examples.", x + 20, ly + 10, theme::kDim, 12, w - 40);
}

}  // namespace ohm
