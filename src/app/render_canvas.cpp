// src/app/render_canvas.cpp - the drawing area: dot grid, wires, joints, parts, labels, selection
// and the overlays (the pin under the mouse, the placing ghost, the wire being drawn, the box).
#include "render_internal.h"

#include "symbols.h"
#include "editor_internal.h"  // ed::onWire

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace ohm {

double circuitMaxVoltage(const Editor& e, const Engine& g) {
    // The wire-colour scale: the largest |offset| + |amplitude| of the V sources (|offset| for DC,
    // at least 1 V without any), and the largest present node voltage.
    double m = 0;
    bool anyV = false;
    for (const Part& p : e.doc().parts) {
        if (p.type != Part::Type::Component || p.comp.type != "V") continue;
        anyV = true;
        Wave w;
        try {
            w = p.comp.wave();
        } catch (const CircuitError&) {
            continue;
        }
        double peak = w.type == Wave::Type::DC ? std::abs(w.offset) : std::abs(w.offset) + std::abs(w.amplitude);
        if (w.type == Wave::Type::Pulse) peak = std::max(std::abs(w.v1), std::abs(w.v2));
        if (w.type == Wave::Type::Pwl)
            for (const auto& pt : w.points) peak = std::max(peak, std::abs(pt.second));
        m = std::max(m, peak);
    }
    if (!anyV) m = 1.0;
    for (const auto& part : g.netlist().pinNodes)
        for (const std::string& n : part.second) m = std::max(m, std::abs(g.nodeVoltage(n)));
    return m;
}

namespace {

/// The dot grid: one dot per grid unit, sparser and fainter when the zoom makes it dense.
void dotGrid(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, Rc canvas) {
    int step = 1;
    while (s.zoom * step < 7.0) step *= 2;
    const double t = std::clamp((s.zoom * step - 7.0) / 12.0, 0.15, 1.0);
    ID2D1SolidColorBrush* ink = sc.brush(rt, theme::mix(theme::kBg, theme::kLine, t));
    if (!ink) return;
    const Vec a = s.toGrid(canvas.x0, canvas.y0), b = s.toGrid(canvas.x1 + 1.0f, canvas.y1 + 1.0f);
    const int gx0 = static_cast<int>(std::floor(a.x / step)) * step;
    const int gx1 = static_cast<int>(std::ceil(b.x / step)) * step;
    const int gy0 = static_cast<int>(std::floor(a.y / step)) * step;
    const int gy1 = static_cast<int>(std::ceil(b.y / step)) * step;
    for (int gx = gx0; gx <= gx1; gx += step) {
        for (int gy = gy0; gy <= gy1; gy += step) {
            const float x = s.sx(gx), y = s.sy(gy);
            rt.FillRectangle(D2D1::RectF(x - 1, y - 1, x + 1, y + 1), ink);
        }
    }
}

/// True when a rect and an axis-aligned wire segment overlap.
bool wireHitsRect(const Wire& w, const D2D1_RECT_F& r, const UiState& s) {
    const float ax = s.sx(w.a.x), ay = s.sy(w.a.y), bx = s.sx(w.b.x), by = s.sy(w.b.y);
    if (ay == by) return ay >= r.top - 1 && ay <= r.bottom + 1 &&
                       std::min(ax, bx) <= r.right + 1 && std::max(ax, bx) >= r.left - 1;
    if (ax == bx) return ax >= r.left - 1 && ax <= r.right + 1 &&
                       std::min(ay, by) <= r.bottom + 1 && std::max(ay, by) >= r.top - 1;
    const D2D1_RECT_F box = {std::min(ax, bx), std::min(ay, by), std::max(ax, bx), std::max(ay, by)};
    return box.left <= r.right && box.right >= r.left && box.top <= r.bottom && box.bottom >= r.top;
}

bool rectsOverlap(const D2D1_RECT_F& a, const D2D1_RECT_F& b) {
    return a.left < b.right && a.right > b.left && a.top < b.bottom && a.bottom > b.top;
}

}  // namespace

void drawCanvas(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e,
                const Engine& g) {
    rt.FillRectangle(D2D1::RectF(l.canvas.x0, l.canvas.y0, l.canvas.x1, l.canvas.y1),
                     sc.brush(rt, theme::kBg));
    dotGrid(rt, sc, s, l.canvas);

    const Schematic& sch = e.doc();
    const bool running = g.running();
    const std::vector<std::string> nodes = running ? wireNodes(e, g) : std::vector<std::string>{};
    const double vmax = running ? circuitMaxVoltage(e, g) : 0.0;
    const std::vector<int> selParts = e.selectedParts(), selWires = e.selectedWires();

    // The wires, coloured by their voltage while the simulation runs.
    for (size_t i = 0; i < sch.wires.size(); ++i) {
        const Wire& w = sch.wires[i];
        const bool selected = std::binary_search(selWires.begin(), selWires.end(), static_cast<int>(i));
        uint32_t col = theme::kWireIdle;
        if (!selected && running && i < nodes.size() && !nodes[i].empty())
            col = theme::wireColor(g.nodeVoltage(nodes[i]), vmax);
        if (selected) col = theme::kAccent;
        rt.DrawLine({s.sx(w.a.x), s.sy(w.a.y)}, {s.sx(w.b.x), s.sy(w.b.y)}, sc.brush(rt, col),
                     selected ? 3.0f : 2.0f);
    }

    // The joints: three or more wire ends or pins at one point, or an end or a pin touching the
    // middle of a wire.  Never at a plain crossing.
    {
        std::map<Pt, int> count;
        for (const Wire& w : sch.wires) {
            ++count[w.a];
            ++count[w.b];
        }
        for (const Part& p : sch.parts)
            for (const Pt pin : pinPositions(p)) ++count[pin];
        std::set<Pt> dots;
        for (const auto& c : count)
            if (c.second >= 3) dots.insert(c.first);
        for (size_t v = 0; v < sch.wires.size(); ++v) {
            for (size_t u = 0; u < sch.wires.size(); ++u) {
                if (u == v) continue;
                for (Pt end : {sch.wires[u].a, sch.wires[u].b})
                    if (ed::onWire(end, sch.wires[v]) && end != sch.wires[v].a && end != sch.wires[v].b)
                        dots.insert(end);
            }
            for (const Part& p : sch.parts)
                for (Pt pin : pinPositions(p))
                    if (ed::onWire(pin, sch.wires[v]) && pin != sch.wires[v].a && pin != sch.wires[v].b)
                        dots.insert(pin);
        }
        ID2D1SolidColorBrush* ink = sc.brush(rt, running ? theme::mix(theme::kWireZero, theme::kText, 0.35)
                                                         : theme::kWireIdle);
        for (const Pt d : dots) {
            const float x = s.sx(d.x), y = s.sy(d.y);
            rt.FillEllipse(D2D1::Ellipse({x, y}, 3.0f, 3.0f), ink);
        }
    }

    // The parts; their labels come in the loop below the dots.
    const float width = symbolStrokeWidth(s.zoom);
    std::vector<uint32_t> labelColor(sch.parts.size(), theme::kText);
    int probeIndex = 0;
    for (size_t i = 0; i < sch.parts.size(); ++i) {
        const Part& q = sch.parts[i];
        const bool selected = std::binary_search(selParts.begin(), selParts.end(), static_cast<int>(i));
        SymbolSpec d;
        d.cx = s.sx(q.pos.x);
        d.cy = s.sy(q.pos.y);
        d.scale = s.zoom;
        d.rot = q.rot;
        d.width = width;
        if (q.type == Part::Type::Ground) {
            d.ground = true;
            d.ink = sc.brush(rt, selected ? theme::kAccent : theme::kText);
        } else if (q.type == Part::Type::Probe) {
            d.probe = true;
            labelColor[i] = theme::traceColor(probeIndex);
            d.ink = sc.brush(rt, labelColor[i]);
            ++probeIndex;
        } else {
            d.type = q.comp.type;
            if (q.comp.type == "V" || q.comp.type == "I") d.wave = static_cast<Wave::Type>(static_cast<int>(q.comp.get("wave")));   // the type alone: PWL text that does not read must not stop the drawing
            if (q.comp.type == "Switch") d.closed = q.comp.get("closed") != 0;
            if (q.comp.type == "B") d.current = q.comp.get("output") != 0;
            if (q.comp.type == "X") d.pins = static_cast<int>(q.comp.nodes.size());
            d.ink = sc.brush(rt, selected ? theme::kAccent : theme::kText);
        }
        drawSymbol(rt, d);

        // The selection highlight around the part.
        if (selected) {
            const Box b = partBox(q);
            rt.DrawRectangle(D2D1::RectF(s.sx(b.x0), s.sy(b.y0), s.sx(b.x1), s.sy(b.y1)),
                             sc.brush(rt, theme::kAccent), 1.2f);
        }
    }

    // The moving dots that show the current through the two-terminal parts, below the labels.
    if (running) {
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

    // The labels, after every part: they avoid the wires, the parts and the labels already placed
    // in this frame.  A vertical part: the id, the value below it; a horizontal one: one line.
    // The id in kText, the value in kDim; a probe's name is alone, in its trace colour; ground: none.
    {
        std::vector<D2D1_RECT_F> placed;
        for (size_t i = 0; i < sch.parts.size(); ++i) {
            const Part& q = sch.parts[i];
            if (q.type == Part::Type::Ground) continue;
            std::wstring id = wide(q.comp.id);
            std::wstring value;
            uint32_t color = theme::kText;
            if (q.type == Part::Type::Probe)
                color = labelColor[i];
            else
                value = mainValue(q.comp);
            float idW = 0, idH = 0, valW = 0, valH = 0;
            textSize(sc, id, theme::kLabelFont, DWRITE_FONT_WEIGHT_NORMAL, idW, idH);
            if (!value.empty()) textSize(sc, value, theme::kLabelFont, DWRITE_FONT_WEIGHT_NORMAL, valW, valH);
            const Box b = partBox(q);
            const D2D1_RECT_F own = {s.sx(b.x0), s.sy(b.y0), s.sx(b.x1), s.sy(b.y1)};
            const bool horizontal = (own.right - own.left) >= (own.bottom - own.top);
            const float cx = (own.left + own.right) / 2, cy = (own.top + own.bottom) / 2;
            const float gap = 7.0f;
            const bool twoLines = !value.empty() && !horizontal;
            const float blockW = twoLines ? std::max(idW, valW) : (value.empty() ? idW : idW + gap + valW);
            const float blockH = twoLines ? 2 * idH : idH;
            D2D1_RECT_F cand[4] = {
                {cx - blockW / 2, own.top - 5 - blockH, cx + blockW / 2, own.top - 5},          // above
                {cx - blockW / 2, own.bottom + 5, cx + blockW / 2, own.bottom + 5 + blockH},    // below
                {own.right + 7, cy - blockH / 2, own.right + 7 + blockW, cy + blockH / 2},      // right
                {own.left - 7 - blockW, cy - blockH / 2, own.left - 7, cy + blockH / 2},        // left
            };
            D2D1_RECT_F chosen = cand[0];
            int side = 0;
            int tries[4];  // a horizontal part: above, below, left, right; a vertical one: right, above, below, left
            if (horizontal) {
                tries[0] = 0;
                tries[1] = 1;
                tries[2] = 3;
                tries[3] = 2;
            } else {
                tries[0] = 2;
                tries[1] = 0;
                tries[2] = 1;
                tries[3] = 3;
            }
            for (int t = 0; t < 4; ++t) {
                const D2D1_RECT_F& r = cand[tries[t]];
                bool clear = true;
                for (const Wire& w : sch.wires)
                    if (wireHitsRect(w, r, s)) {
                        clear = false;
                        break;
                    }
                if (clear)
                    for (size_t j = 0; j < sch.parts.size() && clear; ++j) {
                        if (static_cast<int>(j) == static_cast<int>(i)) continue;
                        const Box o = partBox(sch.parts[j]);
                        const D2D1_RECT_F orect = {s.sx(o.x0), s.sy(o.y0), s.sx(o.x1), s.sy(o.y1)};
                        if (rectsOverlap(r, orect)) clear = false;
                    }
                if (clear)
                    for (const D2D1_RECT_F& r2 : placed)
                        if (rectsOverlap(r, r2)) {
                            clear = false;
                            break;
                        }
                if (clear) {
                    chosen = r;
                    side = tries[t];
                    break;
                }
            }
            placed.push_back(chosen);
            // The right side is left-aligned, the left side is right-aligned, above and below centred.
            float xId = chosen.left, xVal = chosen.left;
            if (side == 3) {
                xId = twoLines ? chosen.right - idW : chosen.right - blockW;
                xVal = chosen.right - valW;
            } else if (twoLines && side != 2) {
                xId += (blockW - idW) / 2;
                xVal += (blockW - valW) / 2;
            }
            drawText(rt, sc, id, xId, chosen.top, color, theme::kLabelFont, blockW);
            if (!value.empty()) {
                if (twoLines)
                    drawText(rt, sc, value, xVal, chosen.top + idH, theme::kDim, theme::kLabelFont, blockW);
                else
                    drawText(rt, sc, value, xId + idW + gap, chosen.top, theme::kDim, theme::kLabelFont, blockW);
            }
        }
    }

    // The pin under the mouse lights up.
    if (s.mouseX >= 0 && s.mouseY >= 0) {
        const Hit h = e.hit(s.toGrid(s.mouseX, s.mouseY));
        if (h.type == Hit::Type::Pin && h.index >= 0 && h.index < static_cast<int>(sch.parts.size())) {
            const std::vector<Pt> pins = pinPositions(sch.parts[static_cast<size_t>(h.index)]);
            if (h.pin >= 0 && h.pin < static_cast<int>(pins.size())) {
                const float x = s.sx(pins[static_cast<size_t>(h.pin)].x), y = s.sy(pins[static_cast<size_t>(h.pin)].y);
                ID2D1SolidColorBrush* ink = sc.brush(rt, theme::kAccent);
                rt.FillEllipse(D2D1::Ellipse({x, y}, 5.0f, 5.0f), ink);
                rt.FillEllipse(D2D1::Ellipse({x, y}, 2.2f, 2.2f), sc.brush(rt, theme::kBg));
            }
        }
    }

    // The wire being drawn.
    if (s.mode == Mode::Wire && s.wireStarted && s.mouseX >= 0 && s.mouseY >= 0) {
        const Vec at = s.toGrid(s.mouseX, s.mouseY);
        const Pt cur{static_cast<int>(std::lround(at.x)), static_cast<int>(std::lround(at.y))};
        ID2D1SolidColorBrush* ink = sc.brush(rt, theme::kAccent);
        const Pt a = s.wireStart;
        const Pt corner = s.wireHorizontalFirst ? Pt{cur.x, a.y} : Pt{a.x, cur.y};
        rt.DrawLine({s.sx(a.x), s.sy(a.y)}, {s.sx(corner.x), s.sy(corner.y)}, ink, 2.0f);
        if (corner != cur) rt.DrawLine({s.sx(corner.x), s.sy(corner.y)}, {s.sx(cur.x), s.sy(cur.y)}, ink, 2.0f);
        rt.FillEllipse(D2D1::Ellipse({s.sx(a.x), s.sy(a.y)}, 3.5f, 3.5f), ink);
    }

    // The placing ghost at the snapped mouse position.
    if (s.mode == Mode::Place && s.mouseX >= 0 && s.mouseY >= 0) {
        const Vec at = s.toGrid(s.mouseX, s.mouseY);
        const Pt q{static_cast<int>(std::lround(at.x)), static_cast<int>(std::lround(at.y))};
        SymbolSpec d;
        d.cx = s.sx(q.x);
        d.cy = s.sy(q.y);
        d.scale = s.zoom;
        d.rot = s.placeRot;
        d.width = width;
        d.ink = sc.brush(rt, theme::mix(theme::kBg, theme::kAccent, 0.75));
        if (s.placeType == Part::Type::Ground) d.ground = true;
        else if (s.placeType == Part::Type::Probe) d.probe = true;
        else {
            d.type = s.placeKind;
            d.closed = false;
            d.pins = 5;   // X: the library's first definition, an op-amp
        }
        drawSymbol(rt, d);
    }

    // The selection box.
    if (s.boxing) {
        const float x0 = std::min(s.sx(s.boxA.x), s.sx(s.boxB.x)), x1 = std::max(s.sx(s.boxA.x), s.sx(s.boxB.x));
        const float y0 = std::min(s.sy(s.boxA.y), s.sy(s.boxB.y)), y1 = std::max(s.sy(s.boxA.y), s.sy(s.boxB.y));
        rt.FillRectangle(D2D1::RectF(x0, y0, x1, y1), sc.brush(rt, theme::mix(theme::kBg, theme::kAccent, 0.15)));
        rt.DrawRectangle(D2D1::RectF(x0, y0, x1, y1), sc.brush(rt, theme::kAccent), 1.0f);
    }
}

}  // namespace ohm