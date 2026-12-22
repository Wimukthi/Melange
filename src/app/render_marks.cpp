// src/app/render_marks.cpp - the marks on the sheet that are not symbols: a net label's tag and a text note.
#include "render_internal.h"

#include <algorithm>
#include <cmath>
#include <utility>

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
    rt.FillRectangle(body, sc.brush(rt, theme::mix(theme::kCanvas, color, 0.12)));
    for (int k = 0; k < 5; ++k) rt.DrawLine(pts[k], pts[(k + 1) % 5], ink, std::max(1.0f, 0.06f * z));
    float tw = 0, th = 0;
    textSize(sc, wide(text), font, DWRITE_FONT_WEIGHT_NORMAL, tw, th);
    const float room = body.right - body.left - 0.2f * z;
    tw = std::min(tw, room);
    drawText(rt, sc, wide(text), (body.left + body.right - tw) / 2, (body.top + body.bottom - th) / 2, color, font, std::max(room, 8.0f));
    rt.FillEllipse(D2D1::Ellipse({ x, y }, std::max(1.5f, 0.1f * z), std::max(1.5f, 0.1f * z)), ink);
}

void drawPort(ID2D1RenderTarget& rt, StyleCache& sc, const std::string& text, float x, float y, int rot, double zoom, uint32_t color) {
    drawAnnotation(rt, sc, Part::Type::Label, text, x, y, rot, zoom, color);
    // A second, filled point beyond the tag: this net leaves the sheet.
    Part p;
    p.type = Part::Type::Label;
    p.comp.expr = text;
    const float z = static_cast<float>(zoom), w = static_cast<float>(annotationWidth(p)) * z;
    const bool across = (rot & 1) == 0;
    const float s = (rot & 3) == 2 || (rot & 3) == 3 ? -1.0f : 1.0f, d = across ? w : 1.6f * z;
    const auto pt = [&](float along, float off) { return across ? D2D1::Point2F(x + s * along, y + off) : D2D1::Point2F(x + off, y + s * along); };
    ID2D1SolidColorBrush* ink = sc.brush(rt, color);
    for (int k = 0; k <= 8; ++k) {   // the triangle in strokes
        const float u = static_cast<float>(k) / 8;
        rt.DrawLine(pt(d + 0.1f * z + 0.5f * z * u, -0.5f * z * (1 - u)), pt(d + 0.1f * z + 0.5f * z * u, 0.5f * z * (1 - u)), ink, 0.08f * z);
    }
}

void drawBlock(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Part& block, uint32_t color, float width) {
    Part q = block;
    q.rot = 0;
    const Box flat = partBox(q);
    const double h = (flat.y1 - flat.y0) / 2;
    const auto at = [&](double x, double y) {   // an offset at rot 0, on the screen
        if (block.rot & 4) x = -x;
        for (int r = block.rot & 3; r > 0; --r) std::swap(x, y), x = -x;
        return D2D1::Point2F(s.sx(block.pos.x + x), s.sy(block.pos.y + y));
    };
    const D2D1_POINT_2F a = at(-4, -h), b = at(4, h);
    const D2D1_RECT_F r = D2D1::RectF(std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x), std::max(a.y, b.y));
    ID2D1SolidColorBrush* ink = sc.brush(rt, color);
    rt.FillRectangle(r, sc.brush(rt, theme::mix(theme::kCanvas, theme::kAccent, 0.10)));
    rt.DrawRectangle(r, ink, width);
    const std::vector<Pt> pins = pinPositions(q);
    const float z = static_cast<float>(s.zoom), font = std::max(5.0f, 0.6f * z);
    for (size_t k = 0; k < pins.size(); ++k) {
        const double side = static_cast<int>(k) < block.left ? -1 : 1, y = pins[k].y - q.pos.y;
        const bool bus = !busNets(block.comp.nodes[k]).empty();
        rt.DrawLine(at(5 * side, y), at(4 * side, y), bus ? sc.brush(rt, theme::kBus) : ink, bus ? 2.2f * width : width);
        // The name, upright, against the pin's edge.
        const std::wstring name = wide(block.comp.nodes[k]);
        float tw = 0, th = 0;
        textSize(sc, name, font, DWRITE_FONT_WEIGHT_NORMAL, tw, th);
        const D2D1_POINT_2F in = at(3.8 * side, y), out = at(4 * side, y);
        const float room = 3.6f * z, t = std::min(tw, room);
        float x = in.x - t / 2, ty = in.y - th / 2;
        if (std::abs(in.y - out.y) < 0.5f) x = in.x > out.x ? in.x : in.x - t;
        else ty = in.y > out.y ? in.y : in.y - th;
        drawText(rt, sc, name, x, ty, theme::mix(theme::kValue, theme::kLabel, 0.5), font, room);
    }
}

