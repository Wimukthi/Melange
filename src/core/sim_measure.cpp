// src/core/sim_measure.cpp - measure.h: reading a .meas line and measuring a result.  Values between two points of the
// result are linear interpolations, as in ngspice; integrals are trapezoids.
#include "measure.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include "sim_expr.h"
#include "sim_spice.h"

namespace ohm {
namespace {

[[noreturn]] void bad(const std::string& name, const std::string& why) { throw CircuitError(".meas " + name + ": " + why); }

double num(const std::string& name, const std::string& w) {
    double v = 0;
    if (!spiceNumber(w, v)) bad(name, w + " is not a number");
    return v;
}

/// "v(a)", "vdb(a,b)", "i(v1)": false when the word is not a signal.
bool readSignal(const std::string& w, MeasureSignal& s) {
    const size_t open = w.find('(');
    if (open == std::string::npos || w.back() != ')') return false;
    const std::string f = w.substr(0, open);
    using F = MeasureSignal::Fn;
    s = {};
    if (f == "v") s.fn = F::Plain;
    else if (f == "vdb") s.fn = F::Db;
    else if (f == "vm") s.fn = F::Mag;
    else if (f == "vp") s.fn = F::Phase;
    else if (f == "vr") s.fn = F::Real;
    else if (f == "vi") s.fn = F::Imag;
    else if (f == "i") s.current = true;
    else return false;
    const std::string in = w.substr(open + 1, w.size() - open - 2);
    const size_t comma = in.find(',');
    s.a = spiceTrim(in.substr(0, comma));
    if (comma != std::string::npos) s.b = spiceTrim(in.substr(comma + 1));
    return !s.a.empty() && !(s.current && comma != std::string::npos);
}

MeasureSignal signalWord(const std::string& name, const std::string& w) {
    MeasureSignal s;
    if (!readSignal(w, s)) bad(name, w + " is not a signal (v(node), v(node,node), i(part), vdb vm vp vr vi)");
    return s;
}

/// The key=value words of a condition or a range from words[k] on, until a word that is neither.
void options(const std::string& name, const std::vector<std::string>& words, size_t& k, MeasureEvent* e, Measure* range) {
    for (; k < words.size(); ++k) {
        const std::string& w = words[k];
        const size_t eq = w.find('=');
        if (eq == std::string::npos) return;
        const std::string key = w.substr(0, eq), v = w.substr(eq + 1);
        if (e != nullptr && (key == "rise" || key == "fall" || key == "cross")) {
            e->dir = key == "rise" ? MeasureEvent::Dir::Rise : key == "fall" ? MeasureEvent::Dir::Fall : MeasureEvent::Dir::Cross;
            if (v == "last") {
                e->last = true;
            } else {
                const double n = num(name, v);
                if (!(n >= 1) || n != std::floor(n)) bad(name, key + " must be a count from 1, or last");
                e->count = static_cast<int>(n);
            }
        } else if (e != nullptr && key == "val") {
            e->val = num(name, v);
        } else if (e != nullptr && key == "td") {
            e->td = num(name, v);
            e->hasTd = true;
        } else if (e != nullptr && key == "at") {
            e->at = true;
            e->atX = num(name, v);
        } else if (range != nullptr && key == "from") {
            range->hasFrom = true;
            range->from = num(name, v);
        } else if (range != nullptr && key == "to") {
            range->hasTo = true;
            range->to = num(name, v);
        } else if (range != nullptr && key == "td") {
            range->hasFrom = true;
            range->from = num(name, v);
        } else {
            return;   // a word of what comes next (TARG v(x)=1 has an '=' too)
        }
    }
}

/// A condition: "v(a)=0.5", "v(a)=v(b)", or "v(a)" with VAL= among the options, or AT=x.
MeasureEvent condition(const std::string& name, const std::vector<std::string>& words, size_t& k, bool atAllowed) {
    MeasureEvent e;
    if (k >= words.size()) bad(name, "a condition is missing");
    if (atAllowed && words[k].rfind("at=", 0) == 0) {
        options(name, words, k, &e, nullptr);
        return e;
    }
    const std::string& w = words[k];
    int depth = 0;
    size_t eq = std::string::npos;
    for (size_t p = 0; p < w.size(); ++p) {
        if (w[p] == '(') ++depth;
        if (w[p] == ')') --depth;
        if (w[p] == '=' && depth == 0) eq = p;
    }
    e.sig = signalWord(name, w.substr(0, eq));
    bool haveVal = false;
    if (eq != std::string::npos) {
        const std::string rhs = w.substr(eq + 1);
        if (readSignal(rhs, e.other)) e.vsSignal = true;
        else e.val = num(name, rhs);
        haveVal = true;
    }
    ++k;
    const size_t before = k;
    options(name, words, k, &e, nullptr);
    for (size_t j = before; j < k; ++j) haveVal = haveVal || words[j].rfind("val=", 0) == 0;
    if (!haveVal) bad(name, "the condition on " + w + " has no value (" + w + "=VALUE or VAL=VALUE)");
    if (e.at) bad(name, "AT= cannot follow a signal's condition");
    return e;
}

}  // namespace

Measure parseMeasure(Analysis::Type analysis, const std::string& name, const std::vector<std::string>& words, const std::string& text) {
    Measure m;
    m.analysis = analysis;
    m.name = name;
    m.text = text;
    if (words.empty()) bad(name, "what to measure is missing");
    const std::string& kind = words[0];
    size_t k = 1;
    using K = Measure::Kind;
    if (kind.rfind("param=", 0) == 0) {
        m.kind = K::Param;
        m.expr = spiceJoin(words, 0).substr(6);
        if (m.expr.size() >= 2 && (m.expr.front() == '\'' || m.expr.front() == '{')) m.expr = m.expr.substr(1, m.expr.size() - 2);
        return m;
    }
    if (kind == "find" || kind == "deriv" || kind == "derivative") {
        m.kind = kind == "find" ? K::Find : K::Deriv;
        if (k >= words.size()) bad(name, "the signal is missing");
        m.sig = signalWord(name, words[k++]);
        if (k < words.size() && words[k] == "when") {
            ++k;
            m.where = condition(name, words, k, false);
        } else if (k < words.size() && words[k].rfind("at=", 0) == 0) {
            options(name, words, k, &m.where, nullptr);
        } else {
            bad(name, kind + " needs AT=X or WHEN a condition");
        }
    } else if (kind == "when") {
        m.kind = K::When;
        m.where = condition(name, words, k, false);
    } else if (kind == "trig") {
        m.kind = K::TrigTarg;
        m.where = condition(name, words, k, true);
        if (k >= words.size() || words[k] != "targ") bad(name, "TRIG needs a TARG");
        ++k;
        m.targ = condition(name, words, k, true);
    } else {
        static const std::pair<const char*, K> kinds[] = { { "max", K::Max },   { "min", K::Min },     { "pp", K::Pp },
                                                           { "avg", K::Avg },   { "rms", K::Rms },     { "integ", K::Integ },
                                                           { "integral", K::Integ }, { "max_at", K::MaxAt }, { "min_at", K::MinAt } };
        bool found = false;
        for (const auto& [word, kd] : kinds)
            if (kind == word) {
                m.kind = kd;
                found = true;
            }
        if (!found) bad(name, kind + " is not a measurement (FIND WHEN DERIV TRIG MAX MIN PP AVG RMS INTEG MAX_AT MIN_AT PARAM)");
        if (k >= words.size()) bad(name, "the signal is missing");
        m.sig = signalWord(name, words[k++]);
        options(name, words, k, nullptr, &m);
        if (m.hasFrom && m.hasTo && m.to < m.from) bad(name, "TO is before FROM");
    }
    if (k < words.size()) bad(name, words[k] + " is not understood here");
    return m;
}

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

const Signal* findSignal(const Dataset& d, const std::string& name) {
    const std::string want = lower(name);
    for (const Signal& s : d.signals)
        if (lower(s.name) == want) return &s;
    return nullptr;
}

/// The values of a signal at every point of the result.
std::vector<double> values(const std::string& mname, const Dataset& d, const MeasureSignal& s) {
    const Signal* a = findSignal(d, (s.current ? "I(" : "V(") + s.a + ")");
    if (a == nullptr) bad(mname, (s.current ? "i(" : "v(") + s.a + ") is not in the result");
    const Signal* b = nullptr;
    if (!s.b.empty() && (b = findSignal(d, "V(" + s.b + ")")) == nullptr) bad(mname, "v(" + s.b + ") is not in the result");
    const bool ac = d.type == Analysis::Type::AC;
    using F = MeasureSignal::Fn;
    if (!ac && s.fn != F::Plain && s.fn != F::Real) bad(mname, "vdb vm vp vi measure AC results only");
    std::vector<double> out(d.x.size());
    for (size_t k = 0; k < out.size(); ++k) {
        double re = a->re[k], im = a->im.empty() ? 0.0 : a->im[k];
        if (b != nullptr) {
            re -= b->re[k];
            im -= b->im.empty() ? 0.0 : b->im[k];
        }
        const double mag = std::hypot(re, im);
        switch (ac ? s.fn : F::Real) {
            case F::Plain:
            case F::Mag: out[k] = mag; break;
            case F::Db: out[k] = 20 * std::log10(mag); break;
            case F::Phase: out[k] = std::atan2(im, re); break;   // radians, as ngspice
            case F::Real: out[k] = re; break;
            case F::Imag: out[k] = im; break;
        }
    }
    return out;
}

/// The value at x by linear interpolation; x must be inside the result.
double at(const std::string& mname, const std::vector<double>& xs, const std::vector<double>& v, double x) {
    if (xs.empty() || x < xs.front() - 1e-12 * std::fabs(xs.front()) || x > xs.back() + 1e-12 * std::fabs(xs.back()))
        bad(mname, "the point " + spiceFmt(x) + " is outside the result");
    const size_t k = static_cast<size_t>(std::upper_bound(xs.begin(), xs.end(), x) - xs.begin());
    if (k == 0) return v.front();
    if (k >= xs.size()) return v.back();
    const double f = (x - xs[k - 1]) / (xs[k] - xs[k - 1]);
    return v[k - 1] + f * (v[k] - v[k - 1]);
}

/// The x of an event.
double eventX(const std::string& mname, const Dataset& d, const MeasureEvent& e) {
    if (e.at) return e.atX;
    const std::vector<double> s = values(mname, d, e.sig);
    const std::vector<double> o = e.vsSignal ? values(mname, d, e.other) : std::vector<double>();
    // A value within 1e-9 of the signals' size from the level is on it: a start that the operating point puts on the
    // level, a hair below or above, is then no crossing, as in ngspice.
    double size = std::fabs(e.val);
    for (size_t k = 0; k < s.size(); ++k) size = std::max({ size, std::fabs(s[k]), e.vsSignal ? std::fabs(o[k]) : 0.0 });
    const double eps = 1e-9 * size;
    auto f = [&](size_t k) {
        const double v = s[k] - (e.vsSignal ? o[k] : e.val);
        return std::fabs(v) <= eps ? 0.0 : v;
    };
    int seen = 0;
    double found = 0;
    bool any = false;
    for (size_t k = 1; k < d.x.size(); ++k) {
        const double a = f(k - 1), b = f(k);
        const bool rise = a < 0 && b >= 0, fall = a > 0 && b <= 0;
        const bool hit = e.dir == MeasureEvent::Dir::Rise ? rise : e.dir == MeasureEvent::Dir::Fall ? fall : rise || fall;
        if (!hit) continue;
        const double x = d.x[k - 1] + (d.x[k] - d.x[k - 1]) * (a / (a - b));
        if (e.hasTd && x < e.td) continue;
        found = x;
        any = true;
        if (!e.last && ++seen == e.count) return x;
    }
    if (e.last && any) return found;
    const char* dir = e.dir == MeasureEvent::Dir::Rise ? "rise" : e.dir == MeasureEvent::Dir::Fall ? "fall" : "crossing";
    bad(mname, e.last ? std::string("there is no ") + dir : std::string("there is no ") + dir + " number " + std::to_string(e.count));
}

double derivative(const std::vector<double>& xs, const std::vector<double>& v, double x) {
    size_t k = static_cast<size_t>(std::lower_bound(xs.begin(), xs.end(), x) - xs.begin());
    k = std::clamp<size_t>(k, 1, xs.size() - 1);
    const double slope = (v[k] - v[k - 1]) / (xs[k] - xs[k - 1]);
    if (xs[k] == x && k + 1 < xs.size()) return 0.5 * (slope + (v[k + 1] - v[k]) / (xs[k + 1] - xs[k]));
    return slope;
}

double paramValue(const Measure& m, const std::vector<MeasureResult>& earlier) {
    std::string e;
    const std::string& t = m.expr;
    for (size_t p = 0; p < t.size();) {
        const bool start = std::isalpha(static_cast<unsigned char>(t[p])) || t[p] == '_';
        if (!start || (p > 0 && (std::isalnum(static_cast<unsigned char>(t[p - 1])) || t[p - 1] == '.'))) {
            e += t[p++];
            continue;
        }
        size_t q = p;
        while (q < t.size() && (std::isalnum(static_cast<unsigned char>(t[q])) || t[q] == '_')) ++q;
        const std::string w = t.substr(p, q - p);
        const MeasureResult* r = nullptr;
        for (const MeasureResult& x : earlier)
            if (x.name == w) r = &x;
        if (r != nullptr) {
            if (!r->error.empty()) bad(m.name, w + " has no value");
            e += "(" + spiceFmt(r->value) + ")";
        } else {
            e += w;
        }
        p = q;
    }
    const sim::Expression ex(e);
    if (!ex.vars().empty()) bad(m.name, "PARAM cannot read v() or i()");
    return ex.eval(nullptr, 0.0, nullptr);
}

}  // namespace

