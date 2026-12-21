// src/app/viewer_spread.cpp - bands, statistics and histograms of a run's builds (viewer_spread.h).
#include "viewer_spread.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>

namespace ohm {

struct SpreadBands {
    std::map<std::pair<std::string, int>, SpreadBand> bands;
    std::map<std::string, std::vector<SpreadFigure>> figures;
};

namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

SpreadBands& kept(const Dataset& d) {
    if (!d.bands) d.bands = std::make_shared<SpreadBands>();
    return *d.bands;
}

struct Figure { const char* name; std::string unit; double value; };

/// The figures of one run's signal.
std::vector<Figure> figuresIn(const Dataset& d, const Signal& s) {
    const size_t n = std::min(d.x.size(), s.re.size());
    if (n == 0) return {};
    if (n == 1) return { { "value", s.unit, s.re[0] } };
    if (!s.im.empty()) {
        size_t top = n;
        double best = 0;
        for (size_t k = 0; k < n; ++k)
            if (const double y = traceValue(s, k, YPart::Db); std::isfinite(y) && (top == n || y > best)) top = k, best = y;
        if (top == n) return {};
        std::vector<Figure> out{ { "highest gain", "dB", best } };
        for (const double f : corners(d, s)) out.push_back({ f < d.x[top] ? "\xE2\x88\x92" "3 dB, lower" : "\xE2\x88\x92" "3 dB, upper", d.xUnit, f });
        return out;
    }
    double lo = kNaN, hi = kNaN, sum = 0;
    size_t top = 0;
    for (size_t k = 0; k < n; ++k) {
        if (!(s.re[k] >= lo)) lo = std::isnan(lo) || s.re[k] < lo ? s.re[k] : lo;
        if (!(s.re[k] <= hi) && (std::isnan(hi) || s.re[k] > hi)) hi = s.re[k], top = k;
        if (k > 0) sum += (s.re[k] * s.re[k] + s.re[k - 1] * s.re[k - 1]) / 2 * (d.x[k] - d.x[k - 1]);
    }
    if (s.unit.rfind("dB", 0) == 0) return { { "strongest", s.unit, hi }, { "its frequency", d.xUnit, d.x[top] } };
    std::vector<Figure> out{ { "highest", s.unit, hi }, { "lowest", s.unit, lo } };
    if (d.xUnit == "s" && d.x[n - 1] > d.x[0]) out.push_back({ "rms", s.unit, std::sqrt(sum / (d.x[n - 1] - d.x[0])) });
    return out;
}

SpreadFigure* figureNamed(std::vector<SpreadFigure>& all, const std::string& name) {
    for (SpreadFigure& f : all)
        if (f.name == name) return &f;
    return nullptr;
}

void take(SpreadFigure& f, double v, int place) {
    if (!std::isfinite(v)) return;
    if (f.values.empty() || v < f.lo) f.lo = v, f.atLo = place;
    if (f.values.empty() || v > f.hi) f.hi = v, f.atHi = place;
    f.values.push_back(v);
}

void finish(std::vector<SpreadFigure>& all) {
    std::erase_if(all, [](const SpreadFigure& f) { return f.values.empty(); });
    for (SpreadFigure& f : all) {
        double sum = 0, sq = 0;
        for (const double v : f.values) sum += v;
        f.mean = sum / static_cast<double>(f.values.size());
        for (const double v : f.values) sq += (v - f.mean) * (v - f.mean);
        f.sigma = f.values.size() > 1 ? std::sqrt(sq / static_cast<double>(f.values.size() - 1)) : 0;
    }
}

std::vector<std::string> probeSignals(const Dataset& d, const Schematic& doc) {
    std::vector<std::string> out;
    for (const Part& p : doc.parts)
        if (const std::string n = probeSignal(p); !n.empty() && d.find(n) != nullptr && std::find(out.begin(), out.end(), n) == out.end()) out.push_back(n);
    return out;
}

}  // namespace

