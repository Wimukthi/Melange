// src/app/render_stress.cpp - Real mode's magic smoke on the canvas: a part over its rating glows, warmer as it nears
// its burning point; a burnt part is sooted over and smokes.
#include "render_internal.h"

#include <algorithm>
#include <cmath>

namespace ohm {

void drawStress(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Part& q, const PartStress& st, bool over) {
    const Box b = partBox(q);
    const float cx = (s.sx(b.x0) + s.sx(b.x1)) / 2, cy = (s.sy(b.y0) + s.sy(b.y1)) / 2;
    const float zoom = static_cast<float>(s.zoom);
    const float rx = std::abs(s.sx(b.x1) - s.sx(b.x0)) / 2 + 0.3f * zoom + 4;
    const float ry = std::abs(s.sy(b.y1) - s.sy(b.y0)) / 2 + 0.3f * zoom + 4;
    const auto argb = [](double alpha, uint32_t rgb) {
        return (static_cast<uint32_t>(std::clamp(alpha, 0.0, 1.0) * 255.0) << 24) | (rgb & 0xFFFFFFu);
    };
    if (over && st.heats && !st.burnt && st.temp - st.ambient >= 5) {   // a warm part: its temperature under it
        const int deg = static_cast<int>(std::lround(st.temp));
        const double warm = std::clamp((st.temp - st.ambient) / 100.0, 0.0, 1.0);
        drawText(rt, sc, std::to_wstring(deg) + L" \u00B0C", cx - rx * 0.5f, cy + ry - 2, theme::mix(0xFFFFD27Au, 0xFFFF6A4Au, static_cast<float>(warm)),
                 std::clamp(zoom * 0.6f, 9.0f, 13.0f), rx * 2);
    }
    if (!st.burnt) {
        if (over || st.ratio < 1) return;
        // Amber at the rating, red at the burning point; it pulses faster the hotter it is.
        const double heat = std::clamp((st.ratio - 1) / std::max(0.1, st.burnAt - 1), 0.0, 1.0);
        const double pulse = 0.8 + 0.2 * std::sin(s.animation * (4 + 8 * heat));
        const uint32_t rgb = heat < 0.5 ? 0xFFB347u : 0xFF5A36u;
        for (int ring = 3; ring >= 1; --ring) {
            const float k = 1 + 0.25f * static_cast<float>(ring);
            rt.FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rx * k, ry * k),
                           sc.brush(rt, argb((0.10 + 0.18 * heat) * pulse / ring, rgb)));
        }
        return;
    }
    if (!over) {   // soot below the symbol
        rt.FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rx, ry), sc.brush(rt, argb(0.85, 0x2A211Cu)));
        return;
    }
    // Above it: a scorch ring and three puffs of smoke rising from it.
    rt.DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rx, ry), sc.brush(rt, argb(0.9, 0x5C4030u)), 2.0f);
    const float unit = std::max(4.0f, zoom * 0.35f);
    for (int i = 0; i < 3; ++i) {
        const double phase = std::fmod(s.animation * 0.5 + i / 3.0, 1.0);   // 0 at the part, 1 gone
        const float y = cy - ry * 0.6f - static_cast<float>(phase) * unit * 6;
        const float x = cx + static_cast<float>(std::sin(phase * 6 + i)) * unit;
        const float r = unit * (0.6f + static_cast<float>(phase) * 1.4f);
        rt.FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), r, r), sc.brush(rt, argb(0.55 * (1 - phase), 0x9AA0A6u)));
    }
}

}  // namespace ohm
