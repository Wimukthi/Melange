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

std::vector<std::string> wireNodes(const Editor& e, const Engine& g) {
    const Schematic& sch = e.doc();
    const Netlist& net = g.netlist();
    std::vector<std::string> node(sch.wires.size());
    // Every pin position with its node name.
    std::vector<std::pair<Pt, const std::string*>> pins;
    for (const Part& p : sch.parts) {
        auto it = net.pinNodes.find(p.comp.id);
        if (it == net.pinNodes.end()) continue;
        const std::vector<Pt> pp = pinPositions(p);
        for (size_t k = 0; k < pp.size() && k < it->second.size(); ++k) pins.emplace_back(pp[k], &it->second[k]);
    }
    for (size_t i = 0; i < sch.wires.size(); ++i) {
        for (const auto& pin : pins)
            if (ed::onWire(pin.first, sch.wires[i])) {
                node[i] = *pin.second;
                break;
            }
    }
    // A wire end that touches another wire connects; propagate that a few times.
    for (int pass = 0; pass < 4; ++pass) {
        bool changed = false;
        for (size_t i = 0; i < sch.wires.size(); ++i) {
            if (!node[i].empty()) continue;
            for (size_t j = 0; j < sch.wires.size(); ++j) {
                if (i == j || node[j].empty()) continue;
                if (ed::onWire(sch.wires[i].a, sch.wires[j]) || ed::onWire(sch.wires[i].b, sch.wires[j])) {
                    node[i] = node[j];
                    changed = true;
                    break;
                }
            }
        }
        if (!changed) break;
    }
    return node;
}

double circuitMaxVoltage(const Editor& e, const Engine& g) {
    (void)e;
    double m = 0;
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

    // The parts and their labels.
    const float width = symbolStrokeWidth(s.zoom);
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
        std::wstring probeName;
        if (q.type == Part::Type::Ground) {
            d.ground = true;
            d.ink = sc.brush(rt, selected ? theme::kAccent : theme::kText);
        } else if (q.type == Part::Type::Probe) {
            d.probe = true;
            d.ink = sc.brush(rt, theme::traceColor(probeIndex));
            probeName = wide(q.comp.id);
            d.probeName = probeName.c_str();
            d.label = sc.format(theme::kFontTiny, DWRITE_FONT_WEIGHT_NORMAL);
            ++probeIndex;
        } else {
            d.kind = q.comp.kind;
            d.wave = q.comp.wave.type;
            d.closed = q.comp.closed;
            d.ink = sc.brush(rt, selected ? theme::kAccent : theme::kText);
        }
        drawSymbol(rt, d);

        // The selection highlight around the part.
        if (selected) {
            const Box b = partBox(q);
            rt.DrawRectangle(D2D1::RectF(s.sx(b.x0), s.sy(b.y0), s.sx(b.x1), s.sy(b.y1)),
                             sc.brush(rt, theme::kAccent), 1.2f);
        }

        // The id and the main value beside the symbol: above and below a horizontal part, to the
        // right of a vertical one; when that would cover a wire or another part, the other sides.
        std::wstring label = wide(q.comp.id);
        const std::vector<Field> fs = e.fields(static_cast<int>(i));
        if (fs.size() > 1) label += L"  " + wide(fs[1].text + fs[1].unit);
        float lw = 0, lh = 0;
        textSize(sc, label, theme::kLabelFont, DWRITE_FONT_WEIGHT_NORMAL, lw, lh);
        const Box b = partBox(q);
        const D2D1_RECT_F own = {s.sx(b.x0), s.sy(b.y0), s.sx(b.x1), s.sy(b.y1)};
        const bool horizontal = (own.right - own.left) >= (own.bottom - own.top);
        const float cx = (own.left + own.right) / 2, cy = (own.top + own.bottom) / 2;
        D2D1_RECT_F cand[4] = {
            {cx - lw / 2, own.top - 5 - lh, cx + lw / 2, own.top - 5},          // above
            {cx - lw / 2, own.bottom + 5, cx + lw / 2, own.bottom + 5 + lh},    // below
            {own.right + 7, cy - lh / 2, own.right + 7 + lw, cy + lh / 2},      // right
            {own.left - 7 - lw, cy - lh / 2, own.left - 7, cy + lh / 2},        // left
        };
        D2D1_RECT_F chosen = cand[0];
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
            if (clear) {
                chosen = r;
                break;
            }
        }
        drawText(rt, sc, label, chosen.left, chosen.top, theme::kText, theme::kLabelFont, 400.0f);
    }

    // The moving dots that show the current through the two-terminal parts.
    if (running) {
        ID2D1SolidColorBrush* dotInk = sc.brush(rt, theme::kCurrentDot);
        for (const Part& q : sch.parts) {
            if (q.type != Part::Type::Component) continue;
            const bool twoTerminal = q.comp.kind != Kind::NPN && q.comp.kind != Kind::PNP &&
                                     q.comp.kind != Kind::NMOS && q.comp.kind != Kind::OpAmp;
            if (!twoTerminal) continue;
            const double cur = g.current(q.comp.id);
            if (std::abs(cur) < 1e-12) continue;
            const std::vector<Pt> pins = pinPositions(q);
            if (pins.size() != 2) continue;
            const Pt a = pins[0], b = pins[1];  // a positive current flows from a to b
            const double len = std::hypot(b.x - a.x, b.y - a.y);
            if (len <= 0) continue;
            // The speed follows the logarithm of the current: 0.25 to 3 divisions per second.
            const double spd = std::clamp(0.4 + 0.4 * std::log10(std::max(std::abs(cur), 1e-9) * 1e6), 0.25, 3.0);
            double phase = std::fmod(s.animation * spd, 0.9);
            if (phase < 0) phase += 0.9;
            for (double u = phase; u < len; u += 0.9) {
                const double t = cur > 0 ? u / len : 1.0 - u / len;
                const float x = s.sx(a.x) + (s.sx(b.x) - s.sx(a.x)) * static_cast<float>(t);
                const float y = s.sy(a.y) + (s.sy(b.y) - s.sy(a.y)) * static_cast<float>(t);
                rt.FillEllipse(D2D1::Ellipse({x, y}, 2.6f, 2.6f), dotInk);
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
            d.kind = s.placeKind;
            d.closed = false;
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