// src/app/symbols.cpp - the part symbols: textbook shapes drawn to the exact pin offsets of
// schematic.h.  All drawing goes through ID2D1RenderTarget.
#include "symbols.h"

#include <d2d1.h>
#include <d2d1helper.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace ohm {

float symbolStrokeWidth(double zoom) {
    // Grows gently with the zoom, from 1.5 to 2.5.
    const double t = std::clamp((zoom - 4.0) / (80.0 - 4.0), 0.0, 1.0);
    return static_cast<float>(1.5 + t);
}

namespace {

using Microsoft::WRL::ComPtr;

/// The drawing context: the transform from grid offsets to screen points and the primitives.
struct Ctx {
    ID2D1RenderTarget* rt;
    ID2D1Factory* fac;
    const SymbolSpec& d;
    ID2D1Brush* ink;

    /// The round-join stroke style for the stroked path geometries, created on first use, so that
    /// sharp corners do not grow miter spikes.
    mutable ComPtr<ID2D1StrokeStyle> roundStroke;

    ID2D1StrokeStyle* roundJoin() const {
        if (roundStroke) return roundStroke.Get();
        if (!fac) return nullptr;
        const D2D1_STROKE_STYLE_PROPERTIES sp = D2D1::StrokeStyleProperties(
            D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND, 10.0f,
            D2D1_DASH_STYLE_SOLID, 0.0f);
        if (FAILED(fac->CreateStrokeStyle(&sp, nullptr, 0, &roundStroke))) roundStroke.Reset();
        return roundStroke.Get();
    }

    /// A grid offset (relative to the part's centre) as a screen point, rotation applied.
    D2D1_POINT_2F pt(double gx, double gy) const {
        double x = gx, y = gy;
        const int k = ((d.rot % 4) + 4) % 4;
        for (int i = 0; i < k; ++i) {
            const double t = -y;
            y = x;
            x = t;
        }
        return {static_cast<float>(d.cx + x * d.scale), static_cast<float>(d.cy + y * d.scale)};
    }

    /// A grid offset as a screen point WITHOUT the rotation: what the waveform inside a source
    /// uses, so that it stays upright whatever the rotation.
    D2D1_POINT_2F upright(double gx, double gy) const {
        return {static_cast<float>(d.cx + gx * d.scale), static_cast<float>(d.cy + gy * d.scale)};
    }

    void line(double ax, double ay, double bx, double by) const {
        rt->DrawLine(pt(ax, ay), pt(bx, by), ink, d.width);
    }

    void poly(const std::vector<std::pair<double, double>>& pts) const {
        std::vector<D2D1_POINT_2F> sp;
        sp.reserve(pts.size());
        for (const auto& p : pts) sp.push_back(pt(p.first, p.second));
        for (size_t i = 0; i + 1 < sp.size(); ++i) rt->DrawLine(sp[i], sp[i + 1], ink, d.width);
    }

    void upoly(const std::vector<std::pair<double, double>>& pts) const {
        std::vector<D2D1_POINT_2F> sp;
        sp.reserve(pts.size());
        for (const auto& p : pts) sp.push_back(upright(p.first, p.second));
        for (size_t i = 0; i + 1 < sp.size(); ++i) rt->DrawLine(sp[i], sp[i + 1], ink, d.width);
    }

    /// A filled triangle through three screen points.
    void fillTri(const D2D1_POINT_2F& a, const D2D1_POINT_2F& b, const D2D1_POINT_2F& c) const {
        if (!fac) return;
        ComPtr<ID2D1PathGeometry> geo;
        if (FAILED(fac->CreatePathGeometry(&geo))) return;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(geo->Open(&sink))) return;
        sink->SetFillMode(D2D1_FILL_MODE_WINDING);
        sink->BeginFigure(a, D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLine(b);
        sink->AddLine(c);
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        sink->Close();
        rt->FillGeometry(geo.Get(), ink);
    }

