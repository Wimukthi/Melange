// src/app/render_marks.cpp - the marks on the sheet that are not symbols: a net label's tag and a text note.
#include "render_internal.h"

#include <algorithm>
#include <cmath>

namespace ohm {

void drawAnnotation(ID2D1RenderTarget& rt, StyleCache& sc, Part::Type type, const std::string& text, float x, float y, int rot, double zoom,
                    uint32_t color) {
    Part p;
    p.type = type;
    p.comp.expr = text;
    const float z = static_cast<float>(zoom);
    const float w = static_cast<float>(annotationWidth(p));   // grid units, as partBox
    if (type == Part::Type::Note) {
        const float font = std::max(6.0f, 0.7f * z);
        drawText(rt, sc, wide(text), x, y - 0.8f * z, color, font, std::max(w * z, 8.0f));
        return;
    }
    // The tag: a point at the pin, then a box with the net's name, the way rot says; the text upright.
    ID2D1SolidColorBrush* ink = sc.brush(rt, color);
    const float font = std::max(6.0f, 0.6f * z);
    D2D1_POINT_2F pts[5];
    D2D1_RECT_F body;
    switch (rot & 3) {
        case 1:
        case 3: {
            const float s = (rot & 3) == 1 ? 1.0f : -1.0f, hw = (w / 2 - 0.25f) * z;
            pts[0] = { x, y };
            pts[1] = { x + hw, y + s * 0.5f * z };
            pts[2] = { x + hw, y + s * 1.6f * z };
            pts[3] = { x - hw, y + s * 1.6f * z };
            pts[4] = { x - hw, y + s * 0.5f * z };
            body = D2D1::RectF(x - hw, std::min(y + s * 0.5f * z, y + s * 1.6f * z), x + hw, std::max(y + s * 0.5f * z, y + s * 1.6f * z));
            break;
        }
        default: {
            const float s = (rot & 3) == 2 ? -1.0f : 1.0f;
            pts[0] = { x, y };
            pts[1] = { x + s * 0.5f * z, y - 0.5f * z };
            pts[2] = { x + s * w * z, y - 0.5f * z };
            pts[3] = { x + s * w * z, y + 0.5f * z };
            pts[4] = { x + s * 0.5f * z, y + 0.5f * z };
            body = D2D1::RectF(std::min(x + s * 0.5f * z, x + s * w * z), y - 0.5f * z, std::max(x + s * 0.5f * z, x + s * w * z), y + 0.5f * z);
            break;
        }
    }
    rt.FillRectangle(body, sc.brush(rt, theme::mix(theme::kBg, color, 0.12)));
    for (int k = 0; k < 5; ++k) rt.DrawLine(pts[k], pts[(k + 1) % 5], ink, std::max(1.0f, 0.06f * z));
    float tw = 0, th = 0;
    textSize(sc, wide(text), font, DWRITE_FONT_WEIGHT_NORMAL, tw, th);
    const float room = body.right - body.left - 0.2f * z;
    tw = std::min(tw, room);
    drawText(rt, sc, wide(text), (body.left + body.right - tw) / 2, (body.top + body.bottom - th) / 2, color, font, std::max(room, 8.0f));
    rt.FillEllipse(D2D1::Ellipse({ x, y }, std::max(1.5f, 0.1f * z), std::max(1.5f, 0.1f * z)), ink);
}

void drawCurrentDots(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Schematic& sch, const Engine& g) {
    ID2D1SolidColorBrush* dotInk = sc.brush(rt, theme::kCurrentDot);
    for (const Part& q : sch.parts) {
        if (q.type != Part::Type::Component) continue;
        const bool twoTerminal = q.comp.nodes.size() == 2;
        if (!twoTerminal) continue;
        const double cur = g.current(q.comp.id);
        if (std::abs(cur) < 1e-9) continue;  // no dots below 1 nA
        const std::vector<Pt> pins = pinPositions(q);
        if (pins.size() != 2) continue;
        const Pt a = pins[0], b = pins[1];  // a positive current flows from a to b
        const double len = std::hypot(b.x - a.x, b.y - a.y);
        if (len <= 0) continue;
        // The dots skip the symbol's own area: the circle of a V or I source, the plates of a
        // capacitor, the triangle of a diode.
        const double skip = q.comp.type == "V" || q.comp.type == "I"
                                ? 1.25
                                : q.comp.type == "C"
                                    ? 0.3
                                    : q.comp.type == "D" ? 0.6 : 0.0;
        // The speed follows the logarithm of the current: 0.25 to 3 divisions per second.
        const double spd = std::clamp(0.4 + 0.4 * std::log10(std::max(std::abs(cur), 1e-9) * 1e6), 0.25, 3.0);
        double phase = std::fmod(s.animation * spd, 0.9);
        if (phase < 0) phase += 0.9;
        for (double u = phase; u < len; u += 0.9) {
            const double t = cur > 0 ? u / len : 1.0 - u / len;
            const double gx = a.x + (b.x - a.x) * t, gy = a.y + (b.y - a.y) * t;
            if (skip > 0 && std::hypot(gx - q.pos.x, gy - q.pos.y) < skip) continue;
            const float x = s.sx(a.x) + (s.sx(b.x) - s.sx(a.x)) * static_cast<float>(t);
            const float y = s.sy(a.y) + (s.sy(b.y) - s.sy(a.y)) * static_cast<float>(t);
            rt.FillEllipse(D2D1::Ellipse({x, y}, 2.6f, 2.6f), dotInk);
        }
    }
}

}  // namespace ohm
