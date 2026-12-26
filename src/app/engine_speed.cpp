// src/app/engine_speed.cpp - how fast the live simulation runs beside the clock on the wall: what was chosen, what it
// asks for, and what this computer reaches.
#include "engine_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace ohm {

namespace {
constexpr double kSteps[] = { 0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10, 20, 50, 100 };
constexpr double kMeasure = 0.5;   ///< the reached speed is averaged over that many seconds
}  // namespace

SimSpeed stepSpeed(SimSpeed s, int steps) {
    if (s.kind == SimSpeed::Kind::Max) return steps < 0 ? SimSpeed{} : s;
    for (; steps > 0; --steps) {
        const double* up = std::find_if(std::begin(kSteps), std::end(kSteps), [&](double f) { return f > s.factor * 1.001; });
        if (up != std::end(kSteps)) s.factor = *up;
    }
    for (; steps < 0; ++steps)
        for (int k = static_cast<int>(std::size(kSteps)) - 1; k >= 0; --k)
            if (kSteps[k] < s.factor * 0.999) {
                s.factor = kSteps[k];
                break;
            }
    return s;
}

std::string speedText(const SimSpeed& s) {
    if (s.kind == SimSpeed::Kind::Max) return "Fastest";
    char b[32];
    if (s.factor < 1 && std::fabs(1 / s.factor - std::round(1 / s.factor)) < 1e-6) std::snprintf(b, sizeof b, "1/%.0f", 1 / s.factor);
    else std::snprintf(b, sizeof b, "%.4g", s.factor);
    if (s.kind == SimSpeed::Kind::RealTime) return s.factor == 1 ? "Real time" : std::string("Real \xC3\x97 ") + b;
    return s.factor == 1 ? "Normal" : std::string("\xC3\x97 ") + b;
}

std::string speedWords(double rate) {
    if (!(rate > 0) || !std::isfinite(rate)) return "";
    if (rate > 0.95 && rate < 1.05) return "as fast as in reality";
    double n = rate < 1 ? 1 / rate : rate;
    const double unit = std::pow(10, std::floor(std::log10(n)) - 1);   // two digits are enough
    n = std::round(n / unit) * unit;
    char b[48];
    if (n >= 1e6) std::snprintf(b, sizeof b, "%.4g million", n / 1e6);
    else std::snprintf(b, sizeof b, "%.6g", n);
    return std::string(b) + (rate < 1 ? " times slower than in reality" : " times faster than in reality");
}

double Engine::Impl::wantedRate() const {
    if (speed.kind == SimSpeed::Kind::Max) return std::numeric_limits<double>::infinity();
    return speed.kind == SimSpeed::Kind::RealTime ? speed.factor : speed.factor * 5.0 * spDiv;   // a screen of 10 divisions in 2 s
}

double Engine::Impl::owedFor(double wall) const {
    const double rate = wantedRate();
    return std::isfinite(rate) ? wall * rate : 1e5 * dt;   // more than any computer does in a frame
}

void Engine::Impl::measureRate(double wall) {
    const double now = sim->time();
    if (rateFrom < 0 || now < rateFrom) {
        rateFrom = now;
        rateWall = 0;
        return;
    }
    rateWall += wall;
    if (rateWall < kMeasure) return;
    pace = (now - rateFrom) / rateWall;
    rateFrom = now;
    rateWall = 0;
}

void Engine::setSpeed(const SimSpeed& s) {
    const Hold hold(*this);
    p->speed = s;
    p->owed = 0;   // what the old speed still owed
    p->forgetRate();
}

SimSpeed Engine::speed() const {
    const Hold hold(*this);
    return p->speed;
}

double Engine::wantedRate() const {
    const Hold hold(*this);
    return p->wantedRate();
}

double Engine::reachedRate() const {
    const Hold hold(*this);
    return p->running && p->sim && p->err.empty() ? p->pace : 0.0;
}

bool Engine::heldBack() const {
    const Hold hold(*this);
    const double want = p->wantedRate();
    return p->running && p->pace > 0 && std::isfinite(want) && p->pace < 0.8 * want;
}

}  // namespace ohm
