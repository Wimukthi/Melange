// src/app/symbols.cpp - the part symbols: textbook shapes drawn to the exact pin offsets of
// schematic.h.  All drawing goes through ID2D1RenderTarget.
#include "symbols_internal.h"

#include <d2d1.h>
#include <d2d1helper.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

namespace ohm {

float symbolStrokeWidth(double zoom) {
    // Grows gently with the zoom, from 1.5 to 2.5.
    const double t = std::clamp((zoom - 4.0) / (80.0 - 4.0), 0.0, 1.0);
    return static_cast<float>(1.5 + t);
}

namespace {

using namespace symbols;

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
    c.fillTri(c.pt(0.6, 0), c.pt(-0.6, -0.7), c.pt(-0.6, 0.7), c.d.lit);
    if (c.d.lit != nullptr) c.strokeTri(c.pt(0.6, 0), c.pt(-0.6, -0.7), c.pt(-0.6, 0.7));
    c.line(0.6, -0.7, 0.6, 0.7);
    if (!c.d.led) return;
    for (const double x : {0.0, 0.45}) {   // the light leaving
        c.line(x, -0.62, x + 0.42, -1.12);
        c.arrowTip(x + 0.55, -1.27, 0.42, -0.5, 0.4);
    }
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

/// The leads of a two-port: + above, - below, left and right.
void ports(const Ctx& c, double x) {
    for (int side : {-1, 1})
        for (int y : {-1, 1}) c.line(3 * side, y, x * side, y);
}

/// T: a piece of cable.
void cable(const Ctx& c) {
    std::vector<std::pair<double, double>> left, right;
    for (int k = 0; k <= 24; ++k) {
        const double a = k * std::numbers::pi / 12;
        left.push_back({-2 + 0.4 * std::cos(a), 1.5 * std::sin(a)});
        if (k <= 12) right.push_back({2 + 0.4 * std::sin(a), -1.5 * std::cos(a)});
    }
    c.poly(left);
    c.poly(right);
    c.line(-2, -1.5, 2, -1.5);
    c.line(-2, 1.5, 2, 1.5);
    c.line(-3, -1, -2, -1);
    c.line(-3, 1, -2, 1);
    c.line(2.3, -1, 3, -1);
    c.line(2.3, 1, 3, 1);
}

/// Laplace: a box with a gain that falls with the frequency.
void transfer(const Ctx& c) {
    ports(c, 2);
    c.poly({{-2, -1.6}, {2, -1.6}, {2, 1.6}, {-2, 1.6}, {-2, -1.6}});
    c.poly({{-1.1, 0.8}, {1.1, 0.8}});
    c.poly({{-1.1, 0.8}, {-1.1, -0.9}});
    c.poly({{-1.1, -0.5}, {-0.1, -0.5}, {0.25, -0.35}, {0.95, 0.6}});
    c.sign(-1.6, -1, true);
    c.sign(1.6, -1, true);
}

/// K: the two bars of a transformer core; it has no pins, its label names the inductors.
void coupling(const Ctx& c) {
    c.line(-0.2, -1, -0.2, 1);
    c.line(0.2, -1, 0.2, 1);
}

/// The op-amp triangle.  Pin 1 (in+) is at (-3, 1), pin 2 (in-) at (-3, -1); the + and - signs
/// never rotate upside down.
/// An op-amp; `supply`: with the pins of its supply, above and below.
void opAmp(const Ctx& c, bool supply) {
    c.line(-3, -1, -1.7, -1);
    c.line(-3, 1, -1.7, 1);
    c.line(2.1, 0, 3, 0);
    c.strokeTri(c.pt(-1.7, -1.7), c.pt(-1.7, 1.7), c.pt(2.1, 0));
    c.sign(-1.2, -1, false);   // - at in-
    c.sign(-1.2, 1, true);     // + at in+
    if (!supply) return;
    c.line(0, -2, 0, -0.94);
    c.line(0, 0.94, 0, 2);
}

/// A chip with a drawing of its own: the leads to its pins, and the box or the triangle.
void chip(const Ctx& c, const ChipDrawing& d) {
    const ChipSize z = chipSize(d);
    const bool amp = d.shape == ChipDrawing::Shape::Amp;
    for (const PinSpot& s : d.pins) {
        const Pt p = chipPin(d, s);
        if (!amp) c.line(p.x, p.y, s.side == 'L' ? -z.w : s.side == 'R' ? z.w : p.x, s.side == 'T' ? -z.h : s.side == 'B' ? z.h : p.y);
        else if (s.side == 'L') c.line(-3, p.y, -1.7, p.y);
        else if (s.side == 'R') c.line(2.1, 0, 3, 0);
        else c.line(0, p.y, 0, p.y < 0 ? -0.94 : 0.94);
    }
    if (amp) {
        c.strokeTri(c.pt(-1.7, -1.7), c.pt(-1.7, 1.7), c.pt(2.1, 0));
        c.sign(-1.2, -1, false);
        c.sign(-1.2, 1, true);
        return;
    }
    c.line(-z.w, -z.h, z.w, -z.h);
    c.line(z.w, -z.h, z.w, z.h);
    c.line(z.w, z.h, -z.w, z.h);
    c.line(-z.w, z.h, -z.w, -z.h);
}

/// A subcircuit: a box with a lead to each pin, `left` of them (else (n+1)/2) on the left and the rest on the right
/// (pinPositions).
void subcircuitBox(const Ctx& c) {
    const int n = std::max(c.d.pins, 1), left = c.d.left >= 0 ? std::min(c.d.left, n) : (n + 1) / 2;
    const double h = std::max(std::max(left, n - left), 1);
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
    else if (t == "NMOS" || t == "NVDMOS") mos(c, false, false);
    else if (t == "PMOS" || t == "PVDMOS") mos(c, true, false);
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
    else if (t == "T") cable(c);
    else if (t == "Laplace") transfer(c);
    else if (t == "OpAmp") opAmp(c, false);
    else if (t == "Switch") swapSwitch(c);
    else if (t == "Gate") gate(c);
    else if (t == "Inverter") inverter(c);
    else if (t == "DFF") flipFlop(c, false);
    else if (t == "JKFF") flipFlop(c, true);
    else if (t == "Clock") clock(c);
    else if (t == "PWM") pwm(c);
    else if (t == "MCU") mcu(c);
    else if (t == "X" && c.d.chip != nullptr) chip(c, *c.d.chip);
    else if (t == "X" && c.d.variant == 1) opAmp(c, true);
    else if (t == "X") subcircuitBox(c);
}

}  // namespace ohm