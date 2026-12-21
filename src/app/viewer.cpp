// src/app/viewer.cpp - the waveform viewer's state and arithmetic (viewer.h).  No drawing, no window.
#include "viewer_spread.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace ohm {

namespace {

constexpr size_t kMaxTraces = 8;
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

double tf(double v, bool log) { return log ? (v > 0 ? std::log10(v) : -300.0) : v; }
double untf(double t, bool log) { return log ? std::pow(10.0, t) : t; }

}  // namespace

void visibleRange(const std::vector<double>& x, double lo, double hi, size_t& k0, size_t& k1) {
    k0 = 1;
    k1 = 0;
    if (x.empty()) return;
    size_t a = x.size(), b = 0;
    if (x.front() <= x.back()) {
        a = static_cast<size_t>(std::lower_bound(x.begin(), x.end(), lo) - x.begin());
        b = static_cast<size_t>(std::upper_bound(x.begin(), x.end(), hi) - x.begin());
    } else {
        for (size_t k = 0; k < x.size(); ++k)
            if (x[k] >= lo && x[k] <= hi) {
                a = std::min(a, k);
                b = k + 1;
            }
        if (b == 0) {   // between two points: the ones around
            for (size_t k = 0; k + 1 < x.size(); ++k)
                if (x[k] > hi && x[k + 1] < lo) a = k + 1, b = k + 1;
        }
    }
    k0 = a > 0 ? a - 1 : 0;
    k1 = std::min(b, x.size() - 1);
    if (b == 0 && a == x.size()) k0 = 1, k1 = 0;
}

std::string probeSignal(const Part& p) {
    if (p.type != Part::Type::Probe) return {};
    return p.comp.model.empty() ? "V(" + p.comp.id + ")" : "I(" + p.comp.model + ")";
}

namespace {

std::vector<std::string> defaultSignals(const Dataset& d, const Schematic& doc) {
    std::vector<std::string> out;
    for (const Part& p : doc.parts)
        if (const std::string n = probeSignal(p); !n.empty() && d.find(n) != nullptr && out.size() < 6 && std::find(out.begin(), out.end(), n) == out.end())
            out.push_back(n);
    if (!out.empty()) return out;
    for (const char* n : { "onoise", "inoise", "transfer_function" })
        if (d.find(n) != nullptr) out.push_back(n);
    if (!out.empty()) return out;
    for (const Signal& s : d.signals)
        if (s.name.rfind("V(", 0) == 0 && out.size() < 6) out.push_back(s.name);
    if (out.empty() && !d.signals.empty()) out.push_back(d.signals.front().name);
    return out;
}

/// A new range [t0, t1] of an axis in its own (log or linear) space, refused when it is too small to show.
bool sane(double t0, double t1) { return std::isfinite(t0) && std::isfinite(t1) && t1 - t0 > 1e-12 * (std::abs(t0) + std::abs(t1) + 1e-300); }

}  // namespace

float Axis::px(double v) const {
    const double t0 = tf(v0, log), t1 = tf(v1, log);
    return static_cast<float>(p0 + (tf(v, log) - t0) / (t1 - t0) * (p1 - p0));
}

double Axis::value(float p) const {
    const double t0 = tf(v0, log), t1 = tf(v1, log);
    return untf(t0 + (p - p0) / static_cast<double>(p1 - p0) * (t1 - t0), log);
}

const char* partName(YPart p) {
    switch (p) {
        case YPart::Db: return "dB";
        case YPart::Phase: return "phase";
        case YPart::Mag: return "mag";
        case YPart::Re: return "re";
        case YPart::Im: return "im";
        case YPart::Value: break;
    }
    return "";
}

std::string traceName(const std::string& signal, YPart p, bool complex) {
    if (!complex) return signal;
    return signal + " " + partName(p == YPart::Value ? YPart::Db : p);
}

std::string traceUnit(const Signal& s, YPart p) {
    if (s.im.empty()) return s.unit;
    switch (p) {
        case YPart::Phase: return "\xC2\xB0";
        case YPart::Mag:
        case YPart::Re:
        case YPart::Im: return s.unit;
        case YPart::Db:
        case YPart::Value: break;
    }
    return "dB";
}

