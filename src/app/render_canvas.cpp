// src/app/render_canvas.cpp - the drawing area: dot grid, wires, joints, parts, labels, selection
// and the overlays (the pin under the mouse, the placing ghost, the wire being drawn, the box).
#include "render_internal.h"
#include "label_place.h"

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
            if (q.comp.type == "X") d.pins = static_cast<int>(q.comp.nodes.size()), d.left = q.left, d.variant = isAmp(q.comp) ? 1 : 0, d.chip = q.drawing.has() ? &q.drawing : nullptr;
            d.ink = sc.brush(rt, selected ? theme::kAccent : theme::kPart);
        }
        const PartStress* st = sch.real && q.type == Part::Type::Component ? g.stressOf(q.comp.id) : nullptr;   // ratings and heat
        if (st) drawStress(rt, sc, s, q, *st, false);
        if (st && st->burnt) d.ink = sc.brush(rt, 0xFF6B625Cu);
        if (isBlock(q)) drawBlock(rt, sc, s, q, selected ? theme::kAccent : theme::kPart, width);
        else drawSymbol(rt, d);
        if (st) drawStress(rt, sc, s, q, *st, true);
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
        // What a label must not cover, in pixels: every part, every wire (2 px thick), and the labels placed so far.
        std::vector<Rc> all;
        all.reserve(sch.parts.size() * 2 + sch.wires.size());
        for (const Part& q : sch.parts) {
            const Box o = partBox(q);
            all.push_back({s.sx(o.x0), s.sy(o.y0), s.sx(o.x1), s.sy(o.y1)});
        }
        for (const Wire& w : sch.wires) {
            const float ax = s.sx(w.a.x), ay = s.sy(w.a.y), bx = s.sx(w.b.x), by = s.sy(w.b.y);
            all.push_back({std::min(ax, bx) - 1, std::min(ay, by) - 1, std::max(ax, bx) + 1, std::max(ay, by) + 1});
        }
        std::vector<Rc> nearby;
        for (size_t i = 0; i < sch.parts.size(); ++i) {
            const Part& q = sch.parts[i];
            if (q.type == Part::Type::Ground || q.type == Part::Type::Label || q.type == Part::Type::Note) continue;
            std::wstring id = wide(q.comp.id);
            std::wstring value;
            uint32_t color = theme::kLabel;
            if (q.type == Part::Type::Probe) {
                color = labelColor[i];
                if (!q.comp.model.empty()) value = L"I(" + wide(q.comp.model) + L")";   // a current probe
            } else
                value = mainValue(q.comp);
            if (s.prefs.showNames == 0 && q.type != Part::Type::Probe) id.clear();
            if (s.prefs.showValues == 0) value.clear();
            if (id.empty()) std::swap(id, value), color = theme::kValue;
            if (id.empty()) continue;
            float idW = 0, idH = 0, valW = 0, valH = 0;
            textSize(sc, id, theme::kLabelFont, DWRITE_FONT_WEIGHT_NORMAL, idW, idH);
            if (!value.empty()) textSize(sc, value, theme::kLabelFont, DWRITE_FONT_WEIGHT_NORMAL, valW, valH);
            const Rc own = all[i];
            const bool horizontal = own.w() >= own.h();
            const float gap = 7.0f;
            const bool twoLines = !value.empty() && !horizontal;
            const float blockW = twoLines ? std::max(idW, valW) : (value.empty() ? idW : idW + gap + valW);
            const float blockH = twoLines ? 2 * idH : idH;
            // Only what lies near can be in the way: the spots are at most 18 px and a label's size from the part.
            const float reach = 24 + std::max(blockW, blockH);
            nearby.clear();
            for (size_t k = 0; k < all.size(); ++k)
                if (k != i && all[k].x1 > own.x0 - reach && all[k].x0 < own.x1 + reach && all[k].y1 > own.y0 - reach && all[k].y0 < own.y1 + reach)
                    nearby.push_back(all[k]);
            const LabelSpot spot = placeLabel(own, blockW, blockH, horizontal, nearby);
            const Rc chosen = spot.r;
            all.push_back(chosen);
            // The right side is left-aligned, the left side is right-aligned, above and below centred.
            float xId = chosen.x0, xVal = chosen.x0;
            if (spot.side == LabelSide::Left) {
                xId = twoLines ? chosen.x1 - idW : chosen.x1 - blockW;
                xVal = chosen.x1 - valW;
            } else if (twoLines && spot.side != LabelSide::Right) {
                xId += (blockW - idW) / 2;
                xVal += (blockW - valW) / 2;
            }
            drawText(rt, sc, id, xId, chosen.y0, color, theme::kLabelFont, blockW);
            if (!value.empty()) {
                if (twoLines)
                    drawText(rt, sc, value, xVal, chosen.y0 + idH, theme::kValue, theme::kLabelFont, blockW);
                else
                    drawText(rt, sc, value, xId + idW + gap, chosen.y0, theme::kValue, theme::kLabelFont, blockW);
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
                // Its tag: the pin's name, its net and, while the circuit runs, its voltage; above right of the pin,
                // turned to the other side where the canvas ends.
                const Part& p = sch.parts[static_cast<size_t>(h.index)];
                const auto nodes = g.netlist().pinNodes.find(p.comp.id);   // as the status bar finds it
                const std::string node = nodes != g.netlist().pinNodes.end() && static_cast<size_t>(h.pin) < nodes->second.size()
                                             ? nodes->second[static_cast<size_t>(h.pin)] : "";
                std::wstring text = wide(pinTagText(pinTitle(p, static_cast<size_t>(h.pin)), netTitle(sch, node), ""));
                if (g.running() && !node.empty()) text += L"  " + num(showV(g.nodeVoltage(node)), "V");
                if (!text.empty()) {
                    float tw = 0, th = 0;
                    textSize(sc, text, theme::kLabelFont, DWRITE_FONT_WEIGHT_NORMAL, tw, th);
                    float x0 = x + 9, y0 = y - 9 - th - 4;
                    if (x0 + tw + 10 > l.canvas.x1) x0 = x - 9 - tw - 10;
                    if (y0 < l.canvas.y0) y0 = y + 9;
                    const D2D1_ROUNDED_RECT box = {D2D1::RectF(x0, y0, x0 + tw + 10, y0 + th + 4), 3, 3};
                    rt.FillRoundedRectangle(box, sc.brush(rt, theme::kPanel));
                    rt.DrawRoundedRectangle(box, sc.brush(rt, theme::kAccent), 1);
                    drawText(rt, sc, text, x0 + 5, y0 + 2, theme::kText, theme::kLabelFont, tw + 2);
                }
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
        ChipDrawing placed;   // the drawing of the library chip being placed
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
                    if (def != nullptr) placed = drawingOf(*def);
                    if (placed.has()) d.chip = &placed;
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