    /// The outline of a closed triangle through three screen points.
    void strokeTri(const D2D1_POINT_2F& a, const D2D1_POINT_2F& b, const D2D1_POINT_2F& c) const {
        if (!fac) return;
        ComPtr<ID2D1PathGeometry> geo;
        if (FAILED(fac->CreatePathGeometry(&geo))) return;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(geo->Open(&sink))) return;
        sink->BeginFigure(a, D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLine(b);
        sink->AddLine(c);
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        sink->Close();
        rt->DrawGeometry(geo.Get(), ink, d.width, roundJoin());
    }

    /// A filled triangle with its tip at (tip) and its base L behind it, direction dir (grid units).
    void arrowTip(double tipX, double tipY, double dirX, double dirY, double len) const {
        const double n = std::sqrt(dirX * dirX + dirY * dirY);
        if (n <= 0) return;
        dirX /= n;
        dirY /= n;
        const double bx = tipX - dirX * len, by = tipY - dirY * len;
        const double px = -dirY * len * 0.45, py = dirX * len * 0.45;
        fillTri(pt(tipX, tipY), pt(bx + px, by + py), pt(bx - px, by - py));
    }

    void circle(double gx, double gy, double r) const {
        const D2D1_POINT_2F c = pt(gx, gy);
        rt->DrawEllipse(D2D1::Ellipse(c, static_cast<float>(r * d.scale), static_cast<float>(r * d.scale)),
                        ink, d.width);
    }

    void dot(double gx, double gy, double r) const {
        const D2D1_POINT_2F c = pt(gx, gy);
        rt->FillEllipse(D2D1::Ellipse(c, static_cast<float>(r * d.scale), static_cast<float>(r * d.scale)), ink);
    }

    /// A "+" or "-" glyph, upright on screen, centred at a grid position.
    void sign(double gx, double gy, bool plus) const {
        const D2D1_POINT_2F c = pt(gx, gy);
        const float a = static_cast<float>(0.3 * d.scale);
        rt->DrawLine({c.x - a, c.y}, {c.x + a, c.y}, ink, d.width);
        if (plus) rt->DrawLine({c.x, c.y - a}, {c.x, c.y + a}, ink, d.width);
    }
};

/// The leads of a two-terminal part, ending exactly at the pins.
void twoTerminalLeads(const Ctx& c) {
    c.line(-2, 0, -1, 0);
    c.line(1, 0, 2, 0);
}

void resistor(const Ctx& c) {
    twoTerminalLeads(c);
    c.poly({{-1, 0}, {-5.0 / 6, -0.5}, {-3.0 / 6, 0.5}, {-1.0 / 6, -0.5}, {1.0 / 6, 0.5}, {3.0 / 6, -0.5},
            {5.0 / 6, 0.5}, {1, 0}});
}

void capacitor(const Ctx& c) {
    c.line(-2, 0, -0.3, 0);
    c.line(0.3, 0, 2, 0);
    c.line(-0.3, -0.75, -0.3, 0.75);
    c.line(0.3, -0.75, 0.3, 0.75);
}

/// The coil: four arcs from -1 to 1, bulging up (towards negative y).
void coil(const Ctx& c) {
    c.line(-2, 0, -1, 0);
    c.line(1, 0, 2, 0);
    if (!c.fac) return;
    ComPtr<ID2D1PathGeometry> geo;
    if (FAILED(c.fac->CreatePathGeometry(&geo))) return;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(geo->Open(&sink))) return;
    sink->BeginFigure(c.pt(-1, 0), D2D1_FIGURE_BEGIN_FILLED);
    for (int i = 0; i < 4; ++i) {
        const double x1 = -1.0 + 0.5 * (i + 1);
        const D2D1_POINT_2F end = c.pt(x1, 0);
        const D2D1_ARC_SEGMENT arc = D2D1::ArcSegment(end, D2D1::SizeF(static_cast<float>(0.25 * c.d.scale),
                                                                       static_cast<float>(0.25 * c.d.scale)),
                                                      0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL);
        sink->AddArc(arc);
    }
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    sink->Close();
    c.rt->DrawGeometry(geo.Get(), c.ink, c.d.width, c.roundJoin());
}