double traceValue(const Signal& s, size_t k, YPart p) {
    if (k >= s.re.size()) return kNaN;
    if (s.im.empty()) return s.re[k];
    switch (p) {
        case YPart::Phase: return phaseDeg(s, k);
        case YPart::Mag: return std::hypot(s.re[k], s.im[k]);
        case YPart::Re: return s.re[k];
        case YPart::Im: return s.im[k];
        case YPart::Db:
        case YPart::Value: break;
    }
    return magnitudeDb(s, k);
}

std::vector<double> corners(const Dataset& d, const Signal& s) {
    const size_t n = std::min(d.x.size(), s.re.size());
    size_t top = n;
    std::vector<double> y(n), out;
    for (size_t k = 0; k < n; ++k) {
        y[k] = traceValue(s, k, YPart::Db);
        if (std::isfinite(y[k]) && (top == n || y[k] > y[top])) top = k;
    }
    if (top == n || s.im.empty()) return out;
    const double limit = y[top] - 3.0103;
    const auto cross = [&](size_t a, size_t b) {   // between two points, on a logarithmic frequency axis
        const double f = (limit - y[a]) / (y[b] - y[a]);
        out.push_back(d.x[a] > 0 && d.x[b] > 0 ? d.x[a] * std::pow(d.x[b] / d.x[a], f) : d.x[a] + f * (d.x[b] - d.x[a]));
    };
    for (size_t k = top; k > 0; --k)
        if (!(y[k - 1] >= limit)) {
            if (std::isfinite(y[k - 1])) cross(k - 1, k);
            break;
        }
    for (size_t k = top; k + 1 < n; ++k)
        if (!(y[k + 1] >= limit)) {
            if (std::isfinite(y[k + 1])) cross(k, k + 1);
            break;
        }
    return out;
}

double valueAt(const Dataset& d, const Signal& s, YPart p, double x, bool logX) {
    const size_t n = std::min(d.x.size(), s.re.size());
    if (n == 0) return kNaN;
    for (size_t k = 0; k + 1 < n; ++k) {
        const double a = d.x[k], b = d.x[k + 1];
        if ((x >= a && x <= b) || (x <= a && x >= b)) {
            if (a == b) return traceValue(s, k, p);
            const double f = (tf(x, logX) - tf(a, logX)) / (tf(b, logX) - tf(a, logX));
            return traceValue(s, k, p) + f * (traceValue(s, k + 1, p) - traceValue(s, k, p));
        }
    }
    return n == 1 && x == d.x[0] ? traceValue(s, 0, p) : kNaN;
}

bool logSpaced(const std::vector<double>& x) {
    if (x.size() < 3 || !(x.front() > 0) || !(x.back() > x.front())) return false;
    const double r = x[1] / x[0];
    if (!(r > 1)) return false;
    for (size_t k = 1; k + 1 < x.size(); ++k)
        if (!(x[k] > 0) || std::abs(x[k + 1] / x[k] - r) > 1e-6 * r) return false;
    return true;
}

std::vector<RunAt> runsOf(const Dataset& d) {
    std::vector<RunAt> out;
    for (size_t k = 0; k < d.steps.size() && !isSpread(d); ++k)
        if (d.steps[k].stepError.empty()) out.push_back({ &d.steps[k], static_cast<int>(k) });
    if (out.empty()) out.push_back({ &d, 0 });
    return out;
}

bool plotsRun(const SimRun* run) {
    if (run == nullptr || run->running || !run->error.empty() || run->data.x.empty() || run->data.signals.empty()) return false;
    return (run->type != Analysis::Type::OP && run->type != Analysis::Type::TF) || run->data.x.size() > 1;   // stepped: over the values
}

