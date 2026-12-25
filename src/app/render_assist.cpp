// src/app/render_assist.cpp - the drawing assistant on the sheet: a wavy line and a light bulb at a part with something
// wrong, the faint parts a chosen row would add, the card, and what resting on a part shows.  assist_card.cpp has the
// texts and the places.
#include <algorithm>
#include <cmath>

#include "help_text.h"
#include "render_internal.h"

namespace ohm {

SymbolSpec partSymbol(const UiState& s, const Part& q) {
    SymbolSpec d;
    d.cx = s.sx(q.pos.x);
    d.cy = s.sy(q.pos.y);
    d.scale = s.zoom;
    d.rot = q.rot;
    d.width = symbolStrokeWidth(s.zoom);
    d.ground = q.type == Part::Type::Ground;
    d.probe = q.type == Part::Type::Probe;
    if (q.type != Part::Type::Component) return d;
    const std::string& t = q.comp.type;
    d.type = t;
    if (t == "V" || t == "I") d.wave = static_cast<Wave::Type>(static_cast<int>(q.comp.get("wave")));   // the type alone: PWL text that does not read must not stop the drawing
    if (t == "Switch") d.closed = q.comp.get("closed") != 0;
    if (t == "Gate" || t == "Inverter") d.variant = static_cast<int>(q.comp.get("kind"));
    if (t == "DFF" || t == "JKFF") d.variant = static_cast<int>(q.comp.get("trigger"));
    if (t == "B") d.current = q.comp.get("output") != 0;
    if (t == "X") d.pins = static_cast<int>(q.comp.nodes.size()), d.left = q.left, d.variant = isAmp(q.comp) ? 1 : 0, d.chip = q.drawing.has() ? &q.drawing : nullptr;
    return d;
}

namespace {

D2D1_ROUNDED_RECT rounded(const Rc& r, float k) { return D2D1::RoundedRect(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), k, k); }

uint32_t colourOf(HintLevel l) { return l == HintLevel::Mistake ? theme::kError : theme::kWarning; }

void wave(ID2D1RenderTarget& rt, ID2D1Brush* ink, float x0, float x1, float y) {
    bool up = false;
    for (float x = x0; x < x1; x += 4, up = !up) rt.DrawLine({ x, up ? y : y + 3 }, { std::min(x + 4, x1), up ? y + 3 : y }, ink, 1.6f);
}

void bulb(ID2D1RenderTarget& rt, StyleCache& sc, const Rc& r, uint32_t colour, bool hover) {
    const float cx = (r.x0 + r.x1) / 2, cy = (r.y0 + r.y1) / 2;
    rt.FillRoundedRectangle(rounded(r, 5), sc.brush(rt, theme::mix(theme::kPanel, colour, hover ? 0.45 : 0.18)));
    rt.DrawRoundedRectangle(rounded(r, 5), sc.brush(rt, colour), hover ? 1.6f : 1.0f);
    ID2D1SolidColorBrush* ink = sc.brush(rt, hover ? theme::bright() : colour);
    rt.FillEllipse(D2D1::Ellipse({ cx, cy - 1.5f }, 4.2f, 4.2f), ink);
    rt.FillRectangle(D2D1::RectF(cx - 2, cy + 1.5f, cx + 2, cy + 4.5f), ink);
    rt.DrawLine({ cx - 2, cy + 6 }, { cx + 2, cy + 6 }, ink, 1.4f);
}

void drawGhost(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Library& lib, const AssistGhost& g, Pt by = {}) {
    const uint32_t colour = theme::mix(theme::kCanvas, theme::kAccent, 0.75);
    ID2D1SolidColorBrush* ink = sc.brush(rt, colour);
    for (const Wire& w : g.wires) rt.DrawLine({ s.sx(w.a.x + by.x), s.sy(w.a.y + by.y) }, { s.sx(w.b.x + by.x), s.sy(w.b.y + by.y) }, ink, 2);
    for (const Part& given : g.parts) {
        Part p = given;
        p.pos = { p.pos.x + by.x, p.pos.y + by.y };
        if (p.type == Part::Type::Label || p.type == Part::Type::Note) {
            drawAnnotation(rt, sc, p.type, p.comp.expr, s.sx(p.pos.x), s.sy(p.pos.y), p.rot, s.zoom, colour);
            continue;
        }
        if (isBlock(p)) {
            drawBlock(rt, sc, s, p, colour, symbolStrokeWidth(s.zoom));
            continue;
        }
        SymbolSpec d = partSymbol(s, p);
        d.ink = ink;
        lightUp(rt, sc, s, p, lib, nullptr, d);
        drawSymbol(rt, d);
        if (p.type != Part::Type::Component) continue;
        const Box b = partBox(p);
        const bool lying = b.x1 - b.x0 >= b.y1 - b.y0;
        const float x = lying ? s.sx(b.x0) : s.sx(b.x1) + 6, y = lying ? s.sy(b.y0) - 19 : (s.sy(b.y0) + s.sy(b.y1)) / 2 - 9;
        drawText(rt, sc, wide(p.comp.id) + L"  " + mainValue(p.comp), x, y, colour, theme::kLabelFont, 160);
    }
}

void drawCard(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const AssistGeom& g, uint32_t line) {
    if (g.card.w() <= 0) return;
    for (int k = 3; k >= 1; --k) {
        const float o = static_cast<float>(k) * 2;
        rt.FillRoundedRectangle(rounded({ g.card.x0 - o / 2, g.card.y0, g.card.x1 + o / 2, g.card.y1 + o }, 7), sc.brush(rt, 0x28000000u));
    }
    rt.FillRoundedRectangle(rounded(g.card, 6), sc.brush(rt, theme::mix(theme::kPanel, theme::kText, 0.06)));
    rt.DrawRoundedRectangle(rounded(g.card, 6), sc.brush(rt, line), 1.2f);
    const float x = g.card.x0 + 12, w = g.card.w() - 24;
    drawText(rt, sc, wide(g.title), x, g.card.y0 + 9, theme::kText, 13, w, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    const uint32_t inks[] = { theme::mix(theme::kDim, theme::kText, 0.65), theme::kDim, theme::kError, theme::kWarning, theme::mix(theme::kText, theme::kAccent, 0.6) };
    for (const AssistGeom::Line& l : g.lines) drawText(rt, sc, wide(l.text), x, l.y, inks[std::clamp(l.tone, 0, 4)], 12, w);
    for (size_t k = 0; k < g.rows.size(); ++k) {
        const auto& [r, row] = g.rows[k];
        const bool hot = static_cast<int>(k) == s.assist.card.hot && row.enabled;
        rt.FillRoundedRectangle(rounded(r, 4), sc.brush(rt, theme::mix(theme::kPanel, hot ? theme::kAccent : theme::kText, hot ? 0.34 : 0.09)));
        drawText(rt, sc, wide(row.label), r.x0 + 8, r.y0 + 5, !row.enabled ? theme::kDim : hot ? theme::bright() : theme::kText, 12.5f, r.w() - 16);
        if (row.note.empty()) continue;
        const uint32_t ink = row.tone == AssistRow::Tone::Good ? theme::mix(theme::kText, theme::kAccent, 0.6) : row.tone == AssistRow::Tone::Bad ? theme::kWarning : theme::kDim;
        drawText(rt, sc, wide(row.note), r.x0 + 8, r.y0 + 23, ink, 11.5f, r.w() - 16);
    }
}

}  // namespace

void drawAssist(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Editor& e) {
    const AssistState& st = s.assist;
    for (const AssistMark& m : st.marks)
        for (const Part& p : e.doc().parts) {
            if (p.comp.id != m.part) continue;
            const Box b = partBox(p);
            wave(rt, sc.brush(rt, colourOf(m.level)), s.sx(b.x0), s.sx(b.x1), s.sy(b.y1) + 2);
            const Rc r = assistBulb(s, p);
            bulb(rt, sc, r, colourOf(m.level), st.card.mark == m.id || r.has(s.mouseX, s.mouseY));
        }
    drawGhost(rt, sc, s, e.library(), st.ghost);
    if (s.mode == Mode::Place && s.placeModel == kPlaceBlock && s.mouseX >= 0) {
        const Vec at = s.toGrid(s.mouseX, s.mouseY);
        drawGhost(rt, sc, s, e.library(), { st.block.parts, st.block.wires }, { static_cast<int>(std::lround(at.x)), static_cast<int>(std::lround(at.y)) });
    }
    if (st.card.open()) {
        const AssistMark* m = st.card.what == AssistCard::What::Mark ? st.mark(st.card.mark) : nullptr;
        drawCard(rt, sc, s, assistGeom(s, e), m != nullptr ? colourOf(m->level) : theme::kAccent);
    } else {
        drawCard(rt, sc, s, assistHover(s, e), theme::mix(theme::kLine, theme::kText, 0.35));
    }
}

}  // namespace ohm
