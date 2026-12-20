// src/app/layout_scope.cpp - the scope's channel bar under the plot: one box per probe, as bench scopes show their
// channels.  The dot at its left shows or hides the trace; the box opens the channel's menu, the wheel over it steps the
// volts per division.  The drawing (render_scope.cpp) writes into the boxes.  In the header: the trigger button and
// Single.
#include "render_internal.h"

#include "engine_channels.h"

#include <algorithm>

namespace ohm {

std::vector<Button> scopeTools(const UiState& s, const Editor& e) {
    std::vector<Button> out;
    const auto add = [&](const std::string& label, Act act, const std::string& key, bool on, float w, const char* tip) {
        Button b;
        b.label = label;
        b.act = act;
        b.key = key;
        b.on = on;
        b.r = {0, 0, w, 0};
        b.tip = tip;
        out.push_back(b);
    };
    const bool fft = s.math.op == ScopeMath::Op::FFT;
    add(s.measures.empty() ? "Measure" : "Measure " + std::to_string(s.measures.size()), Act::Measure, "", false, s.measures.empty() ? 70.0f : 84.0f,
        "Measure the signals: rise time, frequency, RMS, duty cycle, delay and more, with statistics");
    add("Cursors", Act::Cursors, "", s.cursors.time || s.cursors.volts, 62,
        "Cursors: two time lines and two voltage lines to drag over the traces; the box reads the times, the gaps and the values");
    add("FFT", Act::Math, "fft", fft, 40, "FFT: a channel's spectrum above the traces (click again to close it; its box below picks the channel and the window)");
    add("Math", Act::Math, "", s.math.op != ScopeMath::Op::Off && !fft, 48, "Math: add, subtract, multiply or divide two channels");
    add("XY", Act::XY, "", s.xy.on, 32, "XY mode: one channel across and another up, for Lissajous figures, phase and transfer curves");
    add("Afterglow", Act::Math, "glow", s.prefs.afterglow > 0, 76,
        "Afterglow: earlier screens fade out behind the newest, as on an analog scope, so jitter, noise and rare glitches show");
    add("Ref", Act::Math, "ref", !s.refs.empty(), 40, "Reference traces: save a channel's screen as Ref A to D and compare later ones with it");
    if (e.real())
        add("Ghosts", Act::Ghosts, "", e.doc().ghosts, 54, "Show the spread of real builds: 8 faint traces of the circuit with every R, C and L somewhere in its tolerance");
    return out;
}

void layoutChannels(UiLayout& l, const UiState& s, const Editor& e, const Engine& g) {
    const std::vector<std::string> ids = e.probeIds();
    if (ids.empty()) return;
    {   // The trigger: "P1 ↑ Auto", "P2 ↓ 2.5V"; then Single.
        const ScopeTrigger& t = g.trigger();
        const std::string src = std::find(ids.begin(), ids.end(), t.source) != ids.end() ? t.source : ids.front();
        const char* slope = t.slope == ScopeTrigger::Slope::Rising ? "\xE2\x86\x91" : t.slope == ScopeTrigger::Slope::Falling ? "\xE2\x86\x93" : "\xE2\x86\x95";
        Button tb;
        tb.label = t.mode == ScopeTrigger::Mode::Roll ? std::string("Roll mode")
                                                      : "Trig " + src + " " + slope + " " + (t.autoLevel ? std::string("Auto") : formatValue(t.level, unitOf(channelFor(e.whole(), src))));
        const float x0 = l.scope.x0 + 214, w = 22 + 6.6f * static_cast<float>(tb.label.size() - 2);
        tb.r = {x0, l.scope.y0 + 1, x0 + w, l.scope.y0 + theme::kScopeHeaderH - 1};
        tb.act = Act::Trigger;
        tb.tip = "The trigger: its source, edge, level, mode and position (drag the T markers on the screen)";
        l.buttons.push_back(tb);
        Button single;
        single.label = "Single";
        single.r = {tb.r.x1 + 6, tb.r.y0, tb.r.x1 + 62, tb.r.y1};
        single.act = Act::Single;
        single.on = s.singleArmed;
        single.tip = "Capture one screen at the next edge, then stop";
        l.buttons.push_back(single);
        // The tools after the state Single shows, in the order they are used; those that do not fit go into More's
        // menu (Act::Math key "more:N": the tools from N on), so none is ever out of reach.
        const std::vector<Button> tools = scopeTools(s, e);
        const auto fits = [&](const Rc& r) {   // inside the header and clear of the buttons already there
            bool ok = r.x1 < l.scope.x1 - 8;
            for (const Button& o : l.buttons) ok = ok && (o.act == Act::Splitter || o.r.x1 <= r.x0 || o.r.x0 >= r.x1 || o.r.y1 <= r.y0 || o.r.y0 >= r.y1);
            return ok;
        };
        constexpr float kMoreW = 54;
        // One header row: after Single's state.  Two (a narrow scope): the tabs' row, from its left.
        const bool twoRows = l.scopeHead > theme::kScopeHeaderH + 1;
        const float ry0 = twoRows ? l.scope.y0 + theme::kScopeHeaderH + 1 : single.r.y0, ry1 = ry0 + single.r.h();
        float x = twoRows ? l.scope.x0 + 8 : single.r.x1 + 72;
        size_t n = 0;
        for (; n < tools.size(); ++n) {
            const float tw = tools[n].r.w(), need = tw + (n + 1 == tools.size() ? 0.0f : 4 + kMoreW);
            if (!fits({x, ry0, x + need, ry1})) break;
            Button tool = tools[n];
            tool.r = {x, ry0, x + tw, ry1};
            l.buttons.push_back(tool);
            x = tool.r.x1 + 4;
        }
        if (n < tools.size()) {
            Button more;
            more.label = "More \xE2\x96\xBE";
            more.r = {x, ry0, x + kMoreW, ry1};
            more.act = Act::Math;
            more.key = "more:" + std::to_string(n);
            more.tip = "More of the scope's tools:";
            for (size_t k = n; k < tools.size(); ++k) more.tip += (k == n ? " " : ", ") + tools[k].label;
            for (size_t k = n; k < tools.size(); ++k) more.on = more.on || tools[k].on;
            if (fits(more.r)) l.buttons.push_back(more);
        }
    }
    if (!s.measures.empty()) {   // the measurement table: a remove button at the end of each row, Reset in the heading
        const float y = l.plot.y1 + theme::kChannelBarH, x1 = l.scope.x1 - 8;
        Button reset;
        reset.label = "Reset";
        reset.r = {x1 - 104, y + 1, x1 - 54, y + theme::kMeasureRowH};
        reset.act = Act::MeasureReset;
        reset.tip = "Start the statistics again";
        l.buttons.push_back(reset);
        Button all;
        all.label = "Add";
        all.r = {x1 - 48, y + 1, x1, y + theme::kMeasureRowH};
        all.act = Act::Measure;
        all.tip = "Add or remove measurements";
        l.buttons.push_back(all);
        for (size_t i = 0; i < s.measures.size(); ++i) {
            Button x;
            x.label = "\xC3\x97";
            const float ry = y + theme::kMeasureRowH * static_cast<float>(i + 1);
            x.r = {x1 - 18, ry + 1, x1, ry + theme::kMeasureRowH};
            x.act = Act::MeasureRemove;
            x.key = std::to_string(i);
            x.tip = "Remove this measurement";
            l.buttons.push_back(x);
        }
    }
    const float y0 = l.plot.y1 + 5, y1 = y0 + theme::kChannelBarH - 6;
    const float gap = 6;
    const float avail = l.plot.w();
    const size_t boxes = ids.size() + (s.math.op != ScopeMath::Op::Off ? 1 : 0) + s.refs.size();   // math's box after the probes', then the references'
    const float w = std::clamp((avail - gap * static_cast<float>(boxes - 1)) / static_cast<float>(boxes), 54.0f, 190.0f);
    float x = l.plot.x0;
    for (const std::string& id : ids) {
        if (x + w > l.plot.x1 + 1) break;   // more probes than room: the rest keep their settings, unseen here
        Button box;
        box.r = {x, y0, x + w, y1};
        box.act = Act::Channel;
        box.key = id;
        box.tip = "Channel " + id + ": click for its settings, the wheel changes the volts per division";
        Button dot;
        dot.r = {x + 3, y0 + 2, x + 19, y1 - 2};
        dot.act = Act::ChannelShow;
        dot.key = id;
        dot.tip = "Show or hide " + id;
        l.buttons.push_back(dot);   // first, so that a click on the dot is the dot's
        l.buttons.push_back(box);
        x += w + gap;
    }
    if (s.math.op != ScopeMath::Op::Off && x + w <= l.plot.x1 + 1) {   // the math channel's box: its menu; the dot turns it off
        Button dot, box;
        dot.r = {x + 3, y0 + 2, x + 19, y1 - 2};
        dot.act = box.act = Act::Math;
        dot.key = "off";
        dot.tip = "Turn the math off";
        box.r = {x, y0, x + w, y1};
        box.key = "box";
        box.tip = "The math channel: click for what it computes";
        l.buttons.push_back(dot);
        l.buttons.push_back(box);
        x += w + gap;
    }
    for (const ScopeRef& r : s.refs) {   // each reference's box: its menu; the dot shows or hides it
        if (x + w > l.plot.x1 + 1) break;
        Button dot, box;
        dot.r = {x + 3, y0 + 2, x + 19, y1 - 2};
        dot.act = box.act = Act::Math;
        dot.key = "refdot|" + r.name;
        dot.tip = "Show or hide " + r.name;
        box.r = {x, y0, x + w, y1};
        box.key = "refbox|" + r.name;
        box.tip = r.name + ": " + r.probe + " as it was when saved; click for the references' menu";
        l.buttons.push_back(dot);
        l.buttons.push_back(box);
        x += w + gap;
    }
}

}  // namespace ohm
