// src/app/engine_measure.cpp - the scope's measurements: levels from the histogram, crossings with hysteresis, and
// each measurement from them; running statistics.
#include "engine_measure.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <limits>

namespace ohm {

namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

const std::vector<MeasureInfo> kInfos = {
    {"max", "Maximum", MeasureUnit::Value, false, "the highest value on the screen"},
    {"min", "Minimum", MeasureUnit::Value, false, "the lowest value on the screen"},
    {"pkpk", "Peak-to-peak", MeasureUnit::Value, false, "maximum minus minimum"},
    {"top", "Top", MeasureUnit::Value, false, "the flat top of a pulse (the most common high value); the maximum without one"},
    {"base", "Base", MeasureUnit::Value, false, "the flat bottom of a pulse (the most common low value); the minimum without one"},
    {"amp", "Amplitude", MeasureUnit::Value, false, "top minus base"},
    {"mean", "Mean", MeasureUnit::Value, false, "the average over the screen"},
    {"cmean", "Cycle mean", MeasureUnit::Value, false, "the average over whole cycles"},
    {"rms", "RMS", MeasureUnit::Value, false, "the root mean square over the screen, DC included"},
    {"crms", "Cycle RMS", MeasureUnit::Value, false, "the root mean square over whole cycles, DC included"},
    {"acrms", "AC RMS", MeasureUnit::Value, false, "the root mean square without the mean"},
    {"freq", "Frequency", MeasureUnit::Freq, false, "one over the period"},
    {"period", "Period", MeasureUnit::Time, false, "the average time between rising crossings of the middle"},
    {"pwidth", "+Width", MeasureUnit::Time, false, "from a rising to the next falling crossing of the middle"},
    {"nwidth", "-Width", MeasureUnit::Time, false, "from a falling to the next rising crossing of the middle"},
    {"duty", "+Duty", MeasureUnit::Percent, false, "+width over the period"},
    {"nduty", "-Duty", MeasureUnit::Percent, false, "-width over the period"},
    {"rise", "Rise time", MeasureUnit::Time, false, "from 10 % to 90 % of the way from base to top, averaged over the rising edges"},
    {"fall", "Fall time", MeasureUnit::Time, false, "from 90 % to 10 % of the way from base to top, averaged over the falling edges"},
    {"over", "Overshoot", MeasureUnit::Percent, false, "how far the maximum goes past the top, in % of the amplitude"},
    {"pre", "Preshoot", MeasureUnit::Percent, false, "how far the minimum goes below the base, in % of the amplitude"},
    {"edges", "Rising edges", MeasureUnit::Count, false, "how many rising crossings of the middle the screen shows"},
    {"delay", "Delay", MeasureUnit::Time, true, "from a rising edge of the first channel to the next rising edge of the second"},
    {"phase", "Phase", MeasureUnit::Degrees, true, "the delay as a part of the first channel's period, 0 to 360 degrees"},
};

double mid(const Curve::Point& p) { return 0.5 * (p.lo + p.hi); }

/// The time a straight line from (t0, v0) to (t1, v1) passes the level.
double cross(double t0, double v0, double t1, double v1, double level) {
    return v1 == v0 ? t0 : t0 + (level - v0) / (v1 - v0) * (t1 - t0);
}

struct Scan {
    Levels l;
    std::vector<size_t> rIdx, fIdx;   // the point after each crossing
};

Scan scan(const Curve& c, double perDiv) {
    Scan s;
    Levels& l = s.l;
    const std::vector<Curve::Point>& p = c.points;
    if (p.empty()) return s;
    l.min = p[0].lo;
    l.max = p[0].hi;
    for (const Curve::Point& q : p) {
        l.min = std::min(l.min, q.lo);
        l.max = std::max(l.max, q.hi);
    }
    l.top = l.max;
    l.base = l.min;
    const double span = l.max - l.min;
    if (span <= 0) return s;
    // The histogram of the values in 1000 bins: the fullest bin in the upper and lower 40 % with its two neighbours each
    // side (half a percent of the span) is the top or base, if those hold at least 8 % of the points - a pulse's flat
    // parts; else max and min (a sine spends less than 5 % of its time that close to its peak).
    constexpr int kBins = 1000;
    const auto binOf = [&](double v) { return std::clamp(static_cast<int>((v - l.min) / span * kBins), 0, kBins - 1); };
    std::vector<int> bins(kBins, 0);
    for (const Curve::Point& q : p) bins[static_cast<size_t>(binOf(mid(q)))]++;
    const double enough = 0.08 * static_cast<double>(p.size());
    const auto plateau = [&](int from, int to, double& level) {
        int best = from;
        for (int i = from; i < to; ++i)
            if (bins[static_cast<size_t>(i)] > bins[static_cast<size_t>(best)]) best = i;
        double sum = 0;
        int n = 0;
        for (const Curve::Point& q : p)
            if (std::abs(binOf(mid(q)) - best) <= 2) sum += mid(q), ++n;
        if (n >= enough) level = sum / n;
    };
    plateau(kBins * 6 / 10, kBins, l.top);
    plateau(0, kBins * 4 / 10, l.base);
    // The crossings of the middle; after one, the signal must go 10 % of the amplitude past the middle before the next
    // crossing in the same direction counts.
    const double m = 0.5 * (l.top + l.base), hyst = 0.1 * (l.top - l.base);
    bool low = mid(p[0]) < m - hyst, high = mid(p[0]) > m + hyst;
    for (size_t i = 1; i < p.size(); ++i) {
        const double v0 = mid(p[i - 1]), v1 = mid(p[i]);
        if (v0 < m && v1 >= m && low) {
            l.rising.push_back(cross(p[i - 1].x, v0, p[i].x, v1, m) * perDiv);
            s.rIdx.push_back(i);
            low = false;
        }
        if (v0 > m && v1 <= m && high) {
            l.falling.push_back(cross(p[i - 1].x, v0, p[i].x, v1, m) * perDiv);
            s.fIdx.push_back(i);
            high = false;
        }
        if (v1 < m - hyst) low = true;
        if (v1 > m + hyst) high = true;
    }
    return s;
}

/// The average time an edge takes from level `from` to level `to` (10 % and 90 %, either way round), each edge
/// searched out from its middle crossing at index i.
double edgeTime(const Curve& c, const std::vector<size_t>& idx, double from, double to, double perDiv) {
    const std::vector<Curve::Point>& p = c.points;
    const bool up = to > from;
    double sum = 0;
    int n = 0;
    for (const size_t i : idx) {
        size_t j = i - 1;   // back to `from`
        while (j > 0 && (up ? mid(p[j]) > from : mid(p[j]) < from)) --j;
        if (up ? mid(p[j]) > from : mid(p[j]) < from) continue;   // the edge starts before the screen
        size_t k = i;       // on to `to`
        while (k + 1 < p.size() && (up ? mid(p[k]) < to : mid(p[k]) > to)) ++k;
        if (up ? mid(p[k]) < to : mid(p[k]) > to) continue;       // it ends after the screen
        const double t0 = cross(p[j].x, mid(p[j]), p[j + 1].x, mid(p[j + 1]), from);
        const double t1 = k == 0 ? p[k].x : cross(p[k - 1].x, mid(p[k - 1]), p[k].x, mid(p[k]), to);
        sum += (t1 - t0) * perDiv;
        ++n;
    }
    return n > 0 ? sum / n : kNaN;
}

/// The average time from each crossing in `a` to the next in `b`.
double gap(const std::vector<double>& a, const std::vector<double>& b) {
    double sum = 0;
    int n = 0;
    for (const double t : a) {
        const auto it = std::upper_bound(b.begin(), b.end(), t);
        if (it == b.end()) break;
        sum += *it - t;
        ++n;
    }
    return n > 0 ? sum / n : kNaN;
}

double period(const Levels& l) {
    return l.rising.size() >= 2 ? (l.rising.back() - l.rising.front()) / static_cast<double>(l.rising.size() - 1) : kNaN;
}

}  // namespace

