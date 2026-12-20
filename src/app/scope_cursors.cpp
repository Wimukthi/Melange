// src/app/scope_cursors.cpp - the scope cursors' readings and readout lines.  See scope_cursors.h.
#include "scope_cursors.h"

#include <cmath>

namespace ohm {

double valueAtDiv(const Curve& c, double xdiv) {
    if (c.points.empty()) return std::nan("");
    const auto mid = [](const Curve::Point& p) { return 0.5 * (p.lo + p.hi); };
    for (size_t i = 1; i < c.points.size(); ++i) {
        if (c.points[i].x >= xdiv) {
            const double span = c.points[i].x - c.points[i - 1].x;
            const double u = span > 0 ? (xdiv - c.points[i - 1].x) / span : 0.0;
            return mid(c.points[i - 1]) + u * (mid(c.points[i]) - mid(c.points[i - 1]));
        }
    }
    return mid(c.points.back());
}

void cursorTimeBase(const UiState& s, const Engine& g, double& perDiv, double& zeroDiv) {
    const ScopeTrigger& t = g.trigger();
    const bool roll = t.mode == ScopeTrigger::Mode::Roll;
    if (s.scopePaused && s.viewSpan > 0) {
        perDiv = s.viewSpan / 10;
        const double zero = roll ? s.memory.t0 + s.memory.span : s.memory.t0 + t.pos * s.memory.span;
        zeroDiv = (zero - s.viewT0) / perDiv;
        return;
    }
    perDiv = g.secondsPerDiv();
    zeroDiv = roll ? 10.0 : 10.0 * t.pos;
}

int cursorSource(const ScopeCursors& c, const std::vector<Curve>& curves, const std::vector<Channel>& chans) {
    int first = -1;
    for (size_t k = 0; k < curves.size() && k < chans.size(); ++k) {
        if (!chans[k].shown || curves[k].points.empty()) continue;
        if (curves[k].probe == c.source) return static_cast<int>(k);
        if (first < 0) first = static_cast<int>(k);
    }
    return first;
}

CursorReading cursorReading(const ScopeCursors& c, const std::vector<Curve>& curves, const std::vector<Channel>& chans,
                            const std::vector<TraceView>& views, double perDiv, double zeroDiv) {
    CursorReading r;
    r.t1 = (c.x1 - zeroDiv) * perDiv;
    r.t2 = (c.x2 - zeroDiv) * perDiv;
    for (size_t k = 0; k < curves.size() && k < chans.size(); ++k) {
        if (!chans[k].shown || curves[k].points.empty()) continue;
        CursorReading::Row row;
        row.probe = curves[k].probe;
        row.index = static_cast<int>(k);
        row.v1 = valueAtDiv(curves[k], c.x1);
        row.v2 = valueAtDiv(curves[k], c.x2);
        row.unit = unitOf(chans[k]);
        r.rows.push_back(row);
    }
    r.source = cursorSource(c, curves, chans);
    if (r.source >= 0 && static_cast<size_t>(r.source) < views.size()) {
        const TraceView& v = views[static_cast<size_t>(r.source)];
        r.y1 = v.value(c.y1);
        r.y2 = v.value(c.y2);
        r.yunit = unitOf(chans[static_cast<size_t>(r.source)]);
        r.yprobe = curves[static_cast<size_t>(r.source)].probe;
    }
    return r;
}

std::vector<std::pair<std::string, int>> cursorLines(const ScopeCursors& c, const CursorReading& r) {
    std::vector<std::pair<std::string, int>> out;
    const std::string delta = "\xCE\x94";   // Δ
    if (c.time) {
        const double dt = r.t2 - r.t1;
        out.emplace_back("X1 " + measureText(r.t1, MeasureUnit::Time, nullptr) + "    X2 " + measureText(r.t2, MeasureUnit::Time, nullptr), -1);
        out.emplace_back(delta + "X " + measureText(dt, MeasureUnit::Time, nullptr) + "    1/" + delta + "X " +
                             measureText(dt != 0 ? 1 / std::abs(dt) : std::nan(""), MeasureUnit::Freq, nullptr), -1);
        for (const CursorReading::Row& row : r.rows)
            out.emplace_back(row.probe + "  " + measureText(row.v1, MeasureUnit::Value, row.unit) + " \xE2\x86\x92 " +
                                 measureText(row.v2, MeasureUnit::Value, row.unit) + "    " + delta + " " +
                                 measureText(row.v2 - row.v1, MeasureUnit::Value, row.unit), row.index);
    }
    if (c.volts && r.source >= 0) {
        out.emplace_back("Y1 " + measureText(r.y1, MeasureUnit::Value, r.yunit) + "    Y2 " + measureText(r.y2, MeasureUnit::Value, r.yunit), r.source);
        out.emplace_back(delta + "Y " + measureText(r.y2 - r.y1, MeasureUnit::Value, r.yunit) + "    on " + r.yprobe, r.source);
    }
    return out;
}

}  // namespace ohm