/// A mini waveform inside a source circle, in grid units around the centre.  It is drawn upright
/// on screen whatever the rotation, one full period each.
void waveform(const Ctx& c, Wave::Type t) {
    const double x0 = -0.85, x1 = 0.85, a = 0.5;
    switch (t) {
        case Wave::Type::Sine: {
            std::vector<std::pair<double, double>> pts;
            for (int i = 0; i <= 24; ++i) {
                const double u = i / 24.0;
                pts.emplace_back(x0 + u * (x1 - x0), -a * std::sin(2.0 * 3.14159265358979 * u));
            }
            c.upoly(pts);
            break;
        }
        case Wave::Type::Square: {
            // One period: low, up, high, down, low.
            const double q = 0.25 * (x1 - x0);
            c.upoly({{x0, a}, {x0 + q, a}, {x0 + q, -a}, {x1 - q, -a}, {x1 - q, a}, {x1, a}});
            break;
        }
        case Wave::Type::Triangle:
            // One period, rising first.
            c.upoly({{x0, 0}, {x0 + 0.25 * (x1 - x0), -a}, {x0 + 0.75 * (x1 - x0), a}, {x1, 0}});
            break;
        case Wave::Type::Pulse: {
            // Low, a sloped rise, high, a sloped fall, low.
            const double q = (x1 - x0) / 8;
            c.upoly({{x0, a}, {x0 + 1.5 * q, a}, {x0 + 2.2 * q, -a}, {x0 + 4.8 * q, -a}, {x0 + 5.5 * q, a}, {x1, a}});
            break;
        }
        case Wave::Type::Pwl:
            // Straight pieces between points.
            c.upoly({{x0, a}, {x0 + 0.3 * (x1 - x0), -0.6 * a}, {x0 + 0.5 * (x1 - x0), -0.2 * a}, {x0 + 0.75 * (x1 - x0), -a}, {x1, 0.4 * a}});
            break;
        default:
            break;
    }
}

void voltageSource(const Ctx& c) {
    c.line(-2, 0, -1.25, 0);
    c.line(1.25, 0, 2, 0);
    c.circle(0, 0, 1.25);
    if (c.d.wave == Wave::Type::DC) {
        c.sign(-0.62, 0, true);   // + at the anode side (pin 0), upright on screen
        c.sign(0.62, 0, false);
    } else {
        waveform(c, c.d.wave);
    }
}

void currentSource(const Ctx& c) {
    c.line(-2, 0, -1.25, 0);
    c.line(1.25, 0, 2, 0);
    c.circle(0, 0, 1.25);
    // The arrow shows the current direction through the source: from pin 0 to pin 1.
    c.line(-0.7, 0, 0.45, 0);
    c.arrowTip(0.75, 0, 1, 0, 0.4);
}

void diode(const Ctx& c) {
    c.line(-2, 0, -0.6, 0);
    c.line(0.6, 0, 2, 0);
    c.fillTri(c.pt(0.6, 0), c.pt(-0.6, -0.7), c.pt(-0.6, 0.7));
    c.line(0.6, -0.7, 0.6, 0.7);
}

/// NPN, PNP: circle, base bar, collector and emitter with the arrow lying on the emitter line.
/// pnp: the arrow points towards the base.
void bipolar(const Ctx& c, bool pnp) {
    c.line(-2, 0, -0.6, 0);  // the base lead
    // The base bar, 1.6 times the normal width.
    c.rt->DrawLine(c.pt(-0.6, -1), c.pt(-0.6, 1), c.ink, c.d.width * 1.6f);
    c.poly({{-0.6, -0.4}, {1, -1.4}, {1, -2}});  // the collector
    c.poly({{-0.6, 0.4}, {1, 1.4}, {1, 2}});     // the emitter
    c.circle(0.2, 0, 1.6);
    if (pnp) c.arrowTip(-0.28, 0.6, -1.6, -1, 0.5);  // towards the base
    else c.arrowTip(0.68, 1.2, 1.6, 1, 0.5);         // away from the base
}