const std::vector<MeasureInfo>& measureInfos() { return kInfos; }

const MeasureInfo* measureInfo(const std::string& key) {
    for (const MeasureInfo& m : kInfos)
        if (key == m.key) return &m;
    return nullptr;
}

Levels levelsOf(const Curve& c, double perDiv) { return scan(c, perDiv).l; }

double measureValue(const std::string& key, const Curve& a, const Curve* b, double perDiv) {
    if (a.points.empty()) return kNaN;
    const Scan s = scan(a, perDiv);
    const Levels& l = s.l;
    const double amp = l.top - l.base;
    if (key == "max") return l.max;
    if (key == "min") return l.min;
    if (key == "pkpk") return l.max - l.min;
    if (key == "top") return l.top;
    if (key == "base") return l.base;
    if (key == "amp") return amp;
    if (key == "mean" || key == "rms" || key == "acrms" || key == "cmean" || key == "crms") {
        // Over the screen, or over the whole cycles from the first rising crossing to the last.
        const bool cycles = key == "cmean" || key == "crms";
        if (cycles && l.rising.size() < 2) return kNaN;
        const double from = cycles ? l.rising.front() / perDiv : -1, to = cycles ? l.rising.back() / perDiv : 11;
        double sum = 0, sq = 0;
        int n = 0;
        for (const Curve::Point& q : a.points)
            if (q.x >= from && q.x < to) {
                sum += mid(q);
                sq += mid(q) * mid(q);
                ++n;
            }
        if (n == 0) return kNaN;
        const double mean = sum / n, ms = sq / n;
        if (key == "mean" || key == "cmean") return mean;
        if (key == "acrms") return std::sqrt(std::max(0.0, ms - mean * mean));
        return std::sqrt(ms);
    }
    const double per = period(l);
    if (key == "period") return per;
    if (key == "freq") return per > 0 ? 1 / per : kNaN;
    if (key == "pwidth") return gap(l.rising, l.falling);
    if (key == "nwidth") return gap(l.falling, l.rising);
    if (key == "duty") return per > 0 ? 100 * gap(l.rising, l.falling) / per : kNaN;
    if (key == "nduty") return per > 0 ? 100 * gap(l.falling, l.rising) / per : kNaN;
    if (amp <= 0 && (key == "rise" || key == "fall" || key == "over" || key == "pre")) return kNaN;
    if (key == "rise") return edgeTime(a, s.rIdx, l.base + 0.1 * amp, l.base + 0.9 * amp, perDiv);
    if (key == "fall") return edgeTime(a, s.fIdx, l.base + 0.9 * amp, l.base + 0.1 * amp, perDiv);
    if (key == "over") return 100 * (l.max - l.top) / amp;
    if (key == "pre") return 100 * (l.base - l.min) / amp;
    if (key == "edges") return static_cast<double>(l.rising.size());
    if (key == "delay" || key == "phase") {
        if (b == nullptr || b->points.empty()) return kNaN;
        const Levels lb = scan(*b, perDiv).l;
        const double d = gap(l.rising, lb.rising);
        if (key == "delay") return d;
        return per > 0 && d == d ? 360 * std::fmod(d, per) / per : kNaN;
    }
    return kNaN;
}

