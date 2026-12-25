// src/app/assist_try.cpp - assist.h: a fix done on a copy of the circuit, and whether it helps.
#include "assist.h"

#include <algorithm>
#include <chrono>
#include <cmath>

#include "ai_fix_lines.h"
#include "engine.h"

namespace ohm {

namespace {

/// What a circuit does for a moment: about eight divisions of its scope, or half a second of work.
struct Moment {
    std::string error;
    double high = -1e300, low = 1e300;
    double most() const { return std::max(std::abs(high), std::abs(low)); }
    bool steady() const { return high - low <= 0.05 * most() + 1e-12; }
};

Moment watch(const Schematic& s, const HintMeasure& m, const RunControl& control) {
    Moment out;
    Engine g;
    g.restart(s);
    g.setSecondsPerDiv(s.secondsPerDiv);
    g.setRunning(true);
    const auto began = std::chrono::steady_clock::now();
    for (int k = 0; k < 60 && g.error().empty(); ++k) {
        if (control.cancel != nullptr && *control.cancel) throw Cancelled();
        if (std::chrono::steady_clock::now() - began > std::chrono::milliseconds(500)) break;
        g.simulate(s.secondsPerDiv * 0.137);   // not a whole part of a period: every place of a wave is seen
        if (k < 20 || !m.there() || !g.error().empty()) continue;
        const double v = m.current ? g.current(m.part) : g.pinVoltage(m.part, m.pin);
        out.high = std::max(out.high, v);
        out.low = std::min(out.low, v);
    }
    out.error = g.error();
    if (out.high < out.low) out.high = out.low = 0;
    return out;
}

std::string value(double v, bool current) {
    if (std::abs(v) < (current ? 1e-12 : 1e-9)) v = 0;
    if (v != 0) {
        const double p = std::pow(10.0, std::floor(std::log10(std::abs(v))) - 1);   // two digits say enough
        v = std::round(v / p) * p;
    }
    return spaced(formatValue(v, current ? "A" : "V"));
}

std::string said(const Moment& m, bool current) {
    if (current) return (m.steady() ? "" : "up to ") + value(m.most(), true);
    return m.steady() ? value((m.high + m.low) / 2, false) : value(m.low, false) + " to " + value(m.high, false);
}

}  // namespace

AssistTrial assistDo(const Schematic& before, const Library& library, const std::vector<std::string>& lines) {
    AssistTrial t;
    std::string text;
    for (const std::string& l : lines) text += l + "\n";
    FixApplied made = fixApply(before, library, fixNames(before), fixLines(text));
    for (const FixLine& l : made.lines)
        if (!l.error.empty() && t.error.empty()) t.error = l.error;
    if (!made.any && t.error.empty()) t.error = "nothing would change";
    t.after = std::move(made.after);
    return t;
}

AssistTrial assistTry(const Schematic& before, const HintBook& book, const Library& library, const std::string& prefix, const HintFound& mark, size_t fix,
                      const RunControl& control) {
    AssistTrial t = assistDo(before, library, mark.fixes[fix].lines);
    if (!t.error.empty()) {
        t.says = "cannot be done here: " + t.error;
        return t;
    }
    const HintMeasure& m = mark.measure;
    const Moment was = watch(before, m, control), now = watch(t.after, m, control);
    if (!now.error.empty()) {
        t.says = "tested: the circuit then does not run: " + now.error;
        return t;
    }
    t.good = true;
    const std::vector<HintFound> then = findHints(book, library, t.after, prefix), first = findHints(book, library, before, prefix);
    for (const HintFound& f : then) {   // the trouble is still there, or another one is new
        if (f.mark.empty() || f.rule->level == HintLevel::Unfinished) continue;
        const bool old = std::any_of(first.begin(), first.end(), [&](const HintFound& q) { return q.rule == f.rule && q.on == f.on; });
        if ((f.rule == mark.rule && f.on == mark.on) || !old) t.good = false, t.says = "tested, but then: " + f.mark;
    }
    if (!t.good) return t;
    if (!was.error.empty()) t.says = "tested: the circuit runs now" + (m.there() ? ", " + m.label + " " + said(now, m.current) : "");
    else if (m.there()) t.says = "tested: " + m.label + " " + said(was, m.current) + " \xE2\x86\x92 " + said(now, m.current);
    else t.says = "tested: the circuit runs with it";
    return t;
}

}  // namespace ohm
