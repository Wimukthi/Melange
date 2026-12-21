// src/app/page_scope.cpp - the pages of the live scope (page.h): a trace, the time and the trigger; the others are in
// page_tools.cpp.  Each choice has a line that says what it is for.
#include "page_parts.h"

#include "scope_math.h"

#include "engine_channels.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ohm {

namespace {

/// "20us" with a space and the micro sign: the number, a space, its unit.
std::string spaced(const std::string& v) {
    const size_t k = v.find_first_not_of("0123456789.-+");
    if (k == std::string::npos || k == 0) return v;
    return v.substr(0, k) + " " + (v[k] == 'u' ? "\xC2\xB5" + v.substr(k + 1) : v.substr(k));
}

/// 0.5 as "0.5", not "500m".
std::string plain(double v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.6g", v);
    return b;
}

/// The scale a channel shows now: its own, or the automatic one in use.
double scaleNow(const UiState& s, const Engine& g, const Channel& ch, const std::string& id) {
    ScopeState st;
    const std::vector<Curve> live = s.scopePaused ? std::vector<Curve>{} : g.scope(&st);
    for (const Curve& c : s.scopePaused ? s.frozen : live)
        if (c.probe == id && !c.points.empty()) return traceView(c, ch).vpd;
    return ch.vdiv;
}

void channelPage(PageRows& p, const std::string& id, const UiState& s, const Editor& e, const Engine& g, bool values) {
    const Channel ch = channelFor(e.whole(), id);
    const std::string cmd = "ch:" + id + "|";
    p.text(ch.of.empty() ? "The voltage at the probe " + id + "." : "The current through " + ch.of + ".");
    scaleRows(p, id, ch, values && ch.vdiv <= 0 ? scaleNow(s, g, ch, id) : ch.vdiv);
    p.choices("Coupling: which part of it is shown",
              { choice("DC", cmd + "coupling|DC", ch.coupling == Coupling::DC, "All of the signal"),
                choice("AC", cmd + "coupling|AC", ch.coupling == Coupling::AC, "Only what changes: small ripple on a high voltage"),
                choice("Ground", cmd + "coupling|Ground", ch.coupling == Coupling::Ground, "A flat line where zero is") });
    p.text(ch.coupling == Coupling::DC ? "All of the signal, as it is." : ch.coupling == Coupling::AC ? "Only what changes: without its steady level, so small ripple shows."
                                                                                                     : "A flat line where zero is.");
    p.choices("Upside down", offOn(ch.invert, cmd + "invert|yes", cmd + "invert|no", "Turn the trace upside down"));
    p.heading("With this trace");
    const ScopeTrigger t = g.trigger();
    const bool held = t.source == id && t.mode != ScopeTrigger::Mode::Roll;
    p.act("Trigger on it", held ? "it keeps the picture still now" : "to keep the picture still", "page:trigger|" + id);
    p.act("Measure it", "its frequency, RMS, rise time ...", "page:src|" + id);
    p.act("Show its spectrum (FFT)", "which frequencies are in it", "page:fft|" + id);
    p.act("Combine it with another", "add, subtract, multiply, divide", "page:math|" + id);
    p.act("Keep a copy of it", "to compare with after a change", "page:keep|" + id, s.refs.size() < kMaxRefs);
    p.act("Read values on it", "two level lines to drag", "page:levels|" + id);
    p.act(ch.shown ? "Hide it" : "Show it again", "the dot in its box does the same", cmd + "show|" + (ch.shown ? "no" : "yes"));
    p.act("Find its probe in the circuit", "to move, rename or delete it", cmd + "select|");
}

void timePage(PageRows& p, const UiState& s, const Engine& g) {
    const bool zoomed = s.scopePaused && s.viewSpan > 0;
    p.text("How much time the screen shows, from left to right: ten squares.");
    const double per = zoomed ? s.viewSpan / 10 : g.secondsPerDiv();
    p.stepper("Time: how long one square lasts", spaced(formatValue(per, "s")) + "/div", "time", "page:time|-1", "page:time|1",
              "Click to type it, or turn the wheel over the screen");
    p.text("The whole screen: " + spaced(formatValue(per * 10, "s")) + ".");
    p.act("Auto set", "finds the signal and a time that suits", "page:auto");
    p.act(s.scopePaused ? "Go on" : "Freeze the picture", s.scopePaused ? "back to the live picture" : "then zoom in and drag to look back", "page:pause");
    p.act("Keep the picture still", "the trigger's settings", "page:open|trig");
}

void triggerPage(PageRows& p, const UiState& s, const Editor& e, const Engine& g, bool values) {
    const ScopeTrigger t = g.trigger();
    const Ids ids = e.probeIds();
    p.text("A repeating signal stands still when every screen starts at the same point of it: where it crosses the level below.");
    if (ids.empty()) return p.text("Add a trace first: + Add under the screen.");
    using M = ScopeTrigger::Mode;
    using S = ScopeTrigger::Slope;
    const std::string src = has(ids, t.source) ? t.source : ids.front();
    p.choices("When to draw a screen",
              { choice("Auto", "trig:mode|0", t.mode == M::Auto, "At each crossing, and also without one"), choice("Normal", "trig:mode|1", t.mode == M::Normal, "Only at a crossing"),
                choice("Once", "trig:mode|2", t.mode == M::Single, "At the next crossing, then stop"), choice("Roll", "trig:mode|3", t.mode == M::Roll, "No trigger: the newest at the right edge") });
    p.text(t.mode == M::Auto     ? "At each crossing; when none comes the picture runs on. Best for most signals."
           : t.mode == M::Normal ? "Only at a crossing; until the next one the last screen stays. For events that come now and then."
           : t.mode == M::Single ? (s.singleArmed ? "Waiting for the next crossing; then the picture freezes." : "One screen, then it freezes. Press Single above for another.")
                                 : "No trigger: the picture moves to the left, the newest at the right edge. For slow signals.");
    if (t.mode == M::Roll) return;
    std::vector<PageChoice> c;
    for (const std::string& id : ids) c.push_back(choice(id, "trig:source|" + id, id == src, "Watch " + id));
    p.choices("Trace to watch", c);
    p.choices("Which crossing", { choice("\xE2\x86\x91 Rising", "trig:slope|0", t.slope == S::Rising, "On its way up"), choice("\xE2\x86\x93 Falling", "trig:slope|1", t.slope == S::Falling, "On its way down"),
                                  choice("\xE2\x86\x95 Both", "trig:slope|2", t.slope == S::Either, "Up or down") });
    const std::string unit = unitOf(channelFor(e.whole(), src));
    double level = t.level;
    if (t.autoLevel && values) {
        ScopeState st;
        (void)g.scope(&st);
        level = std::round(st.level * 1000) / 1000;
    }
    const PageChoice middle = choice("Auto", "trig:level|auto", t.autoLevel, "In the middle of the signal, wherever that is");
    p.stepper("Level it has to cross", t.autoLevel && !values ? "Auto" : spaced(formatValue(level, unit)), "level", "page:level|-1", "page:level|1",
              "Click to type it, or drag the triangle at the right of the screen", &middle);
    const auto at = [&](double v) { return "trig:pos|" + plain(std::clamp(t.pos + v, 0.0, 1.0)); };
    const PageChoice left = choice("Left", "trig:pos|0", t.pos == 0, "At the left edge: all of the screen is what follows");
    p.stepper("Where that point is, from the left", plain(std::round(t.pos * 1000) / 10) + " %", "trigpos", at(-0.1), at(0.1),
              "Click to type it, or drag the triangle above the screen; more shows what came before", &left);
}

}  // namespace

