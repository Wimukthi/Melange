// src/app/render_light.cpp - the light of an LED on the drawing: its triangle takes its colour and a glow spreads around
// it, as bright as its average current makes it look (led.h).
#include "../core/led.h"
#include "render_internal.h"

#include <algorithm>
#include <cmath>

namespace ohm {

void lightUp(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Part& q, const Library& lib, const Engine* g, SymbolSpec& d) {
    if (q.type != Part::Type::Component || q.comp.type != "D") return;
    const LedLight led = ledLight(q.comp, lib);
    d.led = led.led;
    if (!led.led || g == nullptr) return;
    const double light = led.at(g->averageCurrent(q.comp.id));
    double looks = ledLooks(light);
    if (looks < 0.04) return;   // a microampere of leakage is dark
    if (led.unseen) looks *= 0.35;
    const auto part = [](uint32_t c, int shift) { return static_cast<int>((c >> shift) & 0xFF); };
    uint32_t rgb = led.rgb;   // white light on white paper: tinted, or nothing would be seen
    if (std::abs(part(rgb, 16) - part(theme::kCanvas, 16)) + std::abs(part(rgb, 8) - part(theme::kCanvas, 8)) + std::abs(part(rgb, 0) - part(theme::kCanvas, 0)) < 90)
        rgb = theme::mix(0xFF000000u | rgb, 0xFFFFC23Cu, 0.55);
    const uint32_t body = theme::mix(theme::kCanvas, 0xFF000000u | rgb, 0.3 + 0.7 * looks);   // the symbol outlines it
    const float x = s.sx(q.pos.x), y = s.sy(q.pos.y), unit = static_cast<float>(s.zoom);
    constexpr int rings = 12;   // together a soft edge: each ring adds a little where the smaller ones lie
    const float reach = unit * static_cast<float>(1.0 + 1.5 * looks);
    const uint32_t alpha = static_cast<uint32_t>(std::lround(4 + 22 * looks));
    for (int k = rings; k >= 1; --k) {
        const float r = reach * static_cast<float>(k) / rings;
        rt.FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), r, r), sc.brush(rt, (alpha << 24) | (rgb & 0xFFFFFFu)));
    }
    d.lit = sc.brush(rt, body);
}

}  // namespace ohm
