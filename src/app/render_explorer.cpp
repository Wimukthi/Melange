// src/app/render_explorer.cpp - draws the parts explorer: the areas, the table, and the chosen part with its symbol.
#include "explorer.h"

#include "gallery.h"
#include "help_text.h"
#include "render_internal.h"

#include <algorithm>

namespace ohm {

namespace {

D2D1_ROUNDED_RECT rounded(const Rc& r, float radius) { return D2D1::RoundedRect(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), radius, radius); }

void middleText(ID2D1RenderTarget& rt, StyleCache& sc, const std::wstring& t, float x, const Rc& r, uint32_t ink, float size, float room, DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL) {
    float w = 0, h = 0;
    textSize(sc, L"X", size, weight, w, h);
    if (room > 4) drawText(rt, sc, t, x, (r.y0 + r.y1 - h) / 2, ink, size, room, weight);
}

void rightText(ID2D1RenderTarget& rt, StyleCache& sc, const std::string& t, float x1, const Rc& r, uint32_t ink) {
    float w = 0, h = 0;
    textSize(sc, wide(t), theme::kFontSmall, DWRITE_FONT_WEIGHT_NORMAL, w, h);
    drawText(rt, sc, wide(t), x1 - w, (r.y0 + r.y1 - h) / 2, ink, theme::kFontSmall, w + 2);
}

void drawAreas(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const ExplorerGeom& g) {
    const Explorer& x = s.explorer;
    for (size_t k = 0; k < g.areas.size(); ++k) {
        const Rc& r = g.areas[k];
        const ExplorerArea& a = x.areas[static_cast<size_t>(g.areaTop) + k];
        const bool on = a.group == x.group && a.section == x.section, hover = r.has(s.mouseX, s.mouseY), sub = !a.section.empty();
        if (on || hover) rt.FillRoundedRectangle(rounded({ r.x0, r.y0 + 1, r.x1, r.y1 - 1 }, 4), sc.brush(rt, theme::mix(theme::kPanel, on ? theme::kAccent : theme::kText, on ? 0.3 : 0.1)));
        const uint32_t ink = a.count == 0 ? theme::kDim : on ? theme::bright() : sub ? theme::mix(theme::kDim, theme::kText, 0.6) : theme::kText;
        rightText(rt, sc, std::to_string(a.count), r.x1 - 8, r, theme::kDim);
        const float in = sub ? 24.0f : 10.0f;
        middleText(rt, sc, wide(sub ? a.section : a.group.empty() ? "All parts" : a.group), r.x0 + in, r, ink, sub ? theme::kFontSmall : theme::kFont, r.w() - in - 38, on ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL);
    }
}

void drawTable(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const ExplorerGeom& g) {
    const Explorer& x = s.explorer;
    const wchar_t* titles[] = { L"Name", L"Voltage", L"Current", L"What it is" };
    for (size_t k = 0; k < g.columns.size(); ++k) {
        const Rc& r = g.columns[k];
        const bool by = std::abs(x.sort) == static_cast<int>(k) + 1, hover = k < 3 && r.has(s.mouseX, s.mouseY);
        const float at = r.x0 + (k == 0 ? 46.0f : 6.0f);
        middleText(rt, sc, std::wstring(titles[k]) + (by ? x.sort > 0 ? L" \u2191" : L" \u2193" : L""), at, r, by || hover ? theme::kText : theme::kDim, theme::kFontSmall, r.x1 - at, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    }
    rt.DrawLine({ g.head.x0, g.head.y1 - 0.5f }, { g.head.x1, g.head.y1 - 0.5f }, sc.brush(rt, theme::kLine), 1);
    for (size_t k = 0; k < g.rows.size(); ++k) {
        const Rc& r = g.rows[k];
        const int i = g.top + static_cast<int>(k);
        const ExplorerRow& row = x.found[static_cast<size_t>(i)];
        const bool hot = i == x.hot, hover = r.has(s.mouseX, s.mouseY);
        if (hot || hover) rt.FillRoundedRectangle(rounded({ r.x0, r.y0 + 1, r.x1, r.y1 - 1 }, 4), sc.brush(rt, theme::mix(theme::kPanel, hot ? theme::kAccent : theme::kText, hot ? 0.3 : 0.07)));
        const uint32_t ink = hot ? theme::bright() : theme::kText, dim = hot ? theme::mix(theme::kDim, theme::kText, 0.7) : theme::kDim;
        rowSymbol(rt, sc, row.part, { r.x0 - 4, r.y0, r.x1, r.y1 }, ink);
        middleText(rt, sc, wide(row.part.label), r.x0 + 46, r, ink, theme::kFont, g.columns[0].x1 - r.x0 - 48);
        if (row.volts > 0) middleText(rt, sc, num(row.volts, "V"), g.columns[1].x0 + 6, r, dim, theme::kFontSmall, g.columns[1].w() - 8);
        if (row.amps > 0) middleText(rt, sc, num(row.amps, "A"), g.columns[2].x0 + 6, r, dim, theme::kFontSmall, g.columns[2].w() - 8);
        middleText(rt, sc, wide(row.part.detail), g.columns[3].x0 + 6, r, dim, theme::kFontSmall, r.x1 - g.columns[3].x0 - 12);
    }
    if (x.found.empty()) drawCentered(rt, sc, x.group.empty() ? L"No part has all of this" : L"Nothing here; choose All parts", { g.table.x0, g.table.y0, g.table.x1, g.table.y0 + 100 }, theme::kDim, 14);
    if (g.bar.w() > 0) {
        const float n = static_cast<float>(x.found.size()), a = g.bar.y0 + g.bar.h() * static_cast<float>(g.top) / n;
        const float h = std::max(18.0f, g.bar.h() * static_cast<float>(g.room) / n), y = std::min(a, g.bar.y1 - h);
        rt.FillRoundedRectangle(rounded({ g.bar.x0 + 3, y, g.bar.x1 - 3, y + h }, 3), sc.brush(rt, theme::mix(theme::kLine, theme::kText, x.drag || g.bar.has(s.mouseX, s.mouseY) ? 0.5 : 0.25)));
    }
}

void drawButton(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Rc& r, const std::string& text, bool main) {
    if (r.w() <= 0) return;
    const bool hover = r.has(s.mouseX, s.mouseY);
    rt.FillRoundedRectangle(rounded(r, 4), sc.brush(rt, theme::mix(theme::kPanel, main ? theme::kAccent : theme::kText, main ? hover ? 0.45 : 0.3 : hover ? 0.16 : 0.08)));
    rt.DrawRoundedRectangle(rounded(r, 4), sc.brush(rt, main ? theme::kAccent : theme::kLine), 1);
    drawCentered(rt, sc, wide(text), r, theme::kText, theme::kFont);
}

void drawSide(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Editor& e, const ExplorerGeom& g) {
    const Explorer& x = s.explorer;
    rt.DrawLine({ g.side.x0 - 4, g.side.y0 }, { g.side.x0 - 4, g.side.y1 }, sc.brush(rt, theme::kLine), 1);
    if (x.hot < 0 || x.hot >= static_cast<int>(x.found.size())) return;
    const ExplorerRow& row = x.found[static_cast<size_t>(x.hot)];
    const ExplorerFacts f = explorerFacts(e.library(), row);
    const float x0 = g.side.x0 + 6, w = g.side.x1 - x0;
    drawText(rt, sc, wide(f.title), x0, g.side.y0, theme::kText, 17, w, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    drawText(rt, sc, wide(f.where), x0, g.side.y0 + 24, theme::kDim, theme::kFontSmall, w);
    drawPart(rt, sc, s, e.library(), row.part, { x0, g.picture.y0, g.picture.x1, g.picture.y1 });

    // Below the picture, as much as there is room for: what it is, its settings, its pins.
    const float end = (g.uses.empty() ? g.place.y0 : g.uses.front().y0 - 22) - 8;
    const uint32_t soft = theme::mix(theme::kDim, theme::kText, 0.6);
    float y = g.picture.y1 + 10;
    const auto lines = [&](const std::string& text, size_t most) {
        std::vector<std::string> all = wrapLines(text, static_cast<size_t>(std::max(24.0f, w / 5.9f)));
        if (all.size() > most) all.resize(most), all.back() += " \xE2\x80\xA6";
        for (const std::string& t : all) {
            if (y + 15 > end) return;
            drawText(rt, sc, wide(t), x0, y, soft, theme::kFontSmall, w);
            y += 15;
        }
    };
    const auto heading = [&](const wchar_t* t) {
        y += 9;
        if (y + 32 > end) return false;
        drawText(rt, sc, t, x0, y, theme::kText, theme::kFontSmall, w, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        y += 17;
        return true;
    };
    lines(f.about, 7);
    if (!f.pins.empty() && heading(L"Pins")) lines(f.pins, 4);
    if (!f.values.empty() && heading(row.part.type == "X" && !row.part.model.empty() ? L"Settings, and what they are at first" : L"Its values"))
        for (const auto& [name, value] : f.values) {
            if (y + 16 > end) break;
            drawText(rt, sc, wide(name), x0, y, theme::kDim, theme::kFontSmall, w * 0.62f);
            drawText(rt, sc, wide(value), x0 + w * 0.64f, y, theme::kText, theme::kFontSmall, w * 0.36f);
            y += 16;
        }
    if (!g.uses.empty()) drawText(rt, sc, L"Examples with it", x0, g.uses.front().y0 - 18, theme::kText, theme::kFontSmall, w, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    for (size_t k = 0; k < g.uses.size(); ++k)
        middleText(rt, sc, wide(examples()[static_cast<size_t>(x.uses[k])].name), x0, g.uses[k], g.uses[k].has(s.mouseX, s.mouseY) ? theme::bright() : theme::kAccent, theme::kFontSmall, w);
    drawButton(rt, sc, s, g.place, "Place it", true);
    drawButton(rt, sc, s, g.use, "Use it for " + explorerFits(e, row.part), false);
}

}  // namespace

void drawExplorer(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Editor& e) {
    const ExplorerGeom g = explorerGeom(s, e);
    drawSearchBox(rt, sc, s.explorer.text, L"Type to search: npn >60V, op-amp audio, regulator 5V >1A\u2026", g.input);
    drawAreas(rt, sc, s, g);
    drawTable(rt, sc, s, g);
    drawSide(rt, sc, s, e, g);
    const size_t n = s.explorer.found.size();
    rightText(rt, sc, std::to_string(n) + (n == 1 ? " part" : " parts"), g.head.x1, g.foot, theme::kDim);
    middleText(rt, sc, L"Enter or a double click: place it     Tab: next group     >60V or <10mohm: only parts with such a figure", g.head.x0, g.foot, theme::kDim, theme::kFontSmall, g.head.w() - 70);
}

}  // namespace ohm