/// The MOSFETs: gate, channel, drain and source.  Three pins: the arrow on the source, towards the channel for an
/// NMOS and away from it for a PMOS.  With a bulk pin: the bulk lead runs from the channel to (2, 0) and carries
/// the arrow instead.
void mos(const Ctx& c, bool pmos, bool bulk) {
    c.line(-2, 0, -0.85, 0);           // the gate lead
    c.line(-0.85, -1.0, -0.85, 1.0);   // the gate bar
    c.line(-0.45, -1.1, -0.45, 1.1);   // the channel
    c.line(-0.45, -0.7, 1, -0.7);      // the drain
    c.line(1, -0.7, 1, -2);
    c.line(-0.45, 0.7, 1, 0.7);        // the source
    c.line(1, 0.7, 1, 2);
    if (bulk) {
        c.line(-0.45, 0, 2, 0);
        if (pmos) c.arrowTip(0.75, 0, 1, 0, 0.45);
        else c.arrowTip(0.0, 0, -1, 0, 0.45);
    } else if (pmos) {
        c.arrowTip(0.75, 0.7, 1, 0, 0.45);
    } else {
        c.arrowTip(0.0, 0.7, -1, 0, 0.45);
    }
}

/// The JFETs: gate lead with the arrow at the channel (into it for N, out of it for P), drain and source.
void jfet(const Ctx& c, bool p) {
    c.line(-2, 0, -0.45, 0);           // the gate lead, to the channel
    c.line(-0.45, -1.1, -0.45, 1.1);   // the channel
    c.line(-0.45, -0.7, 1, -0.7);      // the drain
    c.line(1, -0.7, 1, -2);
    c.line(-0.45, 0.7, 1, 0.7);        // the source
    c.line(1, 0.7, 1, 2);
    if (p) c.arrowTip(-1.5, 0, -1, 0, 0.45);
    else c.arrowTip(-0.5, 0, 1, 0, 0.45);
}

/// E G F H: a diamond between out+ (-2, 0) and out- (2, 0); a voltage output has + and -, a current output an arrow
/// from out+ to out-.  E and G also have the sensing pins in+ (-2, -2) and in- (2, -2), marked + and -.
void controlled(const Ctx& c, bool voltage, bool sensing) {
    c.line(-2, 0, -1, 0);
    c.line(1, 0, 2, 0);
    c.poly({{-1, 0}, {0, -1}, {1, 0}, {0, 1}, {-1, 0}});
    if (voltage) {
        c.sign(-0.45, 0, true);
        c.sign(0.45, 0, false);
    } else {
        c.line(-0.5, 0, 0.3, 0);
        c.arrowTip(0.55, 0, 1, 0, 0.4);
    }
    if (sensing) {
        c.line(-2, -2, -1.3, -2);
        c.line(1.3, -2, 2, -2);
        c.sign(-1.0, -2, true);
        c.sign(1.0, -2, false);
    }
}

/// B: the controlled-source diamond with a second one inside it; + and - for a voltage, an arrow for a current.
void behavioural(const Ctx& c, bool current) {
    controlled(c, !current, false);
    c.poly({{-0.7, 0}, {0, -0.7}, {0.7, 0}, {0, 0.7}, {-0.7, 0}});
}

/// K: the two bars of a transformer core; it has no pins, its label names the inductors.
void coupling(const Ctx& c) {
    c.line(-0.2, -1, -0.2, 1);
    c.line(0.2, -1, 0.2, 1);
}

