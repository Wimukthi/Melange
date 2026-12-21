// src/app/scope_math.cpp - the scope's math traces and FFT.  See scope_math.h.
#include "scope_math.h"

#include "formula.h"
#include "scope_cursors.h"

#include <algorithm>
#include <cmath>

namespace ohm {

namespace {

/// The curve a formula's v(name) or i(name) reads: a trace by its name, or for i( ) a current probe by its part; -1.
int formulaCurve(const sim::Expression::Var& v, const std::vector<Curve>& curves, const std::vector<Channel>& chans) {
    for (size_t k = 0; k < curves.size(); ++k)
        if (sameName(curves[k].probe, v.name)) return static_cast<int>(k);
    for (size_t k = 0; v.current && k < curves.size() && k < chans.size(); ++k)
        if (sameName(chans[k].of, v.name)) return static_cast<int>(k);
    return -1;
}

std::string unitAt(const std::vector<Channel>& chans, int k) {
    return static_cast<size_t>(k) < chans.size() ? std::string(unitOf(chans[static_cast<size_t>(k)])) : std::string("V");
}

/// A formula's points into out; false with chan.problem.
bool formulaCurveOf(const ScopeMath& m, const std::vector<Curve>& curves, const std::vector<Channel>& chans, double perDiv, Curve& out, Channel& chan) {
    std::vector<std::string> names;
    for (const Curve& c : curves) names.push_back(c.probe);
    try {
        const sim::Expression e(formulaText(m.expr, names));
        std::vector<const Curve*> in;
        std::vector<std::string> units;
        for (const sim::Expression::Var& v : e.vars()) {
            const int k = formulaCurve(v, curves, chans);
            if (k < 0) {
                chan.problem = "there is no trace " + v.name;
                return false;
            }
            in.push_back(&curves[static_cast<size_t>(k)]);
            units.push_back(unitAt(chans, k));
            if (in.back()->points.empty()) return false;
        }
        const std::vector<Curve::Point>& at = (in.empty() ? curves.front() : *in.front()).points;
        const size_t n = in.size();
        std::vector<double> mid(n), half(n), grad(n), first;
        std::vector<double> spread(at.size(), 0.0);
        std::vector<std::vector<double>> samples;
        bool linear = true;
        out.points.reserve(at.size());
        size_t used = 0;
        for (size_t i = 0; i < at.size(); ++i) {
            for (size_t j = 0; j < n; ++j) {
                const std::vector<Curve::Point>& p = in[j]->points;
                const bool same = i < p.size() && p[i].x == at[i].x;
                mid[j] = same ? 0.5 * (p[i].lo + p[i].hi) : valueAtDiv(*in[j], at[i].x);
                half[j] = same ? 0.5 * (p[i].hi - p[i].lo) : 0.0;
            }
            const double v = e.eval(mid.data(), at[i].x * perDiv, grad.data());
            if (!std::isfinite(v)) continue;
            if (first.empty()) first = grad;
            double s = 0;
            for (size_t j = 0; j < n; ++j) {
                linear = linear && std::abs(grad[j] - first[j]) <= 1e-9 * std::max(1.0, std::abs(first[j]));
                s += std::abs(grad[j]) * half[j];
            }
            if (i % (at.size() / 16 + 1) == 0) samples.push_back(mid);
            spread[used++] = s;
            out.points.push_back({at[i].x, v, v});
        }
        if (linear)   // sums keep the slices' extremes; elsewhere the inputs move together and the middles tell more
            for (size_t i = 0; i < out.points.size(); ++i) out.points[i].lo -= spread[i], out.points[i].hi += spread[i];
        chan.unit = formulaUnit(e, units, samples);
        return !out.points.empty();
    } catch (const CircuitError& e) {
        chan.problem = e.what();
        return false;
    }
}

}  // namespace

void mathInputs(const ScopeMath& m, const std::vector<Curve>& curves, int& a, int& b) {
    a = b = -1;
    for (size_t k = 0; k < curves.size(); ++k) {
        if (curves[k].probe == m.a) a = static_cast<int>(k);
        if (curves[k].probe == m.b) b = static_cast<int>(k);
    }
    if (curves.empty()) return;
    if (a < 0) a = 0;
    if (b < 0) b = curves.size() > 1 ? (a == 0 ? 1 : 0) : 0;
}

std::string mathLabel(const ScopeMath& m, const std::vector<std::string>& probes) {
    if (m.op == ScopeMath::Op::Off) return "";
    const auto pick = [&](const std::string& want, size_t fallback) {
        if (std::find(probes.begin(), probes.end(), want) != probes.end()) return want;
        return probes.empty() ? std::string("?") : probes[std::min(fallback, probes.size() - 1)];
    };
    const std::string a = pick(m.a, 0);
    std::string b = pick(m.b, a == (probes.empty() ? "" : probes[0]) ? 1 : 0);
    switch (m.op) {
        case ScopeMath::Op::Add: return a + " + " + b;
        case ScopeMath::Op::Sub: return a + " \xE2\x88\x92 " + b;
        case ScopeMath::Op::Mul: return a + " \xC3\x97 " + b;
        case ScopeMath::Op::Div: return a + " \xC3\xB7 " + b;
        case ScopeMath::Op::FFT: return "FFT of " + a;
        case ScopeMath::Op::Formula: return m.expr;
        case ScopeMath::Op::Off: break;
    }
    return "";
}

std::string mathUnit(ScopeMath::Op op, const std::string& ua, const std::string& ub) {
    switch (op) {
        case ScopeMath::Op::Add:
        case ScopeMath::Op::Sub: return ua == ub ? ua : std::string();
        case ScopeMath::Op::Mul:
            if (ua != ub) return "W";
            return ua == "A" ? "A\xC2\xB2" : "V\xC2\xB2";
        case ScopeMath::Op::Div:
            if (ua == ub) return "";
            return ua == "V" ? "\xCE\xA9" : "S";
        default: return ua;
    }
}

bool mathCurve(const ScopeMath& m, const std::vector<Curve>& curves, const std::vector<Channel>& chans, double perDiv,
               Curve& out, Channel& chan) {
    out = Curve{};
    out.probe = m.name;
    chan = Channel{};
    chan.math = true;
    chan.vdiv = m.vdiv;
    chan.pos = m.pos;
    chan.shown = m.shown;
    if (m.op == ScopeMath::Op::Off || m.op == ScopeMath::Op::FFT || curves.empty()) return false;
    if (m.op == ScopeMath::Op::Formula) {
        if (!formulaCurveOf(m, curves, chans, perDiv, out, chan)) return false;
        measureCurve(out, 0, perDiv);
        return true;
    }
    int ia = -1, ib = -1;
    mathInputs(m, curves, ia, ib);
    if (ia < 0 || curves[static_cast<size_t>(ia)].points.empty() || curves[static_cast<size_t>(ib)].points.empty()) return false;
    const Curve& a = curves[static_cast<size_t>(ia)];
    const Curve& b = curves[static_cast<size_t>(ib)];
    out.points.reserve(a.points.size());
    double bigB = 0;
    for (const Curve::Point& p : b.points) bigB = std::max({bigB, std::abs(p.lo), std::abs(p.hi)});
    for (size_t i = 0; i < a.points.size(); ++i) {
        const Curve::Point& p = a.points[i];
        // The same slices when both come from one capture; else b at a's time.
        const bool same = i < b.points.size() && b.points[i].x == p.x;
        const double bl = same ? b.points[i].lo : valueAtDiv(b, p.x), bh = same ? b.points[i].hi : bl;
        const double am = 0.5 * (p.lo + p.hi), bm = 0.5 * (bl + bh);
        Curve::Point q{p.x, 0, 0};
        switch (m.op) {
            case ScopeMath::Op::Add: q.lo = p.lo + bl, q.hi = p.hi + bh; break;
            case ScopeMath::Op::Sub: q.lo = p.lo - bh, q.hi = p.hi - bl; break;
            case ScopeMath::Op::Mul: q.lo = q.hi = am * bm; break;
            case ScopeMath::Op::Div:
                if (std::abs(bm) <= 1e-6 * bigB || bm == 0) continue;
                q.lo = q.hi = am / bm;
                break;
            default: break;
        }
        if (!std::isfinite(q.lo) || !std::isfinite(q.hi)) continue;
        out.points.push_back(q);
    }
    if (out.points.empty()) return false;
    measureCurve(out, 0, perDiv);
    chan.unit = mathUnit(m.op, unitAt(chans, ia), unitAt(chans, ib));
    return true;
}

bool scopeSpectrum(const ScopeMath& m, const std::vector<Curve>& curves, double perDiv, ScopeSpectrum& out) {
    out = ScopeSpectrum{};
    if (m.op != ScopeMath::Op::FFT || perDiv <= 0) return false;
    int ia = -1, ib = -1;
    mathInputs(m, curves, ia, ib);
    if (ia < 0 || curves[static_cast<size_t>(ia)].points.size() < 16) return false;
    const Curve& c = curves[static_cast<size_t>(ia)];
    std::vector<double> x, y;
    x.reserve(c.points.size());
    y.reserve(c.points.size());
    for (const Curve::Point& p : c.points) {
        const double t = p.x * perDiv;
        if (!x.empty() && t <= x.back()) continue;
        x.push_back(t);
        y.push_back(0.5 * (p.lo + p.hi));
    }
    if (x.size() < 16) return false;
    out.source = ia;
    out.s = spectrum(x, y, x.front(), x.back(), static_cast<Window>(std::clamp(m.window, 0, 5)));
    if (out.s.mag.size() < 3) return false;
    out.db.resize(out.s.mag.size());
    double best = -1e300;
    for (size_t i = 0; i < out.s.mag.size(); ++i) {
        const double rms = i == 0 ? std::abs(out.s.mag[i]) : out.s.mag[i] / std::sqrt(2.0);   // DC is its own RMS
        out.db[i] = rms > 1e-10 ? 20 * std::log10(rms) : -200.0;
        if (i > 0 && out.db[i] > best) best = out.db[i], out.peak = static_cast<int>(i);
    }
    out.top = std::ceil(std::max(best, -180.0) / 20.0) * 20.0;
    return true;
}

const ScopeMath* mathNamed(const UiState& s, const std::string& name) {
    for (const ScopeMath& m : s.maths)
        if (m.name == name) return &m;
    return nullptr;
}

Channel scopeChannel(const UiState& s, const Schematic& whole, const std::string& id) {
    const ScopeMath* m = mathNamed(s, id);
    if (m == nullptr) return channelFor(whole, id);
    Channel c;
    c.math = true;
    c.vdiv = m->vdiv;
    c.pos = m->pos;
    c.shown = m->shown;
    return c;
}

ScopeTraces scopeTraces(const UiState& s, const Schematic& whole, const std::vector<Curve>& probed, double perDiv) {
    ScopeTraces t;
    t.curves = probed;
    const auto add = [&](size_t k) {
        if (s.chanDrag == t.curves[k].probe) t.chans[k].pos = s.chanDragPos;
        t.views.push_back(traceView(t.curves[k], t.chans[k]));
    };
    for (size_t k = 0; k < probed.size(); ++k) {
        t.chans.push_back(channelFor(whole, probed[k].probe));
        add(k);
    }
    if (probed.empty()) return t;
    for (const ScopeMath& m : s.maths) {
        if (m.op == ScopeMath::Op::FFT || m.op == ScopeMath::Op::Off) continue;
        Curve c;
        Channel ch;
        if (!mathCurve(m, t.curves, t.chans, perDiv, c, ch)) c.points.clear();
        t.curves.push_back(std::move(c));
        t.chans.push_back(ch);
        add(t.curves.size() - 1);
    }
    return t;
}

double shownPerDiv(const UiState& s, const Engine& g) { return s.scopePaused && s.viewSpan > 0 ? s.viewSpan / 10 : g.secondsPerDiv(); }

std::vector<std::string> traceIds(const UiState& s, const std::vector<std::string>& probes) {
    std::vector<std::string> out = probes;
    for (const ScopeMath& m : s.maths)
        if (m.op != ScopeMath::Op::FFT && !probes.empty()) out.push_back(m.name);
    return out;
}

std::vector<std::string> mathSources(const UiState& s, const std::vector<std::string>& probes, const std::string& name) {
    const ScopeMath* m = mathNamed(s, name);
    std::vector<std::string> out = traceIds(s, probes);
    if (m != nullptr && m->op != ScopeMath::Op::FFT) out.resize(static_cast<size_t>(std::find(out.begin() + static_cast<std::ptrdiff_t>(std::min(probes.size(), out.size())), out.end(), name) - out.begin()));
    return out;
}

std::string formulaProblem(const std::string& typed, const std::vector<std::string>& names) {
    try {
        const sim::Expression e(formulaText(typed, names));
        for (const sim::Expression::Var& v : e.vars())
            if (std::none_of(names.begin(), names.end(), [&](const std::string& n) { return sameName(n, v.name); }) && !v.current) {
                std::string all;
                for (const std::string& n : names) all += (all.empty() ? "" : ", ") + n;
                return "There is no trace " + v.name + " here to use; there are " + all;
            }
    } catch (const CircuitError& e) {
        return e.what();
    }
    return {};
}

void xyInputs(const ScopeXY& xy, const std::vector<Curve>& curves, int& x, int& y) {
    ScopeMath m;
    m.a = xy.x;
    m.b = xy.y;
    mathInputs(m, curves, x, y);
}

std::vector<std::pair<double, double>> xyPoints(const Curve& x, const Curve& y) {
    std::vector<std::pair<double, double>> out;
    if (x.points.empty() || y.points.empty()) return out;
    out.reserve(x.points.size());
    for (size_t i = 0; i < x.points.size(); ++i) {
        const Curve::Point& p = x.points[i];
        const bool same = i < y.points.size() && y.points[i].x == p.x;
        out.emplace_back(0.5 * (p.lo + p.hi), same ? 0.5 * (y.points[i].lo + y.points[i].hi) : valueAtDiv(y, p.x));
    }
    return out;
}

void appendRefs(const std::vector<ScopeRef>& refs, double perDiv, size_t probed, std::vector<Curve>& curves,
                std::vector<Channel>& chans, std::vector<TraceView>& views) {
    for (const ScopeRef& r : refs) {
        Curve c = r.curve;
        c.probe = r.name;
        const double k = perDiv > 0 && r.perDiv > 0 ? r.perDiv / perDiv : 1.0;
        for (Curve::Point& p : c.points) p.x *= k;
        for (std::vector<Curve::Point>& g : c.ghosts) g.clear();
        Channel ch = r.chan;
        ch.ref = true;
        ch.refOf = r.colourOf;
        ch.shown = r.shown;
        TraceView v = r.view;
        for (size_t j = 0; j < probed && j < curves.size() && j < views.size(); ++j)
            if (curves[j].probe == r.probe) v = views[j];
        curves.push_back(std::move(c));
        chans.push_back(ch);
        views.push_back(v);
    }
}

std::string refLabel(const std::vector<ScopeRef>& refs, const std::string& name) {
    for (const ScopeRef& r : refs)
        if (r.name == name) return r.name + " (" + r.probe + ")";
    return name;
}

const char* windowName(int w) {
    static const char* names[] = {"Rectangular", "Hann", "Hamming", "Blackman", "Blackman-Harris", "Flat top"};
    return names[std::clamp(w, 0, 5)];
}

}  // namespace ohm
