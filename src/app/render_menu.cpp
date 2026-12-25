// src/app/render_menu.cpp - the open context menu, over everything: a raised panel in the window's theme, a check
// column, the labels, the shortcuts on the right in the dim colour, the highlighted row in a soft accent.
#include "render_internal.h"

#include <algorithm>

namespace ohm {

void drawMenu(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s) {
    const MenuGeom g = menuGeom(s);
    if (g.rows.empty()) return;
    const Rc& b = g.box;
    // A soft shadow below and to the right, then the panel and its border.
    for (int k = 3; k >= 1; --k) {
        const float o = static_cast<float>(k) * 2;
        rt.FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(b.x0 + o / 2, b.y0 + o, b.x1 + o, b.y1 + o), 6, 6),
                                sc.brush(rt, 0x26000000u));
    }
    const D2D1_ROUNDED_RECT box = D2D1::RoundedRect(D2D1::RectF(b.x0, b.y0, b.x1, b.y1), 5, 5);
    rt.FillRoundedRectangle(box, sc.brush(rt, theme::mix(theme::kPanel, theme::kText, 0.05)));
    rt.DrawRoundedRectangle(box, sc.brush(rt, theme::mix(theme::kLine, theme::kText, 0.12)), 1.0f);
    for (size_t i = 0; i < g.rows.size(); ++i) {
        const MenuItem& it = s.menu.items[i];
        const Rc& r = g.rows[i];
        if (r.h() <= 0) continue;   // beyond the box
        if (it.label.empty()) {
            const float y = (r.y0 + r.y1) / 2;
            rt.DrawLine({r.x0 + 8, y}, {r.x1 - 8, y}, sc.brush(rt, theme::kLine), 1.0f);
            continue;
        }
        const bool hot = static_cast<int>(i) == s.menu.hot && it.enabled;
        if (hot)
            rt.FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(r.x0, r.y0 + 1, r.x1, r.y1 - 1), 4, 4),
                                    sc.brush(rt, theme::mix(theme::kPanel, theme::kAccent, 0.32)));
        const uint32_t ink = !it.enabled ? theme::mix(theme::kPanel, theme::kDim, 0.6) : hot ? theme::bright() : theme::kText;
        if (it.checked) {   // a tick in the first column
            ID2D1SolidColorBrush* tick = sc.brush(rt, it.enabled ? theme::kAccent : ink);
            const float cx = r.x0 + 12, cy = (r.y0 + r.y1) / 2;
            rt.DrawLine({cx - 5, cy}, {cx - 1.5f, cy + 3.5f}, tick, 1.8f);
            rt.DrawLine({cx - 1.5f, cy + 3.5f}, {cx + 5, cy - 4}, tick, 1.8f);
        }
        float sw = 0, sh = 0;
        if (!it.shortcut.empty()) textSize(sc, wide(it.shortcut), theme::kFontSmall, DWRITE_FONT_WEIGHT_NORMAL, sw, sh);
        const float textY = (r.y0 + r.y1) / 2 - theme::kFont * 0.66f;
        drawText(rt, sc, wide(it.label), r.x0 + 26, textY, ink, theme::kFont, r.w() - 34 - (sw > 0 ? sw + 20 : 0));
        if (sw > 0)
            drawText(rt, sc, wide(it.shortcut), r.x1 - 10 - sw, (r.y0 + r.y1) / 2 - sh / 2,
                     it.enabled ? (hot ? theme::mix(theme::kText, theme::bright(), 0.5) : theme::kDim) : ink, theme::kFontSmall, sw + 2);
    }
    if (g.above || g.below) {   // where in the whole list the box is
        const float n = static_cast<float>(g.rows.size()), all = b.h() - 12;
        const float shown = static_cast<float>(std::count_if(g.rows.begin(), g.rows.end(), [](const Rc& r) { return r.h() > 0; }));
        const float y = b.y0 + 6 + all * static_cast<float>(std::clamp(s.menu.top, 0, g.last)) / n;
        rt.FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(b.x1 - 6, y, b.x1 - 3, y + all * shown / n), 1.5f, 1.5f), sc.brush(rt, theme::kDim));
    }
}

}  // namespace ohm
