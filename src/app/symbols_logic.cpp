// src/app/symbols_logic.cpp - the symbols of the gates and flip-flops.
#include "symbols_internal.h"

namespace ohm::symbols {

/// The gates in their classic shapes: AND NAND OR NOR XOR XNOR.
void gate(const Ctx& c) {
    const int shape = c.d.variant / 2;
    const bool inverted = c.d.variant % 2 != 0;
    std::vector<std::pair<double, double>> outline;
    if (shape == 0) {   // flat back, round front
        outline = { { 0.3, 1.6 }, { -1.7, 1.6 }, { -1.7, -1.6 }, { 0.3, -1.6 } };
        for (int k = -12; k <= 12; ++k) outline.push_back({ 0.3 + 1.6 * std::cos(k * 0.1309), 1.6 * std::sin(k * 0.1309) });
        outline.push_back({ 0.3, 1.6 });
    } else {   // a hollow back, two curves to a point
        for (int k = 10; k >= 0; --k) { const double y = 0.16 * k; outline.push_back({ -1.7 + 3.6 * std::sqrt(std::max(0.0, 1 - y / 1.6 * (0.4 + 0.6 * y / 1.6))), y }); }
        for (int k = 1; k <= 10; ++k) { const double y = 0.16 * k; outline.push_back({ -1.7 + 3.6 * std::sqrt(std::max(0.0, 1 - y / 1.6 * (0.4 + 0.6 * y / 1.6))), -y }); }
        for (int k = -9; k <= 10; ++k) { const double y = 0.16 * k; outline.push_back({ -1.7 + 0.5 * (1 - y * y / 2.56), y }); }
    }
    c.poly(outline);
    if (shape == 2) {
        std::vector<std::pair<double, double>> back;
        for (int k = -10; k <= 10; ++k) { const double y = 0.16 * k; back.push_back({ -2.1 + 0.5 * (1 - y * y / 2.56), y }); }
        c.poly(back);
    }
    const double lead = shape == 0 ? -1.7 : shape == 1 ? -1.4 : -1.8;
    c.line(-3, -1, lead, -1);
    c.line(-3, 1, lead, 1);
    if (inverted) c.circle(2.15, 0, 0.25);
    c.line(inverted ? 2.4 : 1.9, 0, 3, 0);
}

void inverter(const Ctx& c) {
    c.strokeTri(c.pt(-1.1, -1), c.pt(-1.1, 1), c.pt(0.75, 0));
    c.line(-2, 0, -1.1, 0);
    if (c.d.variant == 0) c.circle(1.0, 0, 0.25);
    c.line(c.d.variant == 0 ? 1.25 : 0.75, 0, 2, 0);
}

/// A flip-flop: a box, q above qn (with a bubble), the clock with its wedge (a bubble for a falling edge, no wedge for
/// a latch), set above, reset below.
void flipFlop(const Ctx& c, bool jk) {
    c.poly({ { -2, -2 }, { 2, -2 }, { 2, 2 }, { -2, 2 }, { -2, -2 } });
    c.line(2, -1, 3, -1);
    c.circle(2.25, 1, 0.25);
    c.line(2.5, 1, 3, 1);
    c.line(-3, -1, -2, -1);
    const double clk = jk ? 0 : 1;
    if (jk) c.line(-3, 1, -2, 1);
    c.line(-3, clk, c.d.variant == 1 ? -2.5 : -2, clk);
    if (c.d.variant == 1) c.circle(-2.25, clk, 0.25);
    if (c.d.variant != 2) c.poly({ { -2, clk - 0.4 }, { -1.4, clk }, { -2, clk + 0.4 } });
    c.line(0, -3, 0, -2);
    c.line(0, 3, 0, 2);
    // The names, drawn upright as strokes: Q, and D or J and K.
    auto glyph = [&](double x, double y, const std::vector<std::pair<double, double>>& pts) {
        const D2D1_POINT_2F at = c.pt(x, y);
        const float z = static_cast<float>(c.d.scale);
        for (size_t k = 0; k + 1 < pts.size(); ++k)
            c.rt->DrawLine({ at.x + static_cast<float>(pts[k].first) * z, at.y + static_cast<float>(pts[k].second) * z },
                           { at.x + static_cast<float>(pts[k + 1].first) * z, at.y + static_cast<float>(pts[k + 1].second) * z }, c.ink, c.d.width * 0.7f);
    };
    glyph(1.3, -1, { { -0.1, 0.35 }, { -0.25, 0.2 }, { -0.25, -0.2 }, { -0.1, -0.35 }, { 0.1, -0.35 }, { 0.25, -0.2 }, { 0.25, 0.2 }, { 0.1, 0.35 }, { -0.1, 0.35 } });
    glyph(1.3, -1, { { 0.1, 0.15 }, { 0.3, 0.4 } });
    if (jk) {
        glyph(-1.0, -1, { { -0.2, 0.2 }, { -0.1, 0.35 }, { 0.1, 0.35 }, { 0.2, 0.2 }, { 0.2, -0.35 } });
        glyph(-1.0, 1, { { -0.2, -0.35 }, { -0.2, 0.35 } });
        glyph(-1.0, 1, { { 0.22, -0.35 }, { -0.2, 0.05 }, { 0.25, 0.35 } });
    } else {
        glyph(-1.0, -1, { { -0.2, -0.35 }, { 0.05, -0.35 }, { 0.25, -0.15 }, { 0.25, 0.15 }, { 0.05, 0.35 }, { -0.2, 0.35 }, { -0.2, -0.35 } });
    }
}

}  // namespace ohm::symbols
