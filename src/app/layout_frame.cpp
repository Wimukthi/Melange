// src/app/layout_frame.cpp - the frame every view of the bottom panel shares, read from the top: the tabs (Live, one for
// each analysis, + Analysis; at the right Messages), one row of controls in the order they are used (run, range, Auto
// set, tools), the plot, and under it a box for each trace with + Add at the end.  A control that does not fit starts
// another row; tools and tabs that do not fit are in a More menu, so nothing is ever out of reach.
#include "render_internal.h"

#include "engine_channels.h"
#include "page.h"
#include "viewer.h"
#include "../core/sch_analysis.h"

#include <algorithm>

#include "analyses.h"
#include "values.h"

namespace ohm {

namespace {

float textW(const std::string& s) {   // of a label at kFont
    size_t n = 0;
    for (const char c : s) n += (static_cast<unsigned char>(c) & 0xC0) != 0x80;
    return 6.9f * static_cast<float>(n);
}

Button made(const std::string& label, Act act, const std::string& key, float w, const std::string& tip, bool on = false, bool enabled = true) {
    Button b;
    b.label = label;
    b.act = act;
    b.key = key;
    b.r = {0, 0, w, 0};
    b.tip = tip;
    b.on = on;
    b.enabled = enabled;
    return b;
}

/// The controls from left to right, on another row when one does not fit.
struct Flow {
    UiLayout& l;
    float x0, x1, y0;
    float x = x0;
    int row = 0;
    void need(float w) {
        if (x + w <= x1 || x <= x0) return;
        x = x0;
        ++row;
    }
    Rc take(float w, float gap = 4) {
        need(w);
        const float y = y0 + static_cast<float>(row) * theme::kScopeHeaderH;
        const Rc r{x, y + 1, std::min(x + w, x1), y + theme::kScopeHeaderH - 3};
        x += w + gap;
        return r;
    }
    void add(Button b, float gap = 4) {
        b.r = take(b.r.w(), gap);
        l.buttons.push_back(std::move(b));
    }
    void say(const std::string& text, float w, int tone, bool strong = false) { l.captions.push_back({take(w), text, tone, strong}); }
    /// The tools while they fit on this row, the rest in More's menu (key: prefix and the first one left out).
    void tools(const std::vector<Button>& all, const char* prefix) {
        constexpr float kMoreW = 58;
        if (all.empty()) return;
        if (x + kMoreW > x1) need(x1 - x0);
        size_t n = 0;
        for (; n < all.size() && x + all[n].r.w() + (n + 1 == all.size() ? 0.0f : 4 + kMoreW) <= x1; ++n) add(all[n]);
        if (n == all.size()) return;
        Button more = made("More \xE2\x96\xBE", Act::Math, prefix + std::to_string(n), kMoreW, "More:");
        for (size_t k = n; k < all.size(); ++k) more.tip += (k == n ? " " : ", ") + all[k].label, more.on = more.on || all[k].on;
        add(more);
    }
};

void layoutTabs(UiLayout& l, const UiState& s, const Editor& e, bool running) {
    const Rc& sh = l.scope;
    const float y0 = sh.y0 + 2, y1 = sh.y0 + theme::kScopeHeaderH;
    const bool floats = s.docks.floating(Surface::Scope), second = s.docks.swapped;
    const auto here = [&](Tab t) { return (s.docks.moved & tabBit(t)) == 0; };
    float right = sh.x1 - 8;
    const auto atRight = [&](Button b, float gap) {
        b.r = {right - b.r.w(), y0 + 1, right, y1 - 2};
        right = b.r.x0 - gap;
        l.buttons.push_back(std::move(b));
    };
    atRight(made(floats ? "Dock" : "Undock", Act::DetachScope, "", floats ? 50.0f : 60.0f,
                 floats ? "Put this panel back where it was docked (or drag its header onto a marker)"
                        : "Move this panel into a window of its own (or drag its header)"), 4);
    // The icon that puts the shown tab (from Live: the analyses) beside the live scope, or back.
    const Tab goes = s.tab != Tab::Scope ? s.tab : here(Tab::Results) ? Tab::Results : Tab::Messages;
    if (here(goes)) {
        const std::string what = goes == Tab::Messages ? "the messages" : "the analyses";
        atRight(made("", Act::Math, "split|" + std::to_string(static_cast<int>(goes)), 22,
                     second ? "Put " + what + " back in the panel with the live scope"
                            : "Show " + what + " beside the live scope, both at once (or drag a tab where you want it)"), 6);
    }
    const bool narrow = sh.w() < 430;
    if (here(Tab::Messages) && (!narrow || !here(Tab::Scope))) {
        int bad = 0;
        for (const LogEntry& m : s.checks) bad += m.kind != LogEntry::Kind::Info;
        for (const LogEntry& m : s.log) bad += m.kind != LogEntry::Kind::Info;
        const std::string label = bad > 0 ? "Messages " + std::to_string(std::min(bad, 999)) : "Messages";
        atRight(made(label, Act::TabMessages, "", textW(label) + 20, "What went wrong or needs a look: in the circuit, the runs, the files and the parts library", s.tab == Tab::Messages), 6);
    }
    float x = sh.x0 + 14;   // after the header's dots
    const auto atLeft = [&](Button b, float gap = 2) {
        b.r = {x, y0, x + b.r.w(), y1};
        x = b.r.x1 + gap;
        l.buttons.push_back(std::move(b));
    };
    if (here(Tab::Scope)) atLeft(made("Live", Act::TabScope, "", 60, "The live scope: what the running circuit does now, at each probe", s.tab == Tab::Scope)), l.buttons.back().kind = running ? "running" : "";
    if (!here(Tab::Results)) return;
    // The analyses; the shown one always has its tab, the others that do not fit are in a menu.
    const std::vector<std::string> names = analysisTabs(e.doc());
    const int n = static_cast<int>(names.size());
    constexpr float kAddW = 88, kMoreW = 58, kCloseW = 20;
    const auto tabW = [&](int k) { return std::min(textW(names[static_cast<size_t>(k)]) + 20, 210.0f) + (k == s.analysis && s.tab == Tab::Results ? kCloseW : 0.0f); };
    float all = 0;
    for (int k = 0; k < n; ++k) all += tabW(k) + 2;
    const bool fits = x + all + kAddW <= right;
    const float end = right - kAddW - (fits ? 0.0f : kMoreW + 2);
    const bool keep = !fits && s.analysis >= 0 && s.analysis < n;   // room kept for the shown one
    std::string hidden;
    int left = 0;
    for (int k = 0; k < n; ++k) {
        const bool shown = k == s.analysis;
        const float later = keep && k < s.analysis ? tabW(s.analysis) + 2 : 0.0f;
        if (!shown && x + tabW(k) + later > end) {
            hidden += (hidden.empty() ? "" : ", ") + names[static_cast<size_t>(k)];
            ++left;
            continue;
        }
        const bool on = shown && s.tab == Tab::Results;
        Button b = made(names[static_cast<size_t>(k)], Act::PickAnalysis, std::to_string(k), tabW(k) - (on ? kCloseW : 0.0f),
                        analysisSummary(e.doc().analyses[static_cast<size_t>(k)]) + ": its plot here, its settings on the right", on);
        atLeft(b, on ? 0.0f : 2.0f);
        if (on) atLeft(made("\xC3\x97", Act::RemoveAnalysis, "", kCloseW, "Remove this analysis from the circuit (Ctrl+Z brings it back)", true));
    }
    if (left > 0) {
        Button more = made(std::to_string(left) + " more \xE2\x96\xBE", Act::Math, "tabs", kMoreW, "More analyses: " + hidden);
        atLeft(more);
    }
    if (x + kAddW <= right + 1)
        atLeft(made("+ Analysis", Act::Math, "addtab", kAddW - 4, "Ask the circuit a question: its response over frequency, one exact run over time, noise, the best and worst builds and more", s.tab == Tab::Results && n == 0));
}

void liveRow(Flow& f, const UiState& s, const Editor& e, const Engine& g) {
    const std::vector<std::string> ids = e.probeIds();
    f.add(made(s.scopePaused ? "Resume" : "Pause", Act::Pause, "", 58, s.scopePaused ? "Go on with the live picture" : "Freeze the picture to zoom and look back; the circuit runs on", s.scopePaused));
    if (!ids.empty()) {
        f.add(made("Single", Act::Single, "", 52, "Catch one screen: wait for the next edge through the trigger level, then freeze", s.singleArmed), 0);
        f.take(68, 0);   // the state beside it (render_trigger.cpp): Trig'd, Waiting ...
    }
    const bool zoomed = s.scopePaused && s.viewSpan > 0;   // a paused scope shows its window of the memory
    f.need(200);
    f.say("Time", 32, 0);
    f.add(made("\xE2\x88\x92", Act::Faster, "", 24, "Less time across the screen: see it closer"), 2);
    const std::string topic = pageTopic(s, e);
    f.add(made(spaced(formatValue(zoomed ? s.viewSpan / 10 : g.secondsPerDiv(), "s")) + "/div", Act::Page, "page:open|time", 76, "How long one square of the screen lasts: click for its settings on the right, or turn the wheel over the screen", topic == "time"), 2);
    f.add(made("+", Act::Slower, "", 24, "More time across the screen: see more of it"), 12);
    const std::string speed = "Speed: " + speedText(g.speed());
    f.add(made(speed, Act::Page, "page:open|speed", textW(speed) + 18, g.heldBack() ? "This circuit is too heavy for this computer to run as fast as set: it takes longer, the results are the same. Click for the speed's settings" : "How fast the circuit runs while you watch: slow motion, real time or as fast as possible (keys , and .)", topic == "speed"), 12);
    if (ids.empty()) return;
    const ScopeTrigger& t = g.trigger();
    const std::string src = std::find(ids.begin(), ids.end(), t.source) != ids.end() ? t.source : ids.front();
    const char* slope = t.slope == ScopeTrigger::Slope::Rising ? "\xE2\x86\x91" : t.slope == ScopeTrigger::Slope::Falling ? "\xE2\x86\x93" : "\xE2\x86\x95";
    const std::string trig = t.mode == ScopeTrigger::Mode::Roll ? std::string("Trigger: off (roll)")
                             : "Trigger " + src + " " + slope + " " + (t.autoLevel ? std::string("Auto") : spaced(formatValue(t.level, unitOf(channelFor(e.whole(), src)))));
    f.add(made(trig, Act::Trigger, "", textW(trig) + 18, "The trigger keeps a repeating picture still: which trace, which edge, at what level: click for its settings on the right (or drag the triangles at the edges of the screen)", topic == "trig"), 12);
    f.add(made("Auto set", Act::Math, "auto", 64, "Lost? This finds the signal: a time base, scales and a trigger that suit it"), 12);
    f.tools(scopeTools(s, e), "more:");
}

void analysisRow(Flow& f, const UiState& s, const Editor& e) {
    const int n = static_cast<int>(e.doc().analyses.size());
    if (s.analysis < 0 || s.analysis >= n) return;
    const Analysis& a = e.doc().analyses[static_cast<size_t>(s.analysis)];
    const RunFacts& r = s.facts;
    const bool ran = r.run != 0 && r.analysis == s.analysis;
    if (ran && r.running) f.add(made("Cancel", Act::CancelAnalysis, "", 78, "Stop this run"));
    else f.add(made(ran ? "Run again" : "Run", Act::RunAnalysis, "", 78, "Run this analysis (F5)", ran && r.stale));
    const bool bad = ran && r.failed;
    f.say(!ran ? "Not run yet" : r.running ? "Running" : bad ? "Failed" : r.stale ? "Circuit changed" : "Up to date", 96, !ran ? 0 : r.running ? 5 : bad ? 4 : r.stale ? 3 : 2, true);
    std::string range;
    if (ran && r.spectrum) range = "Spectrum (FFT) of the run";
    else if (ran && r.histogram) range = "Histogram of the builds";
    else if (a.type == Analysis::Type::Tran) range = "Time  0 to " + spaced(formatValue(a.tstop, "s"));
    else if (a.type == Analysis::Type::AC || a.type == Analysis::Type::Noise) range = "Frequency  " + spaced(formatValue(a.sweep.start, "Hz")) + " to " + spaced(formatValue(a.sweep.stop, "Hz"));
    else if (a.type == Analysis::Type::DC) range = a.part + (a.param.empty() ? "" : " " + a.param) + "  " + formatValue(a.sweep.start, "") + " to " + formatValue(a.sweep.stop, "");
    if (!range.empty()) f.say(range, textW(range) * 0.88f + 14, 1);
    if (viewerShown(s.view)) f.tools(viewerTools(s), "vmore:");
}

}  // namespace

std::vector<std::string> analysisTabs(const Schematic& doc) {
    std::vector<std::string> out;
    for (const Analysis& a : doc.analyses) {
        std::string t = a.type == Analysis::Type::Tran ? "Transient " + spaced(formatValue(a.tstop, "s")) : a.type == Analysis::Type::DC ? "DC sweep " + a.part : analysisName(a.type);
        if (!a.step.part.empty()) t += spreads(a) ? ", real builds" : ", " + a.step.part + " stepped";
        const std::string base = t;
        for (int k = 2; std::find(out.begin(), out.end(), t) != out.end(); ++k) t = base + " (" + std::to_string(k) + ")";
        out.push_back(t);
    }
    return out;
}

std::vector<TraceBox> traceBoxes(const Viewer& v) {
    std::vector<TraceBox> out;
    for (size_t p = 0; p < v.panes.size(); ++p)
        for (size_t k = 0; k < v.panes[p].signals.size(); ++k) {
            const std::string& n = v.panes[p].signals[k];
            if (std::none_of(out.begin(), out.end(), [&](const TraceBox& t) { return t.name == n; }))
                out.push_back({n, static_cast<int>(k), !hiddenTrace(v, n)});
        }
    return out;
}

/// The boxes under an analysis's plot: one for each trace, in whichever pane, and + Add.
static void layoutTraces(UiLayout& l, const UiState& s, const std::string& topic) {
    const std::vector<TraceBox> boxes = traceBoxes(s.view);
    const float y0 = l.plot.y1 + 5, y1 = y0 + theme::kChannelBarH - 6, gap = 6;
    const float room = l.plot.w() - kAddBoxW - gap;
    const float n = static_cast<float>(std::max<size_t>(boxes.size(), 1));
    const float w = std::clamp((room - gap * (n - 1)) / n, 54.0f, 150.0f);
    float x = l.plot.x0;
    for (const TraceBox& t : boxes) {
        if (x + w > l.plot.x0 + room + 1) break;
        Button dot = made("", Act::Math, "tracedot|" + t.name, 0, (t.shown ? "Hide " : "Show ") + t.name, t.shown), box = made(t.name, Act::Math, "trace|" + t.name, 0, t.name + ": click for its settings on the right", t.shown);
        if (topic == "trace:" + t.name) box.kind = "open";
        dot.r = {x + 3, y0 + 2, x + 19, y1 - 2};
        box.r = {x, y0, x + w, y1};
        l.buttons.push_back(dot);   // first, so that a click on the dot is the dot's
        l.buttons.push_back(box);
        x += w + gap;
    }
    addBox(l, x, y0, y1);
}

void addBox(UiLayout& l, float x, float y0, float y1) {
    Button b = made("+ Add", Act::Math, "add", 0, "Put something in this view: a voltage or current, math, a spectrum, a kept copy, a value to measure");
    b.r = {x, y0, x + kAddBoxW, y1};
    l.buttons.push_back(b);
}

void layoutFrame(UiLayout& l, const UiState& s, const Editor& e, const Engine& g) {
    const Rc& sh = l.scope;
    layoutTabs(l, s, e, g.running());
    Flow f{l, sh.x0 + 8, sh.x1 - 8, sh.y0 + theme::kScopeHeaderH + 2};
    if (s.tab == Tab::Scope) {
        liveRow(f, s, e, g);
    } else if (s.tab == Tab::Results) {
        analysisRow(f, s, e);
    } else {
        int errors = 0, warnings = 0;
        for (const LogEntry& m : messageList(s)) errors += m.kind == LogEntry::Kind::Error, warnings += m.kind == LogEntry::Kind::Warning;
        f.add(made("Clear", Act::ClearMessages, "", 54, "Forget the log (what is wrong with the circuit now stays)", false, !s.log.empty()), 10);
        std::string head = std::to_string(errors) + (errors == 1 ? " error, " : " errors, ") + std::to_string(warnings) + (warnings == 1 ? " warning" : " warnings");
        if (s.logScroll > 0) head += "   (scrolled: " + std::to_string(s.logScroll) + " above)";
        if (errors + warnings > 0 || s.logScroll > 0) f.say(head, 320, 0);
    }
    l.scopeHead = theme::kScopeHeaderH * static_cast<float>(f.row + 2) + 2;
    const float top = sh.y0 + l.scopeHead;
    if (s.tab == Tab::Scope) {   // the 10 x 8 grid fills the panel over the table of values; its divisions need not be square
        std::vector<ValueBlock> blocks = valueBlocks(s, e.whole(), e.probeIds(), nullptr);
        std::vector<ValueBlock> placed = blocks;
        const float x0 = sh.x0 + 6, x1 = sh.x1 - 6, foot = sh.y1 - 4;
        const float want = placeValues(placed, x1 - x0), rowH = theme::kValueRowH;
        const bool spectrum = std::any_of(s.maths.begin(), s.maths.end(), [](const ScopeMath& m) { return m.op == ScopeMath::Op::FFT && m.shown; });
        // At most two fifths of the height, in whole rows, less when a spectrum needs its pane; the wheel scrolls the rest.
        const float room = foot - top - theme::kChannelBarH, share = spectrum ? std::min(room * 0.4f, room - 163) : room * 0.4f;
        const float most = std::max(3.0f, std::floor(share / rowH)) * rowH;
        const float tall = want <= most + 4 ? want : most, under = want <= most + 4 ? 0.0f : 13.0f;
        l.values = {x0, foot - under - tall, x1, foot - under};
        l.plot = {x0, top, x1, l.values.y0 - theme::kChannelBarH - (tall > 0 ? 0.0f : 2.0f)};
        layoutValues(l, s, std::move(blocks));
        if (spectrum && l.plot.h() > 130) {   // the spectrum's pane on top, its axis labels between
            l.fft = {l.plot.x0, l.plot.y0, l.plot.x1, l.plot.y0 + std::floor(l.plot.h() * 0.45f)};
            l.plot.y0 = l.fft.y1 + 18;
        }
        layoutChannels(l, s, e);
    } else if (s.tab == Tab::Messages) {
        l.plot = {sh.x0 + 6, top + 2, sh.x1 - 6, sh.y1 - 6};
        layoutMessages(l, s, e);
    } else {
        const bool plots = viewerShown(s.view);
        l.plot = {sh.x0 + 8, top + 2, sh.x1 - 8, sh.y1 - 6 - (plots ? theme::kChannelBarH : 0.0f)};
        if (plots) layoutTraces(l, s, pageTopic(s, e));
        const std::vector<AnalysisChoice>& all = analysisChoices();
        for (size_t k = 0; e.doc().analyses.empty() && k < all.size() && choiceRowFits(l.plot.y0, l.plot.y1, k); ++k) {   // nothing yet: the list itself (drawNoAnalyses)
            const float y = choiceRowY(l.plot.y0, k);
            l.buttons.push_back(made(all[k].name, Act::Page, all[k].cmd, 0, "Add it and run it: " + all[k].says));
            l.buttons.back().kind = "row";
            l.buttons.back().r = {l.plot.x0, y, l.plot.x1, y + 20};
        }
    }
}

}  // namespace ohm
