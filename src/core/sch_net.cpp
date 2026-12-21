// src/core/sch_net.cpp - pin geometry; sch_netlist.cpp has the netlist.
#include "sch_net.h"

#include <algorithm>
#include <vector>

namespace ohm {

namespace {

/// One quarter turn clockwise: an offset (dx, dy) becomes (-dy, dx).
Pt turn(Pt o) { return {-o.y, o.x}; }

Pt add(Pt a, Pt b) { return {a.x + b.x, a.y + b.y}; }

}  // namespace

std::vector<Pt> pinPositions(const Part& p) {
    if (p.type == Part::Type::Note) return {};
    if (p.type != Part::Type::Component) return {p.pos};  // Ground, Probe and Label have a single pin
    int rot = p.rot & 3;
    Pt o;
    auto turned = [&](Pt offset) {
        o = p.rot & 4 ? Pt{-offset.x, offset.y} : offset;
        for (int i = 0; i < rot; ++i) o = turn(o);
        return add(p.pos, o);
    };
    std::vector<Pt> pins;
    if (p.comp.type == "NPN" || p.comp.type == "PNP" || p.comp.type == "NMOS" || p.comp.type == "PMOS" ||
        p.comp.type == "NVDMOS" || p.comp.type == "PVDMOS" || p.comp.type == "NJFET" || p.comp.type == "PJFET")
        pins = {turned({1, -2}), turned({-2, 0}), turned({1, 2})};
    else if (p.comp.type == "NMOS4" || p.comp.type == "PMOS4")
        pins = {turned({1, -2}), turned({-2, 0}), turned({1, 2}), turned({2, 0})};
    else if (p.comp.type == "E" || p.comp.type == "G")
        pins = {turned({-2, 0}), turned({2, 0}), turned({-2, -2}), turned({2, -2})};
    else if (p.comp.type == "T")
        pins = {turned({-3, -1}), turned({-3, 1}), turned({3, -1}), turned({3, 1})};
    else if (p.comp.type == "Laplace")
        pins = {turned({3, -1}), turned({3, 1}), turned({-3, -1}), turned({-3, 1})};
    else if (p.comp.type == "K")
        pins = {};
    else if (p.comp.type == "OpAmp")
        pins = {turned({3, 0}), turned({-3, 1}), turned({-3, -1})};
    else if (p.comp.type == "Gate")
        pins = {turned({3, 0}), turned({-3, -1}), turned({-3, 1}), turned({-1, -2}), turned({-1, 2})};
    else if (p.comp.type == "Inverter")
        pins = {turned({2, 0}), turned({-2, 0}), turned({-1, -2}), turned({-1, 2})};
    else if (p.comp.type == "DFF")
        pins = {turned({3, -1}), turned({3, 1}), turned({-3, -1}), turned({-3, 1}), turned({0, -3}), turned({0, 3}), turned({1, -3}), turned({1, 3})};
    else if (p.comp.type == "JKFF")
        pins = {turned({3, -1}), turned({3, 1}), turned({-3, -1}), turned({-3, 0}), turned({-3, 1}), turned({0, -3}), turned({0, 3}), turned({1, -3}), turned({1, 3})};
    else if (p.comp.type == "Clock")
        pins = {turned({2, 0}), turned({0, -2}), turned({0, 2})};
    else if (p.comp.type == "PWM")
        pins = {turned({2, 0}), turned({-2, 0}), turned({0, -2}), turned({0, 2})};
    else if (p.comp.type == "MCU") {
        for (int k = 0; k < 4; ++k) pins.push_back(turned({4, 2 * k - 3}));
        for (int k = 0; k < 4; ++k) pins.push_back(turned({-4, 2 * k - 3}));
        pins.push_back(turned({2, -5}));
        pins.push_back(turned({2, 5}));
    }
    else if (p.comp.type == "X" && p.drawing.has())
        for (const PinSpot& s : p.drawing.pins) pins.push_back(turned(chipPin(p.drawing, s)));
    else if (isAmp(p.comp))
        pins = {turned({-3, 1}), turned({-3, -1}), turned({0, -2}), turned({0, 2}), turned({3, 0})};
    else if (p.comp.type == "X") {
        const int n = static_cast<int>(p.comp.nodes.size()), left = p.left >= 0 ? std::min(p.left, n) : (n + 1) / 2, x = isBlock(p) ? 5 : 3;
        for (int k = 0; k < n; ++k) {
            const int side = k < left ? left : n - left, j = k < left ? k : k - left;
            pins.push_back(turned({k < left ? -x : x, 2 * j - (side - 1)}));
        }
    }
    else
        pins = {turned({-2, 0}), turned({2, 0})};
    return pins;
}

}  // namespace ohm