void scaleRows(PageRows& p, const std::string& id, const Channel& ch, double vpd) {
    const std::string cmd = "ch:" + id + "|";
    const std::string scale = vpd > 0 ? spaced(formatValue(vpd, unitOf(ch))) + "/div" : "Auto";
    const PageChoice autoScale = choice("Auto", cmd + "vdiv|auto", ch.vdiv <= 0, "The scale follows the signal, so that it always fits");
    p.stepper("Scale: how much one square is worth", scale, "vdiv", cmd + "vstep|-1", cmd + "vstep|1",
              "Click to type it, or turn the wheel: less makes the trace taller, more makes it flatter", &autoScale);
    const PageChoice centre = choice("Center", cmd + "pos|0", ch.pos == 0, "Back to the middle");
    const auto moved = [&](double by) { return cmd + "pos|" + plain(std::clamp(ch.pos + by, -8.0, 8.0)); };
    p.stepper("Position: how far up the screen", plain(ch.pos) + (std::abs(ch.pos) == 1 ? " square" : " squares"), "pos", moved(-0.5), moved(0.5),
              "Click to type it, or drag the trace's arrow at the left of the screen", &centre);
}

bool scopePage(PageRows& p, const std::string& topic, const UiState& s, const Editor& e, const Engine& g, bool values) {
    const auto title = [&](const std::string& t) { p.out.back().text = t; };   // the last item so far is the title
    if (topic.rfind("ch:", 0) == 0) {
        const std::string id = topic.substr(3);
        const Ids ids = e.probeIds();
        title("Trace " + id);
        p.out.back().colour = static_cast<int>(std::find(ids.begin(), ids.end(), id) - ids.begin());
        channelPage(p, id, s, e, g, values);
    } else if (topic == "time") {
        title("Time");
        timePage(p, s, g);
    } else if (topic == "trig") {
        title("Trigger");
        triggerPage(p, s, e, g, values);
    } else if (topic == "cursors") {
        title("Cursors");
        cursorPage(p, s, e);
    } else if (topic == "math") {
        title("New math trace or spectrum");
        newMathPage(p, s, e);
    } else if (const ScopeMath* m = topic.rfind("math:", 0) == 0 ? mathNamed(s, topic.substr(5)) : nullptr; m != nullptr) {
        const Ids ids = traceIds(s, e.probeIds());
        const bool fft = m->op == ScopeMath::Op::FFT;
        const std::string of = !fft ? m->name : has(ids, m->a) ? m->a : ids.empty() ? "" : ids[0];
        title(fft ? "Spectrum of " + of : "Math trace " + of);
        p.out.back().colour = static_cast<int>(std::find(ids.begin(), ids.end(), of) - ids.begin());
        mathPage(p, m->name, s, e, g, values);
    } else if (topic == "meas") {
        title("Values to measure");
        measurePage(p, s, e);
    } else if (topic == "refs") {
        title("Kept copies (references)");
        copiesPage(p, s, e);
    } else if (topic == "screen") {
        title("Screen");
        screenPage(p, s, e);
    } else {
        return false;
    }
    return true;
}

}  // namespace ohm