const SpreadBand* bandOf(const Dataset& d, const std::string& signal, YPart part) {
    const Signal* own = isSpread(d) ? d.find(signal) : nullptr;
    if (own == nullptr) return nullptr;
    if (part == YPart::Value && !own->im.empty()) part = YPart::Db;
    if (own->im.empty()) part = YPart::Value;
    SpreadBands& k = kept(d);
    const auto key = std::make_pair(signal, static_cast<int>(part));
    if (const auto it = k.bands.find(key); it != k.bands.end()) return &it->second;
    std::vector<const Signal*> all;
    for (const Dataset& one : d.steps)
        if (one.stepError.empty())
            if (const Signal* s = one.find(signal)) all.push_back(s);
    const size_t n = std::min(d.x.size(), own->re.size());
    SpreadBand b;
    for (Signal* s : { &b.lo, &b.hi, &b.lo90, &b.hi90 }) s->name = signal, s->unit = traceUnit(*own, part), s->re.assign(n, kNaN);
    const bool inner = d.spread == Dataset::Spread::Random && all.size() >= 20;
    std::vector<double> v;
    for (size_t i = 0; i < n; ++i) {
        v.clear();
        const double drawn = traceValue(*own, i, part);
        for (const Signal* s : all) {
            double y = traceValue(*s, i, part);
            if (part == YPart::Phase) {
                if (i >= s->re.size() || (s->re[i] == 0 && s->im[i] == 0)) continue;   // no signal: no phase
                y -= 360 * std::round((y - drawn) / 360);
            }
            if (std::isfinite(y)) v.push_back(y);
        }
        if (v.empty()) continue;
        const auto [lo, hi] = std::minmax_element(v.begin(), v.end());
        b.lo.re[i] = std::min(*lo, std::isfinite(drawn) ? drawn : *lo);   // the drawn circuit is a build too
        b.hi.re[i] = std::max(*hi, std::isfinite(drawn) ? drawn : *hi);
        if (!inner) continue;
        const auto five = static_cast<std::ptrdiff_t>(std::lround(0.05 * static_cast<double>(v.size() - 1)));
        std::nth_element(v.begin(), v.begin() + five, v.end());
        b.lo90.re[i] = v[static_cast<size_t>(five)];
        std::nth_element(v.begin(), v.end() - 1 - five, v.end());
        b.hi90.re[i] = v[v.size() - 1 - static_cast<size_t>(five)];
    }
    if (!inner) b.lo90.re.clear(), b.hi90.re.clear();
    return &k.bands.emplace(key, std::move(b)).first->second;
}

const std::vector<SpreadFigure>& figuresOf(const Dataset& d, const std::string& signal) {
    SpreadBands& k = kept(d);
    if (const auto it = k.figures.find(signal); it != k.figures.end()) return it->second;
    std::vector<SpreadFigure> out;
    const auto add = [&](const std::string& name, const std::string& unit, double v, int place) {   // place -1: as drawn
        SpreadFigure* f = figureNamed(out, name);
        if (f == nullptr) f = &out.emplace_back(SpreadFigure{ signal, name, unit, kNaN, {} });
        if (place < 0) f->drawn = v;
        else take(*f, v, place);
    };
    const auto of = [&](const Dataset& one, int place) {
        if (signal.empty())
            for (const auto& [name, v] : one.totals) add(name, name.find("impedance") != std::string::npos ? "Ohm" : "", v, place);
        else if (const Signal* s = one.find(signal))
            for (const Figure& f : figuresIn(one, *s)) add(f.name, f.unit, f.value, place);
    };
    of(d, -1);
    if (isSpread(d))
        for (size_t i = 0; i < d.steps.size(); ++i) of(d.steps[i], static_cast<int>(i));
    finish(out);
    return k.figures.emplace(signal, std::move(out)).first->second;
}