double measure(const Measure& m, const Dataset& d, const std::vector<MeasureResult>& earlier) {
    using K = Measure::Kind;
    if (m.kind == K::Param) return paramValue(m, earlier);
    if (d.x.size() < 2 && m.kind != K::Find) bad(m.name, "the result has fewer than two points");
    const std::vector<double>& xs = d.x;
    switch (m.kind) {
        case K::Find: return at(m.name, xs, values(m.name, d, m.sig), eventX(m.name, d, m.where));
        case K::When: return eventX(m.name, d, m.where);
        case K::Deriv: {
            const double x = eventX(m.name, d, m.where);
            at(m.name, xs, xs, x);   // inside the result
            return derivative(xs, values(m.name, d, m.sig), x);
        }
        case K::TrigTarg: return eventX(m.name, d, m.targ) - eventX(m.name, d, m.where);
        default: break;
    }
    const std::vector<double> v = values(m.name, d, m.sig);
    const double x0 = m.hasFrom ? m.from : xs.front(), x1 = m.hasTo ? m.to : xs.back();
    // the points of the range: its two ends (interpolated) and every point between them
    std::vector<double> px{ x0 }, pv{ at(m.name, xs, v, x0) };
    for (size_t k = 0; k < xs.size(); ++k)
        if (xs[k] > x0 && xs[k] < x1) {
            px.push_back(xs[k]);
            pv.push_back(v[k]);
        }
    if (x1 > x0) {
        px.push_back(x1);
        pv.push_back(at(m.name, xs, v, x1));
    }
    const auto [lo, hi] = std::minmax_element(pv.begin(), pv.end());
    double integ = 0, integ2 = 0;
    for (size_t k = 1; k < px.size(); ++k) {
        integ += 0.5 * (pv[k] + pv[k - 1]) * (px[k] - px[k - 1]);
        integ2 += 0.5 * (pv[k] * pv[k] + pv[k - 1] * pv[k - 1]) * (px[k] - px[k - 1]);
    }
    const double span = x1 - x0;
    switch (m.kind) {
        case K::Max: return *hi;
        case K::Min: return *lo;
        case K::Pp: return *hi - *lo;
        case K::MaxAt: return px[static_cast<size_t>(hi - pv.begin())];
        case K::MinAt: return px[static_cast<size_t>(lo - pv.begin())];
        case K::Integ: return integ;
        case K::Avg:
            if (!(span > 0)) bad(m.name, "the range is empty");
            return integ / span;
        case K::Rms:
            if (!(span > 0)) bad(m.name, "the range is empty");
            return std::sqrt(integ2 / span);
        default: return 0;
    }
}

std::vector<MeasureResult> measureAll(const std::vector<Measure>& ms, const Dataset& d) {
    std::vector<MeasureResult> out;
    for (const Measure& m : ms) {
        if (m.analysis != d.type) continue;
        MeasureResult r;
        r.name = m.name;
        try {
            r.value = measure(m, d, out);
        } catch (const CircuitError& e) {
            r.error = e.what();
        }
        out.push_back(r);
    }
    return out;
}

std::vector<std::string> measureSignals(const Measure& m) {
    std::vector<std::string> out;
    auto add = [&](const MeasureSignal& s) {
        if (s.a.empty()) return;
        out.push_back((s.current ? "I(" : "V(") + s.a + ")");
        if (!s.b.empty()) out.push_back("V(" + s.b + ")");
    };
    add(m.sig);
    for (const MeasureEvent* e : { &m.where, &m.targ }) {
        if (e->at) continue;
        add(e->sig);
        if (e->vsSignal) add(e->other);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

}  // namespace ohm