void syncViewer(Viewer& v, const SimRun* run, const Schematic& doc) {
    if (run == nullptr) {
        if (v.run != 0) v = {};
        return;
    }
    if (run->id == v.run) return;
    if (!plotsRun(run) && (run->running || !run->error.empty())) {
        v.run = -run->id;   // nothing to plot (yet): the setup stays for the run's result
        return;
    }
    std::vector<std::string> names;
    for (const Signal& s : run->data.signals) names.push_back(s.name);
    const bool complex = !run->data.signals.empty() && !run->data.signals.front().im.empty();
    if (!plotsRun(run)) {   // a table
        v = {};
        v.run = run->id;
        v.analysis = run->analysis;
        return;
    }
    bool keep = v.analysis == run->analysis && run->analysis >= 0 && !v.panes.empty() && v.complex == complex;
    for (const Pane& p : v.panes)
        for (const std::string& n : p.signals) keep = keep && run->data.find(n) != nullptr;
    v.run = run->id;
    v.names = std::move(names);
    if (keep) return;
    const Dataset& d = run->data;
    const bool cursors = v.cursors && v.analysis == run->analysis, probing = v.probing;
    v = Viewer{ v.run, run->analysis, std::move(v.names), complex };
    v.probing = probing;
    Pane p;
    p.signals = defaultSignals(d, doc);
    p.part = complex ? YPart::Db : YPart::Value;
    p.logY = d.find("onoise") != nullptr;   // noise densities span decades
    v.panes.push_back(p);
    if (complex) {
        p.part = YPart::Phase;
        v.panes.push_back(p);
    }
    const bool spectrum = !complex && !d.signals.empty() && d.xUnit == "Hz" && d.signals.front().unit.rfind("dB", 0) == 0;
    v.logX = logSpaced(d.x) || (spectrum && d.x.front() > 0);   // a spectrum's lines: in decades
    if (cursors) setCursors(v, d, true);
}

void fitViewer(Viewer& v) {
    v.autoX = true;
    for (Pane& p : v.panes) p.autoY = true;
}

void xRange(const Viewer& v, const Dataset& d, double& x0, double& x1) {
    if (!v.autoX) {
        x0 = v.x0;
        x1 = v.x1;
    } else if (d.x.empty()) {
        x0 = 0, x1 = 1;
    } else {
        x0 = std::min(d.x.front(), d.x.back());
        x1 = std::max(d.x.front(), d.x.back());
    }
    if (v.logX) {
        if (!(x0 > 0)) x0 = std::max(x1 * 1e-6, 1e-300);
        if (!(x1 > x0)) x1 = x0 * 10;
    } else if (!(x1 > x0)) {
        x0 -= 0.5, x1 = x0 + 1;
    }
}

void yRange(const Viewer& v, const Dataset& d, size_t pane, double& y0, double& y1) {
    if (pane >= v.panes.size()) {
        y0 = 0, y1 = 1;
        return;
    }
    const Pane& p = v.panes[pane];
    if (!p.autoY) {
        y0 = p.y0;
        y1 = p.y1;
        return;
    }
    double x0 = 0, x1 = 1;
    xRange(v, d, x0, x1);
    size_t k0 = 0, k1 = 0;
    visibleRange(d.x, x0, x1, k0, k1);
    double lo = 1e300, hi = -1e300;
    std::vector<const Signal*> shown;   // of every run of a stepped analysis
    for (const RunAt& run : runsOf(d))
        for (const std::string& n : p.signals)
            if (const Signal* s = run.data->find(n); s != nullptr && !hiddenTrace(v, n)) shown.push_back(s);
    if (isSpread(d))   // and of the builds: the edges of their band
        for (const std::string& n : p.signals)
            if (const SpreadBand* b = bandOf(d, n, p.part); b != nullptr && !hiddenTrace(v, n)) shown.push_back(&b->lo), shown.push_back(&b->hi);
    if (!d.samples.empty()) lo = 0;   // a histogram's bars stand on 0
    for (const Signal* s : shown) {
        for (size_t k = k0; k <= k1 && k < s->re.size(); ++k) {
            const double y = traceValue(*s, k, p.part);
            if (!std::isfinite(y) || (p.logY && !(y > 0))) continue;
            lo = std::min(lo, y);
            hi = std::max(hi, y);
        }
    }
    if (!(hi >= lo)) lo = p.logY ? 1e-3 : -1, hi = p.logY ? 1 : 1;
    if (v.complex && p.part == YPart::Db) lo = std::max(lo, hi - 240);   // below that is only rounding
    double t0 = tf(lo, p.logY), t1 = tf(hi, p.logY);
    if (t1 - t0 < 1e-9 * (std::abs(t0) + 1)) t0 -= p.logY ? 0.5 : std::max(1.0, std::abs(t0) * 0.1), t1 += p.logY ? 0.5 : std::max(1.0, std::abs(t1) * 0.1);
    const double pad = (t1 - t0) * 0.05;
    y0 = untf(t0 - pad, p.logY);
    y1 = untf(t1 + pad, p.logY);
}

