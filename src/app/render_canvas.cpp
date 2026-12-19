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
    ID2D1SolidColorBrush* ink = sc.brush(rt, theme::mix(theme::kCanvas, theme::kGrid, t));
    if (!ink) return;
    const Vec a = s.toGrid(canvas.x0, canvas.y0), b = s.toGrid(canvas.x1 + 1.0f, canvas.y1 + 1.0f);
    const int gx0 = static_cast<int>(std::floor(a.x / step)) * step;
    const int gx1 = static_cast<int>(std::ceil(b.x / step)) * step;
    const int gy0 = static_cast<int>(std::floor(a.y / step)) * step;
    const int gy1 = static_cast<int>(std::ceil(b.y / step)) * step;
    const int style = static_cast<int>(s.prefs.grid);
    if (style == 3) return;
    if (style == 1) {
        for (int gx = gx0; gx <= gx1; gx += step) rt.DrawLine({ s.sx(gx), canvas.y0 }, { s.sx(gx), canvas.y1 }, ink, gx % 10 == 0 ? 1.0f : 0.5f);
        for (int gy = gy0; gy <= gy1; gy += step) rt.DrawLine({ canvas.x0, s.sy(gy) }, { canvas.x1, s.sy(gy) }, ink, gy % 10 == 0 ? 1.0f : 0.5f);
        return;
    }
    for (int gx = gx0; gx <= gx1; gx += step) {
        for (int gy = gy0; gy <= gy1; gy += step) {
            const float x = s.sx(gx), y = s.sy(gy);
            if (style == 2) {
                rt.FillRectangle(D2D1::RectF(x - 3, y - 0.5f, x + 3, y + 0.5f), ink);
                rt.FillRectangle(D2D1::RectF(x - 0.5f, y - 3, x + 0.5f, y + 3), ink);
                continue;
            }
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
                     sc.brush(rt, theme::kCanvas));
    dotGrid(rt, sc, s, l.canvas);

    const Schematic& sch = e.doc();
    const bool running = g.running();
    const std::vector<int> selParts = e.selectedParts();
    drawWires(rt, sc, s, e, g);

    // The parts; their labels come in the loop below the dots.
    const float width = symbolStrokeWidth(s.zoom);
    std::vector<uint32_t> labelColor(sch.parts.size(), theme::kLabel);
    const std::vector<std::string> probes = e.probeIds();   // their trace colours
    const std::string prefix = e.prefix();
    for (size_t i = 0; i < sch.parts.size(); ++i) {
        const Part& q = sch.parts[i];
        const bool selected = std::binary_search(selParts.begin(), selParts.end(), static_cast<int>(i));
        if (q.type == Part::Type::Label || q.type == Part::Type::Note) {
            if (isPort(q)) drawPort(rt, sc, q.comp.expr, s.sx(q.pos.x), s.sy(q.pos.y), q.rot, s.zoom, selected ? theme::kAccent : theme::kPort);
            else drawAnnotation(rt, sc, q.type, q.comp.expr, s.sx(q.pos.x), s.sy(q.pos.y), q.rot, s.zoom,
                           selected ? theme::kAccent : q.type == Part::Type::Label ? theme::kNet : theme::kNote);
            if (selected) {
                const Box b = partBox(q);
                rt.DrawRectangle(D2D1::RectF(s.sx(b.x0), s.sy(b.y0), s.sx(b.x1), s.sy(b.y1)), sc.brush(rt, theme::kAccent), 1.2f);
            }
            continue;
        }
        SymbolSpec d;
        d.cx = s.sx(q.pos.x);
        d.cy = s.sy(q.pos.y);
        d.scale = s.zoom;
        d.rot = q.rot;
        d.width = width;
        if (q.type == Part::Type::Ground) {
            d.ground = true;
            d.ink = sc.brush(rt, selected ? theme::kAccent : theme::kPart);
        } else if (q.type == Part::Type::Probe) {
            d.probe = true;
            labelColor[i] = theme::traceColor(static_cast<int>(std::find(probes.begin(), probes.end(), prefix + q.comp.id) - probes.begin()));
            d.ink = sc.brush(rt, labelColor[i]);
        } else {
            d.type = q.comp.type;
            if (q.comp.type == "V" || q.comp.type == "I") d.wave = static_cast<Wave::Type>(static_cast<int>(q.comp.get("wave")));   // the type alone: PWL text that does not read must not stop the drawing
            if (q.comp.type == "Switch") d.closed = q.comp.get("closed") != 0;
            if (q.comp.type == "Gate" || q.comp.type == "Inverter") d.variant = static_cast<int>(q.comp.get("kind"));
            if (q.comp.type == "DFF" || q.comp.type == "JKFF") d.variant = static_cast<int>(q.comp.get("trigger"));
            if (q.comp.type == "B") d.current = q.comp.get("output") != 0;
            if (q.comp.type == "X") d.pins = static_cast<int>(q.comp.nodes.size()), d.left = q.left, d.variant = isAmp(q.comp) ? 1 : 0;
            d.ink = sc.brush(rt, selected ? theme::kAccent : theme::kPart);
        }
        if (isBlock(q)) drawBlock(rt, sc, s, q, selected ? theme::kAccent : theme::kPart, width);
        else drawSymbol(rt, d);
        if (q.type == Part::Type::Component && (q.comp.type == "MCU" || (q.comp.type == "X" && !isAmp(q.comp) && !isBlock(q)))) drawChipNames(rt, sc, s, q);

        // The selection highlight around the part.
        if (selected) {
            const Box b = partBox(q);
            rt.DrawRectangle(D2D1::RectF(s.sx(b.x0), s.sy(b.y0), s.sx(b.x1), s.sy(b.y1)),
                             sc.brush(rt, theme::kAccent), 1.2f);
        }
    }

    // The moving dots that show the current through the two-terminal parts, below the labels.
    if (running && s.prefs.dots != 0) drawCurrentDots(rt, sc, s, sch, g);

    // The labels, after every part: they avoid the wires, the parts and the labels already placed
    // in this frame.  A vertical part: the id, the value below it; a horizontal one: one line.
    // The id in kText, the value in kDim; a probe's name is alone, in its trace colour; ground: none.
    {
        std::vector<D2D1_RECT_F> placed;
        for (size_t i = 0; i < sch.parts.size(); ++i) {
            const Part& q = sch.parts[i];
            if (q.type == Part::Type::Ground || q.type == Part::Type::Label || q.type == Part::Type::Note) continue;
            std::wstring id = wide(q.comp.id);
            std::wstring value;
            uint32_t color = theme::kLabel;
            if (q.type == Part::Type::Probe)
                color = labelColor[i];
            else
                value = mainValue(q.comp);
            if (s.prefs.showNames == 0 && q.type != Part::Type::Probe) id.clear();
            if (s.prefs.showValues == 0) value.clear();
            if (id.empty()) std::swap(id, value), color = theme::kValue;
            if (id.empty()) continue;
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
                    drawText(rt, sc, value, xVal, chosen.top + idH, theme::kValue, theme::kLabelFont, blockW);
                else
                    drawText(rt, sc, value, xId + idW + gap, chosen.top, theme::kValue, theme::kLabelFont, blockW);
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
                rt.FillEllipse(D2D1::Ellipse({x, y}, 2.2f, 2.2f), sc.brush(rt, theme::kCanvas));
            }
        }
    }

    // The wire being drawn.
    if (s.mode == Mode::Wire && s.wireStarted && s.mouseX >= 0 && s.mouseY >= 0) {
        const Vec at = s.toGrid(s.mouseX, s.mouseY);
        const Pt cur{static_cast<int>(std::lround(at.x)), static_cast<int>(std::lround(at.y))};
        ID2D1SolidColorBrush* ink = sc.brush(rt, theme::kAccent);
        const float thick = s.wireBus ? 5.0f : 2.0f;
        const Pt a = s.wireStart;
        const Pt corner = s.wireHorizontalFirst ? Pt{cur.x, a.y} : Pt{a.x, cur.y};
        rt.DrawLine({s.sx(a.x), s.sy(a.y)}, {s.sx(corner.x), s.sy(corner.y)}, ink, thick);
        if (corner != cur) rt.DrawLine({s.sx(corner.x), s.sy(corner.y)}, {s.sx(cur.x), s.sy(cur.y)}, ink, thick);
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
        d.ink = sc.brush(rt, theme::mix(theme::kCanvas, theme::kAccent, 0.75));
        if (s.placeType == Part::Type::Label && s.placeModel == "port") {
            drawPort(rt, sc, "IO", d.cx, d.cy, s.placeRot, s.zoom, theme::mix(theme::kCanvas, theme::kAccent, 0.75));
        } else if (s.placeType == Part::Type::Component && s.placeModel.rfind("sheet:", 0) == 0) {
            Part ghost = e.blockGhost(s.placeModel.substr(6));
            ghost.pos = q;
            ghost.rot = s.placeRot;
            drawBlock(rt, sc, s, ghost, theme::mix(theme::kCanvas, theme::kAccent, 0.75), width);
        } else if (s.placeType == Part::Type::Label || s.placeType == Part::Type::Note) {
            drawAnnotation(rt, sc, s.placeType, s.placeType == Part::Type::Label ? "NET" : "Text", d.cx, d.cy, s.placeRot, s.zoom, theme::mix(theme::kCanvas, theme::kAccent, 0.75));
        } else {
            if (s.placeType == Part::Type::Ground) d.ground = true;
            else if (s.placeType == Part::Type::Probe) d.probe = true;
            else {
                d.type = s.placeKind;
                d.closed = false;
                d.pins = s.placePins;   // X
                if (s.placeKind == "X") {
                    const Subcircuit* def = e.library().subckt(s.placeModel.empty() ? "TL072" : s.placeModel);
                    d.variant = def != nullptr && isOpAmp(def->pins) ? 1 : 0;
                }
            }
            drawSymbol(rt, d);
        }
    }

    // The selection box.
    if (s.boxing) {
        const float x0 = std::min(s.sx(s.boxA.x), s.sx(s.boxB.x)), x1 = std::max(s.sx(s.boxA.x), s.sx(s.boxB.x));
        const float y0 = std::min(s.sy(s.boxA.y), s.sy(s.boxB.y)), y1 = std::max(s.sy(s.boxA.y), s.sy(s.boxB.y));
        rt.FillRectangle(D2D1::RectF(x0, y0, x1, y1), sc.brush(rt, theme::mix(theme::kCanvas, theme::kAccent, 0.15)));
        rt.DrawRectangle(D2D1::RectF(x0, y0, x1, y1), sc.brush(rt, theme::kAccent), 1.0f);
    }
}

}  // namespace ohm