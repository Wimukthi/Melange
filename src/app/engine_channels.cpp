// src/app/engine_channels.cpp - the scope's channels: settings from the probe parts and the view of each curve.
#include "engine_channels.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace ohm {

namespace {

double param(const Part& p, const char* name, double def) {
    const auto it = p.comp.params.find(name);
    return it == p.comp.params.end() ? def : it->second;
}

/// The 1-2-5 step that shows a span in at most 7 divisions (the engine's rule): not finer than 1 uV (uA) a division
/// nor than a ten-thousandth of the level, so that a flat line stays flat instead of showing numerical noise.
double autoStep(double span, double level) {
    if (!(span > 0)) return 1;
    span = std::max({span, 7e-6, 1e-4 * level});
    const double e = std::pow(10.0, std::floor(std::log10(span / 7.0)));
    for (const double s : {1.0, 2.0, 5.0})
        if (span / (s * e) <= 7.0) return s * e;
    return 10.0 * e;
}

/// "500 mV", "2 V": the value with an SI prefix, as the scope writes it.
std::string volts(double v, const char* unit = "V") {
    std::string t = formatValue(v, unit);
    // formatValue writes "500mV"; the scope puts a space before the unit.
    size_t k = 0;
    while (k < t.size() && (std::isdigit(static_cast<unsigned char>(t[k])) || t[k] == '.' || t[k] == '-')) ++k;
    if (k > 0 && k < t.size()) t.insert(k, " ");
    if (t.find("u") != std::string::npos) t.replace(t.find("u"), 1, "\xC2\xB5");
    return t;
}

}  // namespace

Channel channelOf(const Part& probe) {
    Channel c;
    c.shown = param(probe, "show", 1) != 0;
    c.vdiv = std::max(0.0, param(probe, "vdiv", 0));
    c.pos = std::clamp(param(probe, "pos", 0), -8.0, 8.0);
    const int k = static_cast<int>(param(probe, "coupling", 0));
    c.coupling = k == 1 ? Coupling::AC : k == 2 ? Coupling::Ground : Coupling::DC;
    c.invert = param(probe, "invert", 0) != 0;
    c.of = probe.comp.model;
    return c;
}

const Part* findProbe(const Schematic& whole, const std::string& id) {
    const std::vector<Part>* parts = &whole.parts;
    std::string rest = id;
    for (size_t dot = rest.find('.'); dot != std::string::npos; dot = rest.find('.')) {
        const std::string block = rest.substr(0, dot);
        rest = rest.substr(dot + 1);
        const Sheet* sheet = nullptr;
        for (const Part& p : *parts)
            if (isBlock(p) && p.comp.id == block) sheet = findSheet(whole, p.comp.subckt);
        if (sheet == nullptr) return nullptr;
        parts = &sheet->parts;
    }
    for (const Part& p : *parts)
        if (p.type == Part::Type::Probe && p.comp.id == rest) return &p;
    return nullptr;
}

Channel channelFor(const Schematic& whole, const std::string& id) {
    const Part* p = findProbe(whole, id);
    return p == nullptr ? Channel{} : channelOf(*p);
}

double stepVdiv(double v, int up) {
    if (!(v > 0)) v = 1;
    const double e = std::pow(10.0, std::floor(std::log10(v) + 1e-9));
    const double m = v / e;
    static const double steps[] = {1, 2, 5, 10};
    double out = v;
    if (up > 0) {
        for (const double s : steps)
            if (s > m * (1 + 1e-9)) { out = s * e; break; }
    } else {
        out = 0.5 * e;   // below 1: the 5 of the decade under it
        for (int i = 2; i >= 0; --i)
            if (steps[i] < m * (1 - 1e-9)) { out = steps[i] * e; break; }
    }
    return std::clamp(out, 1e-9, 1e6);
}

TraceView traceView(const Curve& c, const Channel& ch) {
    TraceView v;
    v.pos = ch.pos;
    v.sign = ch.invert ? -1.0 : 1.0;
    v.flat = ch.coupling == Coupling::Ground;
    v.shift = ch.coupling == Coupling::AC ? c.m.mean : 0.0;
    double lo = v.shown(c.m.min), hi = v.shown(c.m.max);
    if (lo > hi) std::swap(lo, hi);
    v.automatic = ch.vdiv <= 0;
    if (v.automatic) {
        v.vpd = v.flat ? (c.voltsPerDiv > 0 ? c.voltsPerDiv : 1.0) : autoStep(hi - lo, std::max(std::abs(lo), std::abs(hi)));
        v.centre = v.flat || std::max(std::abs(lo), std::abs(hi)) <= 3.5 * v.vpd ? 0.0 : 0.5 * (lo + hi);
    } else {
        v.vpd = ch.vdiv;
        v.centre = 0;
    }
    return v;
}

Measurement shownMeasurement(const Curve& c, const TraceView& v) {
    Measurement m = c.m;
    m.min = v.shown(c.m.min);
    m.max = v.shown(c.m.max);
    if (m.min > m.max) std::swap(m.min, m.max);
    m.mean = v.shown(c.m.mean);
    if (v.flat) m.hasFreq = false;
    return m;
}

std::string vdivText(const TraceView& v, const char* unit) {
    return (v.automatic ? std::string("Auto ") : std::string()) + volts(v.vpd, unit) + "/div";
}

std::string couplingText(Coupling c) {
    return c == Coupling::AC ? "AC" : c == Coupling::Ground ? "GND" : "";
}

}  // namespace ohm