/// The op-amp triangle.  Pin 1 (in+) is at (-3, 1), pin 2 (in-) at (-3, -1); the + and - signs
/// never rotate upside down.
void opAmp(const Ctx& c) {
    c.line(-3, -1, -1.7, -1);
    c.line(-3, 1, -1.7, 1);
    c.line(2.1, 0, 3, 0);
    c.strokeTri(c.pt(-1.7, -1.7), c.pt(-1.7, 1.7), c.pt(2.1, 0));
    c.sign(-1.2, -1, false);   // - at in-
    c.sign(-1.2, 1, true);     // + at in+
}

/// A subcircuit: a box with a lead to each pin, (n+1)/2 on the left and the rest on the right (pinPositions).
void subcircuitBox(const Ctx& c) {
    const int n = std::max(c.d.pins, 1), left = (n + 1) / 2;
    const double h = left;
    c.line(-2, -h, 2, -h);
    c.line(2, -h, 2, h);
    c.line(2, h, -2, h);
    c.line(-2, h, -2, -h);
    for (int k = 0; k < n; ++k) {
        const int side = k < left ? left : n - left, j = k < left ? k : k - left;
        const double y = 2 * j - (side - 1);
        if (k < left) c.line(-3, y, -2, y);
        else c.line(2, y, 3, y);
    }
    c.dot(-1.55, -h + 0.45, 0.12);   // the mark of pin 1's corner
}

void swapSwitch(const Ctx& c) {
    c.line(-2, 0, -1.1, 0);
    c.line(1.1, 0, 2, 0);
    c.dot(-1.1, 0, 0.17);
    c.dot(1.1, 0, 0.17);
    if (c.d.closed) c.line(-1.1, 0, 1.1, 0);
    else c.line(-1.1, 0, 0.95, -0.85);
}

void ground(const Ctx& c) {
    c.line(0, 0, 0, 0.7);
    c.line(-0.85, 0.7, 0.85, 0.7);
    c.line(-0.5, 1.05, 0.5, 1.05);
    c.line(-0.2, 1.4, 0.2, 1.4);
}

/// The probe: a small flag on a pole.  The canvas draws its name beside it, in the trace colour.
void probe(const Ctx& c) {
    c.dot(0, 0, 0.16);
    c.line(0, 0, 0, -1.1);
    c.fillTri(c.pt(0, -1.1), c.pt(0.95, -0.78), c.pt(0, -0.46));
}

}  // namespace

void drawSymbol(ID2D1RenderTarget& rt, const SymbolSpec& d) {
    if (!d.ink) return;
    ComPtr<ID2D1Factory> fac;
    rt.GetFactory(fac.GetAddressOf());
    const Ctx c{&rt, fac.Get(), d, d.ink};
    if (d.ground) {
        ground(c);
        return;
    }
    if (d.probe) {
        probe(c);
        return;
    }
    const std::string& t = d.type;  // the drawing is chosen by the type name
    if (t == "R") resistor(c);
    else if (t == "C") capacitor(c);
    else if (t == "L") coil(c);
    else if (t == "V") voltageSource(c);
    else if (t == "I") currentSource(c);
    else if (t == "D") diode(c);
    else if (t == "NPN") bipolar(c, false);
    else if (t == "PNP") bipolar(c, true);
    else if (t == "NMOS") mos(c, false, false);
    else if (t == "PMOS") mos(c, true, false);
    else if (t == "NMOS4") mos(c, false, true);
    else if (t == "PMOS4") mos(c, true, true);
    else if (t == "NJFET") jfet(c, false);
    else if (t == "PJFET") jfet(c, true);
    else if (t == "E") controlled(c, true, true);
    else if (t == "G") controlled(c, false, true);
    else if (t == "F") controlled(c, false, false);
    else if (t == "H") controlled(c, true, false);
    else if (t == "K") coupling(c);
    else if (t == "B") behavioural(c, d.current);
    else if (t == "OpAmp") opAmp(c);
    else if (t == "Switch") swapSwitch(c);
    else if (t == "X") subcircuitBox(c);
}

}  // namespace ohm