ViewerGeom viewerGeom(const Viewer& v, const Rc& plot) {
    ViewerGeom g;
    float right = plot.x1 - 8;
    if (v.cursors && plot.w() > 520) {
        g.readout = { plot.x1 - 230, plot.y0 + 14, plot.x1, plot.y1 };
        right = g.readout.x0 - 10;
    }
    const float top = plot.y0 + (v.cursors ? 16.0f : 6.0f), bottom = plot.y1 - 18, gap = 10;
    const size_t n = std::max<size_t>(1, v.panes.size());
    const float h = (bottom - top - gap * static_cast<float>(n - 1)) / static_cast<float>(n);
    for (size_t i = 0; i < v.panes.size(); ++i) {
        const float y = top + static_cast<float>(i) * (h + gap);
        g.panes.push_back({ plot.x0 + 58, y, right, y + h });
    }
    return g;
}

int paneAt(const ViewerGeom& g, float x, float y) {
    for (size_t i = 0; i < g.panes.size(); ++i) {
        const Rc& r = g.panes[i];
        if (x >= r.x0 - 58 && x < r.x1 && y >= r.y0 - 5 && y < r.y1 + 5) return static_cast<int>(i);
    }
    return -1;
}

Axis xAxis(const Viewer& v, const Dataset& d, const Rc& pane) {
    Axis a;
    xRange(v, d, a.v0, a.v1);
    a.log = v.logX;
    a.p0 = pane.x0;
    a.p1 = pane.x1;
    return a;
}

Axis yAxis(const Viewer& v, const Dataset& d, size_t pane, const Rc& r) {
    Axis a;
    yRange(v, d, pane, a.v0, a.v1);
    a.log = pane < v.panes.size() && v.panes[pane].logY;
    a.p0 = r.y1;
    a.p1 = r.y0;
    return a;
}

void zoomX(Viewer& v, const Dataset& d, const Rc& pane, float at, double factor) {
    const Axis a = xAxis(v, d, pane);
    const double t = tf(a.value(at), a.log), t0 = tf(a.v0, a.log), t1 = tf(a.v1, a.log);
    const double n0 = t - (t - t0) * factor, n1 = t + (t1 - t) * factor;
    if (!sane(n0, n1)) return;
    v.autoX = false;
    v.x0 = untf(n0, a.log);
    v.x1 = untf(n1, a.log);
}

void zoomY(Viewer& v, const Dataset& d, size_t pane, const Rc& r, float at, double factor) {
    if (pane >= v.panes.size()) return;
    const Axis a = yAxis(v, d, pane, r);
    const double t = tf(a.value(at), a.log), t0 = tf(a.v0, a.log), t1 = tf(a.v1, a.log);
    const double n0 = t - (t - t0) * factor, n1 = t + (t1 - t) * factor;
    if (!sane(n0, n1)) return;
    Pane& p = v.panes[pane];
    p.autoY = false;
    p.y0 = untf(n0, a.log);
    p.y1 = untf(n1, a.log);
}

void zoomBox(Viewer& v, const Dataset& d, size_t pane, const Rc& r, float x0, float y0, float x1, float y1) {
    if (std::abs(x1 - x0) < 4 || pane >= v.panes.size()) return;
    const Axis ax = xAxis(v, d, r);
    const Axis ay = yAxis(v, d, pane, r);
    const double a = ax.value(std::min(x0, x1)), b = ax.value(std::max(x0, x1));
    if (!sane(tf(a, ax.log), tf(b, ax.log))) return;
    v.autoX = false;
    v.x0 = a;
    v.x1 = b;
    if (std::abs(y1 - y0) >= 6) {
        const double lo = ay.value(std::max(y0, y1)), hi = ay.value(std::min(y0, y1));
        if (sane(tf(lo, ay.log), tf(hi, ay.log))) {
            Pane& p = v.panes[pane];
            p.autoY = false;
            p.y0 = lo;
            p.y1 = hi;
        }
    }
}

