// src/app/ai_goal_bench.h - ai_goal_measure.cpp's workbench: the live simulation (engine.h) without a window, with steps that suit
// its time base, until it is cancelled or its time for computing is over.
#pragma once
#include "ai_goal_check.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

namespace ohm {

/// The live simulation without a window.
class GoalBench {
public:
    static constexpr double kMostSteps = 200000;    ///< of one screen; a longer one gets longer steps
    GoalBench(const Schematic& s, const std::atomic<bool>* cancel, std::chrono::steady_clock::time_point end) : s_(s), own_(s.dt), fast_(fastest(s)), cancel_(cancel), end_(end) {}
    /// From t = 0 with this time base; dt: the longest step that will do, 0 for the drawing's.
    void start(double perDiv, double dt = 0) {
        s_.secondsPerDiv = perDiv;
        s_.dt = own_;
        const double screen = 10 * perDiv;
        if (screen / own_ > kMostSteps) s_.dt = std::max(own_, std::min(screen / kMostSteps, fast_ > 0 ? 0.02 / fast_ : 1e9));
        if (screen / own_ < 1000) s_.dt = screen / 2000;
        if (dt > 0) s_.dt = std::min(s_.dt, dt);
        g_.restart(s_);
        ScopeTrigger newest;
        newest.mode = ScopeTrigger::Mode::Roll;
        g_.setTrigger(newest);
        g_.setRunning(true);
        base(perDiv);
        late = false;
        slower = 0;
    }
    void base(double perDiv) {
        perDiv_ = perDiv;
        g_.setSecondsPerDiv(perDiv);
    }
    void run(double seconds) {
        for (double left = seconds; left > 0.5 * s_.dt && g_.error().empty(); left -= 2000 * s_.dt) {
            if (cancel_ != nullptr && *cancel_) throw Cancelled();
            if (std::chrono::steady_clock::now() > end_) {
                late = true;
                return;
            }
            g_.simulate(std::min(left, 2000 * s_.dt));
        }
    }
    Curve curve(const std::string& probe) const {
        for (Curve& c : g_.scope())
            if (c.probe == probe) return std::move(c);
        return {};
    }
    /// The lowest to the highest of all that is kept: twenty screens.
    double range(const std::string& probe) const {
        const ScopeCapture c = g_.capture();
        double lo = 1e300, hi = -1e300;
        for (size_t k = 0; k < c.probes.size() && k < c.data.size(); ++k)
            if (c.probes[k] == probe)
                for (const Curve::Point& p : c.data[k]) lo = std::min(lo, p.lo), hi = std::max(hi, p.hi);
        return hi > lo ? hi - lo : 0;
    }
    std::string error() const { return g_.error(); }
    double time() const { return g_.time(); }
    double perDiv() const { return perDiv_; }
    double dt() const { return s_.dt; }
    bool late = false;                          ///< the time for computing is over
    double slower = 0;                          ///< tune: the wave needs this time base, too long for steps this short

private:
    /// The fastest thing that a source of the circuit does, in Hz.
    static double fastest(const Schematic& s) {
        double f = 0;
        const auto look = [&](const std::vector<Part>& parts) {
            for (const Part& p : parts) {
                if (p.type != Part::Type::Component) continue;
                const TypeInfo* t = findType(p.comp.type);
                if (t == nullptr) continue;
                const bool source = p.comp.type == "V" || p.comp.type == "I";
                if (source) {
                    const int wave = static_cast<int>(p.comp.get("wave"));   // 1 to 3 repeat with freq, 4 is a pulse
                    if (wave >= 1 && wave <= 3) f = std::max(f, p.comp.get("freq"));
                    if (wave == 4 && p.comp.get("pw") > 0) f = std::max(f, 1 / p.comp.get("pw"));
                } else if (!t->digital.empty()) {
                    for (const ParamDef& d : t->params)
                        if (d.unit == "Hz") f = std::max(f, p.comp.get(d.name));
                }
            }
        };
        look(s.parts);
        for (const Sheet& q : s.sheets) look(q.parts);
        return f;
    }
    Schematic s_;
    Engine g_;
    double own_, fast_, perDiv_ = 0;
    const std::atomic<bool>* cancel_;
    std::chrono::steady_clock::time_point end_;
};

}  // namespace ohm
