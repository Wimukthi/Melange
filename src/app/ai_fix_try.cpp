// src/app/ai_fix_try.cpp - ai_fix_try.h: runs a circuit before and after a repair and compares.
#include "ai_fix_try.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>

#include "app_internal.h"
#include "../core/sch_analysis.h"

namespace ohm {

namespace {

/// A message without its numbers that stand alone ("at 1.2 ms"): names keep theirs ("R12").
std::string plain(const std::string& s) {
    std::string out;
    for (size_t k = 0; k < s.size(); ++k) {
        const bool digit = std::isdigit(static_cast<unsigned char>(s[k])) != 0;
        const char last = out.empty() ? ' ' : out.back();
        if (digit && (last == ' ' || last == '#' || last == '.' || last == '-')) {
            if (last != '#') out += '#';
        } else {
            out += s[k];
        }
    }
    return out;
}

bool sameReading(const AiReading& a, const AiReading& b) {
    const double size = std::max({ std::abs(a.m.max), std::abs(a.m.min), std::abs(b.m.max), std::abs(b.m.min), 1e-9 });
    return std::abs(a.m.max - b.m.max) < 0.01 * size && std::abs(a.m.min - b.m.min) < 0.01 * size && std::abs(a.m.mean - b.m.mean) < 0.01 * size;
}

}  // namespace

FixProblem fixErrorProblem(const std::string& error) { return { "error|" + plain(error), error }; }
FixProblem fixWarnProblem(const std::string& warning) { return { "warning|" + warning, warning }; }
FixProblem fixStressProblem(const PartStress& s) {
    return { "stress|" + s.id, s.id + (s.burnt ? " burnt out: " : " is over its rating: ") + stressText(s) + " (" + s.what + ")" };
}
FixProblem fixRunProblem(const std::string& title, const std::string& error) { return { "run|" + title, title + " failed: " + error }; }

bool FixReport::has(const std::string& key) const {
    return std::any_of(problems.begin(), problems.end(), [&](const FixProblem& p) { return p.key == key; });
}

FixReport fixRun(const Schematic& s, const std::vector<Analysis>& analyses, const RunControl& control) {
    FixReport out;
    const auto add = [&](FixProblem p) { if (!out.has(p.key)) out.problems.push_back(std::move(p)); };
    Engine g;
    g.restart(s);
    g.setTrigger(s.trigger);
    g.setSecondsPerDiv(s.secondsPerDiv);
    g.setRunning(true);
    const auto began = std::chrono::steady_clock::now();
    std::vector<PartStress> late;
    const int steps = s.real ? 400 : 250;   // tenths of a division; real parts need time to get warm
    for (int k = 0; k < steps && g.error().empty(); ++k) {
        if (control.cancel != nullptr && *control.cancel) throw Cancelled();
        if (std::chrono::steady_clock::now() - began > std::chrono::seconds(4)) break;
        g.simulate(s.secondsPerDiv / 10);
        for (const PartStress& e : g.takeStressEvents())
            if (e.burnt) late.push_back(e);
    }
    if (!g.error().empty()) add(fixErrorProblem(g.error()));
    for (const std::string& w : g.warnings()) add(fixWarnProblem(w));
    for (const PartStress& e : late) add(fixStressProblem(e));
    for (const PartStress& e : g.stress())   // at the end: a surge at the start is no problem
        if (e.burnt || e.ratio >= 1) add(fixStressProblem(e));
    out.runs = g.error().empty();
    if (out.runs)
        for (const Curve& c : g.scope()) {
            const auto of = g.netlist().probeParts.find(c.probe);
            out.readings.push_back({ c.probe, of == g.netlist().probeParts.end() ? "" : of->second, c.m });
        }
    for (const Analysis& a : analyses) {
        try {
            (void)runSchematic(s, a, { control.cancel, nullptr });
        } catch (const Cancelled&) {
            throw;
        } catch (const std::exception& e) {
            add(fixRunProblem(analysisSummary(a), e.what()));
        }
    }
    return out;
}

int FixTrial::score() const {
    if (!error.empty() || !made.any) return 1000;
    int s = now.runs ? 0 : 300;
    for (const std::string& k : wanted) s += now.has(k) ? 20 : 0;
    return s + 60 * static_cast<int>(fresh.size()) + static_cast<int>(still.size()) + (changed ? 0 : 50);
}

void fixTry(FixTrial& t, const RunControl& control) {
    t.made = fixApply(t.before, t.library, t.names, t.lines);
    t.was = fixRun(t.before, t.analyses, control);
    if (!t.made.any) return;
    t.now = fixRun(t.made.after, t.analyses, control);
    for (const FixProblem& p : t.was.problems) (t.now.has(p.key) ? t.still : t.gone).push_back(p);
    for (const FixProblem& p : t.now.problems)
        if (!t.was.has(p.key)) t.fresh.push_back(p);
    // A new probe alone changes nothing; without a probe that both have, a line that was done has to do.
    bool common = false, other = false;
    for (const AiReading& a : t.was.readings)
        for (const AiReading& b : t.now.readings)
            if (a.probe == b.probe) common = true, other = other || !sameReading(a, b);
    if (!common) other = std::any_of(t.made.lines.begin(), t.made.lines.end(), [](const FixLine& l) { return l.error.empty() && l.kind != FixLine::Kind::Probe; });
    t.changed = !t.gone.empty() || !t.fresh.empty() || other;
    t.cured = t.now.runs && t.changed && t.fresh.empty() && std::none_of(t.wanted.begin(), t.wanted.end(), [&](const std::string& k) { return t.now.has(k); });
}

}  // namespace ohm