void drawPinTexts(ID2D1RenderTarget& rt, StyleCache& sc, const ChipDrawing& d, float cx, float cy, double scale, int rot) {
    const float font = std::max(5.0f, 0.6f * static_cast<float>(scale)), tiny = 0.75f * font;
    const uint32_t ink = theme::mix(theme::kValue, theme::kLabel, 0.5);
    const ChipSize z = chipSize(d);
    const auto turned = [&](double x, double y) {   // as pinPositions
        if (rot & 4) x = -x;
        for (int r = rot & 3; r > 0; --r) x = -std::exchange(y, x);
        return Vec{ x, y };
    };
    for (const PinSpot& p : d.pins) {
        const Pt at = chipPin(d, p);
        const bool level = p.side == 'L' || p.side == 'R';
        const double ex = level ? (at.x < 0 ? -z.w : z.w) : at.x, ey = level ? at.y : d.shape == ChipDrawing::Shape::Amp ? 0.5 * at.y : (at.y < 0 ? -z.h : z.h);   // where its lead meets the box, or the triangle's slope
        const Vec edge = turned(ex, ey), out = turned(at.x, at.y);
        const double ux = out.x - edge.x, uy = out.y - edge.y;   // outwards, one step
        const float x = cx + static_cast<float>(edge.x * scale), y = cy + static_cast<float>(edge.y * scale), gap = 0.3f * static_cast<float>(scale);
        float w = 0, h = 0;
        if (d.shape != ChipDrawing::Shape::Amp) {
            textSize(sc, wide(p.label), font, DWRITE_FONT_WEIGHT_NORMAL, w, h);
            const float tx = std::abs(uy) > 0.5 ? x - w / 2 : ux < 0 ? x + gap : x - gap - w;
            const float ty = std::abs(uy) < 0.5 ? y - h / 2 : uy < 0 ? y + gap * 0.5f : y - gap * 0.5f - h;
            drawText(rt, sc, wide(p.label), tx, ty, ink, font, w + 2);
        }
        if (p.number.empty() || tiny < 5) continue;
        textSize(sc, wide(p.number), tiny, DWRITE_FONT_WEIGHT_NORMAL, w, h);
        const float mx = cx + static_cast<float>((edge.x + out.x) / 2 * scale), my = cy + static_cast<float>((edge.y + out.y) / 2 * scale);
        if (std::abs(uy) > 0.5) drawText(rt, sc, wide(p.number), mx + 3 + 0.2f * static_cast<float>(scale), my - h / 2, theme::kDim, tiny, w + 2);
        else drawText(rt, sc, wide(p.number), mx - w / 2, my - h - 0.5f, theme::kDim, tiny, w + 2);
    }
}

void drawChipNames(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Part& chip) {
    if (chip.drawing.has()) {
        drawPinTexts(rt, sc, chip.drawing, s.sx(chip.pos.x), s.sy(chip.pos.y), s.zoom, chip.rot);
        return;
    }
    const float font = std::max(5.0f, 0.6f * static_cast<float>(s.zoom));
    const uint32_t ink = theme::mix(theme::kValue, theme::kLabel, 0.5);
    const std::vector<Pt> pins = pinPositions(chip);
    const TypeInfo* t = findType(chip.comp.type);
    if (t == nullptr) return;
    const std::vector<std::string>& names = chip.comp.type == "X" ? chip.comp.nodes : t->pins;   // a library chip: its definition's pins
    for (size_t k = 0; k < pins.size() && k < names.size(); ++k) {
        // Inside the box, 0.4 from the pin's edge, upright whatever the rotation.  The pins come in from the left and
        // the right at rot 0, from the top and the bottom turned a quarter.
        const double dx = pins[k].x - chip.pos.x, dy = pins[k].y - chip.pos.y;
        if (chip.comp.type == "MCU" && (names[k] == "vdd" || names[k] == "vss")) continue;   // its + and - say which
        const bool across = (chip.rot & 1) == 0;
        const double ix = chip.pos.x + (across ? dx - (dx > 0 ? 1.4 : -1.4) : dx), iy = chip.pos.y + (across ? dy : dy - (dy > 0 ? 1.6 : -1.6));
        const std::wstring name = wide(names[k]);
        float tw = 0, th = 0;
        textSize(sc, name, font, DWRITE_FONT_WEIGHT_NORMAL, tw, th);
        const float x = static_cast<float>(s.sx(ix)), y = static_cast<float>(s.sy(iy));
        const float left = !across ? x - tw / 2 : dx > 0 ? x - tw : x;   // against the edge the pin comes in at
        drawText(rt, sc, name, left, y - th / 2, ink, font, tw + 2);
    }
}

void drawCurrentDots(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Schematic& sch, const Engine& g) {
    ID2D1SolidColorBrush* dotInk = sc.brush(rt, theme::kCurrentDot);
    for (const Part& q : sch.parts) {
        if (q.type != Part::Type::Component) continue;
        const bool twoTerminal = q.comp.nodes.size() == 2 && q.comp.type != "Inverter" && q.comp.type != "PWM";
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
        double phase = std::fmod(s.animation * s.prefs.dotSpeed * spd, 0.9);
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