void panView(Viewer& v, const Viewer& from, const Dataset& d, size_t pane, const Rc& r, float dx, float dy) {
    const Axis ax = xAxis(from, d, r);
    v.autoX = false;
    v.x0 = ax.value(ax.p0 - dx);
    v.x1 = ax.value(ax.p1 - dx);
    if (pane < v.panes.size() && pane < from.panes.size() && dy != 0) {
        const Axis ay = yAxis(from, d, pane, r);
        Pane& p = v.panes[pane];
        p.autoY = false;
        p.y0 = ay.value(ay.p0 - dy);
        p.y1 = ay.value(ay.p1 - dy);
    }
}

bool toggleTrace(Viewer& v, const std::string& signal) {
    if (v.panes.empty()) return false;
    std::erase(v.hidden, signal);
    v.active = std::clamp(v.active, 0, static_cast<int>(v.panes.size()) - 1);
    Pane& p = v.panes[static_cast<size_t>(v.active)];
    const auto it = std::find(p.signals.begin(), p.signals.end(), signal);
    if (it != p.signals.end()) {
        p.signals.erase(it);
        return true;
    }
    if (p.signals.size() >= kMaxTraces) return false;
    p.signals.push_back(signal);
    return true;
}

void setCursors(Viewer& v, const Dataset& d, bool on) {
    v.cursors = on;
    if (!on) return;
    double x0 = 0, x1 = 1;
    xRange(v, d, x0, x1);
    const double t0 = tf(x0, v.logX), t1 = tf(x1, v.logX);
    v.cursorA = untf(t0 + (t1 - t0) / 3, v.logX);
    v.cursorB = untf(t0 + (t1 - t0) * 2 / 3, v.logX);
}

std::string viewerCsv(const Viewer& v, const Dataset& d) {
    struct Col {
        const Signal* s;
        YPart part;
        std::string name;
    };
    std::vector<Col> cols;
    for (const Pane& p : v.panes)
        for (const std::string& n : p.signals) {
            const Signal* s = d.find(n);
            if (s == nullptr || hiddenTrace(v, n)) continue;
            const std::string name = traceName(n, p.part, !s->im.empty());
            bool seen = false;
            for (const Col& c : cols) seen = seen || c.name == name || c.name.rfind(name + " " + d.stepName + "=", 0) == 0;
            if (seen) continue;
            if (d.steps.empty() || isSpread(d)) cols.push_back({ s, p.part, name });
            for (const Dataset& one : d.steps) {
                char at[40];
                std::snprintf(at, sizeof at, "=%.6g", one.stepValue);
                if (const Signal* sig = one.find(n)) cols.push_back({ sig, p.part, name + " " + d.stepName + at });
            }
        }
    auto quoted = [](const std::string& t) {
        if (t.find_first_of(",\"") == std::string::npos) return t;
        std::string q = "\"";
        for (char c : t) q += c == '"' ? std::string("\"\"") : std::string(1, c);
        return q + "\"";
    };
    std::string out = quoted(d.xName.empty() ? std::string("x") : d.xName);
    if (!d.xUnit.empty()) out += " (" + d.xUnit + ")";
    for (const Col& c : cols) {
        const std::string u = traceUnit(*c.s, c.part);
        out += "," + quoted(c.name + (u.empty() || u == "\xC2\xB0" ? std::string() : " (" + u + ")") + (u == "\xC2\xB0" ? " (deg)" : ""));
    }
    out += "\n";
    double x0 = 0, x1 = 1;
    xRange(v, d, x0, x1);
    char buf[40];
    for (size_t k = 0; k < d.x.size(); ++k) {
        if (d.x[k] < x0 - 1e-12 * std::abs(x0) || d.x[k] > x1 + 1e-12 * std::abs(x1)) continue;
        std::snprintf(buf, sizeof buf, "%.9g", d.x[k]);
        out += buf;
        for (const Col& c : cols) {
            std::snprintf(buf, sizeof buf, ",%.9g", traceValue(*c.s, k, c.part));
            out += buf;
        }
        out += "\n";
    }
    return out;
}

}  // namespace ohm
