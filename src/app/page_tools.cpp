// src/app/page_tools.cpp - the pages of the live scope's tools (page.h): the cursors, math, measuring, the kept copies,
// and the screen.  Each choice has a line that says what it is for.
#include "page_parts.h"

#include "engine_measure.h"
#include "scope_math.h"

namespace ohm {

void cursorPage(PageRows& p, const UiState& s, const Editor& e) {
    const ScopeCursors& c = s.cursors;
    p.text("Lines to drag over the screen. Their readings are at its top left.");
    p.choices("Upright lines, to read times", offOn(c.time, "cur:time", "cur:time", "X1 and X2: how far apart two moments are, and each trace's value there"));
    p.text("How long something takes: put one line where it starts and one where it ends.");
    p.choices("Level lines, to read heights", offOn(c.volts, "cur:volts", "cur:volts", "Y1 and Y2: how high a trace is and the difference"));
    const Ids ids = e.probeIds();
    if (c.volts) {
        const bool onRef = std::any_of(s.refs.begin(), s.refs.end(), [&](const ScopeRef& r) { return r.name == c.source; });
        const std::string src = onRef || has(ids, c.source) ? c.source : ids.empty() ? std::string() : ids.front();
        std::vector<PageChoice> k;
        for (const std::string& id : ids) k.push_back(choice(id, "cur:src|" + id, id == src, "Read them on the scale of " + id));
        for (const ScopeRef& r : s.refs) k.push_back(choice(r.name, "cur:src|" + r.name, r.name == src, "Read them on the scale of " + r.name, r.shown));
        if (!k.empty()) p.choices("Read the level lines on", k);
    }
    p.act("Put the lines back", "to where they started", "cur:home", c.time || c.volts);
    p.act("Hide the lines", "Cursors above brings them back", "cur:off", c.time || c.volts);
}

void mathPage(PageRows& p, const UiState& s, const Editor& e) {
    const ScopeMath& m = s.math;
    using Op = ScopeMath::Op;
    const Ids ids = e.probeIds();
    p.text("A new trace made from the others, all the time.");
    ScopeMath o = m;
    if (!has(ids, o.a)) o.a = ids.empty() ? "" : ids[0];
    if (!has(ids, o.b) || (o.b == o.a && ids.size() > 1)) o.b = ids.size() > 1 ? (ids[0] == o.a ? ids[1] : ids[0]) : o.a;
    std::vector<PageChoice> c{ choice("Off", "math:op|off", m.op == Op::Off) };
    static const char* why[] = { "Both together.", "The difference: with a probe at each end of a part, the voltage across it.", "Voltage times current: the power.", "How many times bigger one is: the gain.",
                                 "Its spectrum: which frequencies are in it, and how strong each one is." };
    std::string says;
    int k = 0;
    for (const Op op : { Op::Add, Op::Sub, Op::Mul, Op::Div, Op::FFT }) {
        o.op = op;
        const bool on = m.op == op;
        c.push_back(choice(op == Op::FFT ? "Spectrum of " + o.a : mathLabel(o, ids), std::string("math:op|") + mathOpKey(op), on, why[k], op == Op::FFT ? !ids.empty() : ids.size() > 1));
        if (on) says = why[k];
        ++k;
    }
    p.choices("What to show", c);
    p.text(m.op != Op::Off ? says : ids.size() > 1 ? "Pick one: it appears at once." : "To combine two traces, add a second one: + Add under the screen.");
    const auto pick = [&](const char* label, const char* which, const std::string& now) {
        std::vector<PageChoice> n;
        for (const std::string& id : ids) n.push_back(choice(id, std::string("math:") + which + "|" + id, id == now));
        p.choices(label, n);
    };
    if (ids.size() > 1) pick(m.op == Op::FFT ? "Of the trace" : "First trace", "a", o.a);
    if (ids.size() > 1 && m.op != Op::FFT) pick("Second trace", "b", o.b);
    if (m.op != Op::FFT) return;
    p.choices("Frequencies across", { choice("In decades", "math:log", m.logFreq, "10, 100, 1000 Hz equally far apart: for wide ranges"), choice("Evenly", "math:log", !m.logFreq, "Each hertz as wide as the next: for harmonics") });
    static const char* fit[] = { "Sharpest peaks, but they smear when the screen does not hold whole periods.", "Good for most signals.", "Like Hann, with a little less smear close by.", "Little smear: small peaks beside big ones.",
                                 "Least smear: very small peaks beside big ones.", "Truest heights: to read how strong a peak is." };
    std::vector<PageChoice> w;
    for (int i = 0; i < 6; ++i) w.push_back(choice(windowName(i), "math:win|" + std::to_string(i), m.window == i, fit[i]));
    p.choices("Window: how the ends are smoothed", w);
    p.text(fit[std::clamp(m.window, 0, 5)]);
}

void measurePage(PageRows& p, const UiState& s, const Editor& e) {
    const Ids ids = e.probeIds();
    if (ids.empty()) return p.text("Add a trace first: + Add under the screen.");
    const std::string src = has(ids, s.measureSource) ? s.measureSource : ids.front();
    p.text("Numbers of a trace, in a table under the screen with their mean, least and most.");
    std::vector<PageChoice> c;
    for (const std::string& id : ids) c.push_back(choice(id, "page:src|" + id, id == src));
    p.choices("Of the trace", c);
    const bool full = s.measures.size() >= kMaxMeasures;
    const auto one = [&](const char* key, const std::string& other) {   // a second click takes it away
        const MeasureInfo* info = measureInfo(key);
        const bool on = std::find(s.measures.begin(), s.measures.end(), ScopeMeasure{ key, src, other }) != s.measures.end();
        return PageChoice{ other.empty() ? std::string(info->label) : std::string(info->label) + " to " + other, std::string("meas:add|") + key + (other.empty() ? "" : "|" + other), on,
                           on || !full, std::string(info->tip) + (on ? " (click to take it away)" : "") };
    };
    std::vector<PageChoice> high, time, two;
    for (const char* k : kAmplitudeMeasures) high.push_back(one(k, ""));
    for (const char* k : kTimeMeasures) time.push_back(one(k, ""));
    for (const std::string& id : ids)
        if (id != src)
            for (const char* k : { "delay", "phase" }) two.push_back(one(k, id));
    p.choices("How high", high);
    p.choices("How long, how often", time);
    if (!two.empty()) p.choices("Against another trace", two);
    if (full) p.text("The table is full: take one away to add another.");
    p.act("Start the statistics again", "from the next screen on", "meas:reset", !s.measures.empty());
    p.act("Take them all away", "the table closes", "meas:clear", !s.measures.empty());
}

void copiesPage(PageRows& p, const UiState& s, const Editor& e) {
    p.text("Copies of a trace as it was, drawn behind the live ones: change the circuit and see the difference. They stay until you close Melange.");
    for (const ScopeRef& r : s.refs) {
        p.heading(r.name + ": " + r.probe + " as it was");
        const std::string show = "ref:show|" + r.name;
        p.choices("", { choice("Shown", show, r.shown), choice("Hidden", show, !r.shown),
                        { "Read values", "cur:src|" + r.name, s.cursors.volts && s.cursors.source == r.name, r.shown, "Two level lines to drag, on its own scale" },
                        { "Forget it", "ref:clear|" + r.name, false, true, "Take this copy away" } });
    }
    p.heading("Keep another");
    const bool full = s.refs.size() >= kMaxRefs;
    const Ids ids = e.probeIds();
    if (ids.empty()) p.text("Add a trace first: + Add under the screen.");
    for (const std::string& id : ids) p.act("Keep " + id + " as it is now", full ? "four are kept: forget one first" : "a copy of what the screen shows", "ref:save|" + id, !full);
    if (s.refs.size() > 1) p.act("Forget them all", "only the live traces stay", "ref:clear|");
}

void screenPage(PageRows& p, const UiState& s, const Editor& e) {
    p.text("How the screen draws. Click a trace, a marker or a box under it for that one's settings.");
    const Ids ids = e.probeIds();
    p.choices("From left to right", { choice("Time", "xy:off", !s.xy.on, "The normal way"), choice("Another trace (XY)", "xy:on", s.xy.on, "One trace against another: phase, transfer curves", ids.size() > 1) });
    if (s.xy.on) {
        const std::string across = has(ids, s.xy.x) ? s.xy.x : ids.empty() ? "" : ids[0];
        const std::string up = has(ids, s.xy.y) && (s.xy.y != across || ids.size() < 2) ? s.xy.y : ids.size() > 1 ? (ids[0] == across ? ids[1] : ids[0]) : across;
        std::vector<PageChoice> x, y;
        for (const std::string& id : ids) x.push_back(choice(id, "xy:x|" + id, id == across)), y.push_back(choice(id, "xy:y|" + id, id == up));
        p.choices("Across", x);
        p.choices("Up", y);
        p.act("Swap them", "across becomes up", "xy:swap|" + across + "|" + up, ids.size() > 1);
    } else {
        p.text(ids.size() > 1 ? "XY draws one trace against another: an output against its input, or a figure that shows their phase." : "XY needs a second trace: + Add under the screen.");
    }
    static const char* names[] = { "Off", "0.3 s", "1 s", "3 s", "10 s" };
    std::vector<PageChoice> glow;
    for (int k = 0; k < 5; ++k) glow.push_back(choice(names[k], "glow:set|" + std::to_string(k), static_cast<int>(s.prefs.afterglow) == k));
    p.choices("Afterglow: older screens fade slowly", glow);
    p.text("Makes jitter, noise and rare glitches visible, as on an old scope.");
    const bool ghosts = e.real() && e.doc().ghosts;
    p.choices("Real builds beside it", { choice("Off", "page:ghosts", !ghosts), choice("8 builds", "page:ghosts", ghosts, "The same circuit built 8 times from real parts") });
    p.text("Faint traces of 8 circuits whose resistors, capacitors and coils are a little off, as bought ones are. It switches to real parts.");
}

}  // namespace ohm
