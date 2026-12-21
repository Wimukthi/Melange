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

}  // namespace ohm