std::vector<SpreadFigure> histogramChoices(const Viewer& v, const Dataset& d, const Schematic& doc) {
    std::vector<SpreadFigure> out;
    if (d.spread != Dataset::Spread::Random) return out;
    const auto add = [&](const std::vector<SpreadFigure>& all) { out.insert(out.end(), all.begin(), all.end()); };
    std::vector<std::string> names;
    if (!viewerShown(v)) {
        names = probeSignals(d, doc);
        if (d.totals.size() <= 12) add(figuresOf(d, ""));   // a sensitivity has one for each value of each part
    }
    for (const Pane& p : v.panes)
        for (const std::string& n : p.signals)
            if (std::find(names.begin(), names.end(), n) == names.end()) names.push_back(n);
    for (const std::string& n : names) add(figuresOf(d, n));
    if (viewerShown(v) && v.cursors)
        for (const Pane& p : v.panes)
            for (const std::string& n : p.signals)
                for (const bool b : { false, true }) {
                    const Signal* own = d.find(n);
                    if (own == nullptr) continue;
                    const double x = b ? v.cursorB : v.cursorA;
                    std::vector<SpreadFigure> f(1);
                    f[0].signal = n;
                    f[0].name = std::string(own->im.empty() ? "" : std::string(partName(p.part == YPart::Value ? YPart::Db : p.part)) + " ") + (b ? "at cursor B" : "at cursor A");
                    f[0].unit = traceUnit(*own, p.part);
                    f[0].drawn = valueAt(d, *own, p.part, x, v.logX);
                    for (size_t i = 0; i < d.steps.size(); ++i)
                        if (const Signal* s = d.steps[i].find(n)) take(f[0], valueAt(d.steps[i], *s, p.part, x, v.logX), static_cast<int>(i));
                    finish(f);
                    add(f);
                }
    return out;
}

std::string figureTitle(const SpreadFigure& f) {
    if (f.signal.empty()) return f.name == "transfer_function" ? "Gain" : f.name == "input_impedance" ? "Input resistance" : f.name == "output_impedance" ? "Output resistance"
                                 : f.name == "onoise_total" ? "Output noise" : f.name == "inoise_total" ? "Input noise" : f.name;
    const bool probe = f.signal.rfind("V(P", 0) == 0 && f.signal.back() == ')';
    return (probe ? f.signal.substr(2, f.signal.size() - 3) : f.signal) + " " + f.name;
}

Dataset histogramOf(const SpreadFigure& f) {
    if (f.values.empty()) throw CircuitError("No build has this figure");
    Dataset d;
    d.type = Analysis::Type::DC;
    d.xName = figureTitle(f);
    d.xUnit = f.unit;
    d.samples = f.values;
    std::sort(d.samples.begin(), d.samples.end());
    if (std::isfinite(f.drawn)) d.totals = { { "drawn", f.drawn } };
    double lo = d.samples.front(), hi = d.samples.back();
    if (!(hi - lo > 1e-12 * (std::abs(lo) + std::abs(hi)))) {   // all the same
        const double half = lo == 0 ? 0.5 : std::abs(lo) * 1e-3;
        lo -= half, hi += half;
    }
    const double want = std::clamp(std::sqrt(static_cast<double>(d.samples.size())), 5.0, 30.0), raw = (hi - lo) / want;
    double step = std::pow(10.0, std::floor(std::log10(raw)));   // the 1-2-5 step nearest that many
    for (const double m : { 1.0, 2.0, 5.0, 10.0 })
        if (raw <= m * step * 1.3 || m == 10) {
            step *= m;
            break;
        }
    const double first = std::floor(lo / step + 1e-9);
    const size_t bins = static_cast<size_t>(std::max(1.0, std::floor(hi / step + 1e-9) - first + 1));
    std::vector<double> count(bins, 0.0);
    for (const double v : d.samples) ++count[std::min(bins - 1, static_cast<size_t>(std::max(0.0, std::floor(v / step + 1e-9) - first)))];
    Signal s{ "Builds", "", { 0 }, {} };
    d.x.push_back(first * step);
    for (size_t b = 0; b < bins; ++b) {   // the outline: up at each left edge, down at the right one
        d.x.push_back((first + static_cast<double>(b)) * step), s.re.push_back(count[b]);
        d.x.push_back((first + static_cast<double>(b) + 1) * step), s.re.push_back(count[b]);
    }
    d.x.push_back(d.x.back()), s.re.push_back(0);
    d.signals.push_back(std::move(s));
    return d;
}

void prepareSpread(const Dataset& d, const Schematic& doc) {
    if (!isSpread(d)) return;
    (void) figuresOf(d, "");
    for (const std::string& n : probeSignals(d, doc)) {
        (void) figuresOf(d, n);
        if (d.x.size() < 2) continue;
        (void) bandOf(d, n, YPart::Value);
        if (!d.find(n)->im.empty()) (void) bandOf(d, n, YPart::Phase);
    }
}

}  // namespace ohm