double measureNow(const ScopeMeasure& m, const std::vector<Curve>& curves, double perDiv) {
    const Curve *ca = nullptr, *cb = nullptr;
    for (const Curve& c : curves) {
        if (c.probe == m.probe) ca = &c;
        if (c.probe == m.probe2) cb = &c;
    }
    return ca == nullptr ? kNaN : measureValue(m.kind, *ca, cb, perDiv);
}

std::vector<ScopeStats> sampleMeasures(Engine& g, const std::vector<ScopeMeasure>& m, int screens,
                                       const std::function<std::vector<Curve>(const std::vector<Curve>&)>& more) {
    std::vector<ScopeStats> out(m.size());
    for (int k = 0; k < screens && !m.empty(); ++k) {
        g.simulate(10 * g.secondsPerDiv());
        const std::vector<Curve> curves = more ? more(g.scope()) : g.scope();
        for (size_t i = 0; i < m.size(); ++i) out[i].add(measureNow(m[i], curves, g.secondsPerDiv()));
    }
    return out;
}

std::string measureText(double v, MeasureUnit u, const char* unit) {
    if (v != v) return "--";
    std::string t;
    switch (u) {
        case MeasureUnit::Value: t = formatValue(std::abs(v) < 1e-15 ? 0.0 : v, unit); break;
        case MeasureUnit::Time: t = formatValue(v, "s"); break;
        case MeasureUnit::Freq: t = formatValue(v, "Hz"); break;
        case MeasureUnit::Percent: {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%.3g %%", v);
            return buf;
        }
        case MeasureUnit::Degrees: {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%.4g\xC2\xB0", v);
            return buf;
        }
        case MeasureUnit::Count: return std::to_string(static_cast<long long>(std::llround(v)));
    }
    // formatValue writes "1.25us": a space before the unit, and µ.
    size_t k = 0;
    while (k < t.size() && (std::isdigit(static_cast<unsigned char>(t[k])) || t[k] == '.' || t[k] == '-' || t[k] == 'e' || t[k] == '+')) ++k;
    if (k > 0 && k < t.size()) t.insert(k, " ");
    if (const size_t u8 = t.find('u'); u8 != std::string::npos) t.replace(u8, 1, "\xC2\xB5");
    return t;
}

void ScopeStats::add(double v) {
    valid = v == v;
    if (!valid) return;
    last = v;
    ++n;
    if (n == 1) {
        mean = min = max = v;
        m2 = 0;
        return;
    }
    const double d = v - mean;
    mean += d / static_cast<double>(n);
    m2 += d * (v - mean);
    min = std::min(min, v);
    max = std::max(max, v);
}

double ScopeStats::sdev() const { return n > 1 ? std::sqrt(m2 / static_cast<double>(n - 1)) : 0.0; }

}  // namespace ohm
