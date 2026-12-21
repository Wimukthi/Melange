// src/app/panel_spread.cpp - what the properties panel says about the builds of a Monte Carlo or worst-case run, and about
// a histogram (overview.h).
#include "overview.h"
#include "render_internal.h"
#include "viewer_spread.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ohm {

namespace {

using Rows = std::vector<std::pair<std::string, std::string>>;

std::string plain(double v, const std::string& unit) { return narrow(num(v, unit.c_str())); }

bool isLevel(const std::string& unit) { return unit.rfind("dB", 0) == 0; }

std::string level(double db, const std::string& unit) {
    char b[48];
    std::snprintf(b, sizeof b, "%.2f %s", std::abs(db) < 0.005 ? 0.0 : db, unit.c_str());
    return b;
}

std::string figure(double v, const std::string& unit) { return isLevel(unit) ? level(v, unit) : plain(showV(v), unit); }

}  // namespace

/// Builds within the tolerances: under each probe's name each figure's range, with the mean and sigma of random builds, or
/// which way the parts went in the worst ones.
void factsOfBuilds(Rows& out, const std::string& name, const std::vector<SpreadFigure>& figures, const Dataset& d) {
    if (figures.empty()) return;
    out.emplace_back(name, "over the builds:");
    for (const SpreadFigure& f : figures) {
        out.emplace_back(" " + (f.signal.empty() ? figureTitle(f) : f.name), figure(f.lo, f.unit) + " to " + figure(f.hi, f.unit));
        if (d.spread == Dataset::Spread::Random) {
            out.emplace_back("", "mean " + figure(f.mean, f.unit) + ", \xCF\x83 " + (isLevel(f.unit) ? level(f.sigma, "dB") : plain(f.sigma, f.unit)));
            continue;
        }
        const std::string lo = d.steps[static_cast<size_t>(f.atLo)].stepNote, hi = d.steps[static_cast<size_t>(f.atHi)].stepNote;
        if (lo.size() < 32) out.emplace_back("  lowest", "with " + lo);   // more parts than that do not fit
        if (hi.size() < 32) out.emplace_back("  highest", "with " + hi);
    }
}

void factsOfHistogram(Rows& out, const Dataset& d) {
    double mean = 0, sq = 0;
    const size_t n = d.samples.size();
    for (const double v : d.samples) mean += v / static_cast<double>(n);
    for (const double v : d.samples) sq += (v - mean) * (v - mean);
    out = { { "Of", d.xName }, { "Builds", std::to_string(n) } };
    if (!d.totals.empty()) out.emplace_back("As drawn", figure(d.totals[0].second, d.xUnit));
    out.emplace_back("Mean", figure(mean, d.xUnit));
    out.emplace_back("\xCF\x83", figure(n > 1 ? std::sqrt(sq / static_cast<double>(n - 1)) : 0, d.xUnit));
    out.emplace_back("Lowest", figure(d.samples.front(), d.xUnit));
    out.emplace_back("Highest", figure(d.samples.back(), d.xUnit));
    out.emplace_back("90 % lie", figure(d.samples[static_cast<size_t>(std::lround(0.05 * static_cast<double>(n - 1)))], d.xUnit) + " to " +
                                        figure(d.samples[static_cast<size_t>(std::lround(0.95 * static_cast<double>(n - 1)))], d.xUnit));
}

}  // namespace ohm
