// src/app/render_table.cpp - the scope's table of values (values.h) on the screen: a heading over each block, the rows
// with their traces' colours, and a word at the foot when there is more than fits.
#include "render_internal.h"

#include "engine_measure.h"
#include "scope_cursors.h"
#include "values.h"

#include <algorithm>

namespace ohm {

void drawValues(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Engine& g, const Editor& e, const ScopeTraces& all) {
    const Rc& v = l.values;
    if (v.h() <= 0) return;
    ValueSource src;
    src.t = &all;
    cursorTimeBase(s, g, src.perDiv, src.zeroDiv);
    std::vector<ValueBlock> blocks = valueBlocks(s, e.whole(), e.probeIds(), &src);
    const float total = placeValues(blocks, v.w()), over = std::max(0.0f, total - v.h()), down = std::min(s.valuesScroll, over);
    const float h = theme::kValueRowH;
    const auto seen = [&](float y) { return y >= v.y0 - 0.5f && y + h <= v.y1 + 0.5f; };
    for (const ValueBlock& b : blocks) {
        const float x0 = v.x0 + b.r.x0, x1 = v.x0 + b.r.x1, y0 = v.y0 + b.r.y0 - down;
        const auto cell = [&](int k, float y, const std::string& text, uint32_t colour, float size, float from, DWRITE_FONT_WEIGHT weight) {
            float x = 0, w = 0;
            valueColumn(b, k, x, w);
            drawText(rt, sc, wide(text), x0 + x + from, y, colour, size, w - from - 4, weight);
        };
        if (seen(y0)) {
            rt.FillRectangle(D2D1::RectF(x0, y0, x1, y0 + h), sc.brush(rt, theme::mix(theme::kPanel, theme::kText, 0.06f)));
            cell(-1, y0 + 1, b.title, theme::kText, theme::kFontTiny, 6, DWRITE_FONT_WEIGHT_SEMI_BOLD);
            for (size_t k = 0; k < b.heads.size(); ++k) cell(static_cast<int>(k), y0 + 1, b.heads[k], theme::kDim, theme::kFontTiny, 0, DWRITE_FONT_WEIGHT_NORMAL);
        }
        for (size_t i = 0; i < b.rows.size(); ++i) {
            const ValueRow& row = b.rows[i];
            const float y = y0 + h * static_cast<float>(i + 1);
            if (!seen(y)) continue;
            if (Rc{ x0, y, x1, y + h }.has(s.mouseX, s.mouseY)) rt.FillRectangle(D2D1::RectF(x0, y, x1, y + h), sc.brush(rt, theme::mix(theme::kPanel, theme::kText, 0.09f)));
            uint32_t colour = theme::kText;
            for (size_t k = 0; k < all.curves.size(); ++k)
                if (all.curves[k].probe == row.trace) colour = curveColour(all.chans, k);
            if (!row.trace.empty()) rt.FillEllipse(D2D1::Ellipse({ x0 + 9, y + h / 2 }, 3.5f, 3.5f), sc.brush(rt, colour));
            if (row.hidden) cell(0, y + 1, "hidden", theme::kDim, theme::kFontSmall, 0, DWRITE_FONT_WEIGHT_NORMAL);
            std::string name = row.name;
            if (l.buttons.empty() && b.kind == ValueBlock::Kind::Traces)   // an exported picture has no boxes to say the scale
                for (size_t k = 0; k < all.curves.size(); ++k)
                    if (all.curves[k].probe == row.trace && !row.hidden) name += "   " + measureText(all.views[k].vpd, MeasureUnit::Value, unitOf(all.chans[k])) + "/div";
            cell(-1, y + 1, name, row.hidden ? theme::kDim : theme::kText, theme::kFontSmall, row.trace.empty() ? 6.0f : 18.0f, DWRITE_FONT_WEIGHT_NORMAL);
            for (size_t k = 0; k < b.heads.size() && k < row.cells.size(); ++k) {
                const bool now = b.kind == ValueBlock::Kind::Measured && k == 0;
                cell(static_cast<int>(k), y + 1, row.cells[k], now ? colour : theme::kText, theme::kFontSmall, 0, now ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL);
            }
        }
    }
    if (over > 0) {   // the last line of the panel, under the table
        const wchar_t* more = down < over - 1 ? L"More values below: turn the wheel here" : L"Turn the wheel to go back up";
        drawText(rt, sc, more, v.x0 + 6, v.y1 + 1, theme::kDim, theme::kFontTiny, v.w() - 12);
    }
}

}  // namespace ohm
