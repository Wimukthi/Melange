// src/app/page_tools.cpp - the pages of the live scope's tools (page.h): the cursors, measuring, the kept copies,
// and the screen.  Each choice has a line that says what it is for.
#include "page_parts.h"

#include "engine_measure.h"
#include "scope_math.h"

namespace ohm {

void cursorPage(PageRows& p, const UiState& s, const Editor& e) {
    const ScopeCursors& c = s.cursors;
    p.text("Lines to drag over the screen. The table under it reads them.");
    p.choices("Upright lines, to read times", offOn(c.time, "cur:time", "cur:time", "X1 and X2: how far apart two moments are, and each trace's value there"));
    p.text("How long something takes: put one line where it starts and one where it ends.");
    p.choices("Level lines, to read heights", offOn(c.volts, "cur:volts", "cur:volts", "Y1 and Y2: how high a trace is and the difference"));
    const Ids ids = traceIds(s, e.probeIds());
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

void measurePage(PageRows& p, const UiState& s, const Editor& e) {
    const Ids ids = traceIds(s, e.probeIds());
    if (ids.empty()) return p.text("Add a trace first: + Add under the screen.");
    const std::string src = has(ids, s.measureSource) ? s.measureSource : ids.front();
    p.text("Numbers to watch, in the table under the screen: each one now, and its mean, minimum and maximum so far.");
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
    const bool every = s.prefs.scopeValues != 0;
    p.choices("The usual numbers of every trace", offOn(every, "page:values", "page:values", "A row for each trace: minimum, maximum, peak to peak, mean and frequency"));
    p.act("Start the statistics again", "from the next screen on", "meas:reset", !s.measures.empty());
    p.act("Take them all away", "the usual numbers stay", "meas:clear", !s.measures.empty());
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
    const Ids ids = traceIds(s, e.probeIds());
    if (ids.empty()) p.text("Add a trace first: + Add under the screen.");
    for (const std::string& id : ids) p.act("Keep " + id + " as it is now", full ? "four are kept: forget one first" : "a copy of what the screen shows", "ref:save|" + id, !full);
    if (s.refs.size() > 1) p.act("Forget them all", "only the live traces stay", "ref:clear|");
}

void screenPage(PageRows& p, const UiState& s, const Editor& e) {
    p.text("How the screen draws. Click a trace, a marker or a box under it for that one's settings.");
    const Ids ids = traceIds(s, e.probeIds());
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
    p.choices("Parts", partsChoices(e.real()));
    p.choices("Repeat it", { choice("Once", "page:ghosts", !ghosts, "Only the circuit as drawn"), choice("Real builds", "page:ghosts", ghosts, "The same circuit built 8 times from real parts") });
    p.text(ghosts ? "The faint traces are 8 circuits whose resistors, capacitors and coils are a little off, as bought ones are."
                  : "Real builds adds faint traces of 8 circuits whose parts are a little off, as bought ones are. It switches to real parts.");
}

}  // namespace ohm
