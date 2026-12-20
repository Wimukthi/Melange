// src/app/layout_scope.cpp - the scope's channel bar under the plot: one box per probe, as bench scopes show their
// channels.  The dot at its left shows or hides the trace; the box opens the channel's menu, the wheel over it steps the
// volts per division.  The drawing (render_scope.cpp) writes into the boxes.  In the header: the trigger button and
// Single.
#include "render_internal.h"

#include "engine_channels.h"

#include <algorithm>

namespace ohm {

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
        Button meas;   // after the state Single shows
        meas.label = s.measures.empty() ? "Measure" : "Measure " + std::to_string(s.measures.size());
        meas.r = {single.r.x1 + 72, single.r.y0, single.r.x1 + 72 + (s.measures.empty() ? 70.0f : 84.0f), single.r.y1};
        meas.act = Act::Measure;
        meas.tip = "Measure the signals: rise time, frequency, RMS, duty cycle, delay and more, with statistics";
        const auto fits = [&](const Rc& r) {   // inside the header and clear of the buttons already there
            bool ok = r.x1 < l.scope.x1 - 8;
            for (const Button& o : l.buttons) ok = ok && (o.act == Act::Splitter || o.r.x1 <= r.x0 || o.r.x0 >= r.x1 || o.r.y1 <= r.y0 || o.r.y0 >= r.y1);
            return ok;
        };
        const bool room = fits(meas.r);
        if (room) l.buttons.push_back(meas);   // else in each channel's menu
        Rc last = meas.r;
        Button cur;
        cur.label = "Cursors";
        cur.r = {meas.r.x1 + 4, meas.r.y0, meas.r.x1 + 66, meas.r.y1};
        cur.act = Act::Cursors;
        cur.on = s.cursors.time || s.cursors.volts;
        cur.tip = "Cursors: two time lines and two voltage lines to drag over the traces; the box reads the times, the gaps and the values";
        if (room && fits(cur.r)) l.buttons.push_back(cur), last = cur.r;   // else "Voltage cursors" in each channel's menu
        Button math;
        math.label = "Math";
        math.r = {last.x1 + 4, last.y0, last.x1 + 52, last.y1};
        math.act = Act::Math;
        math.on = s.math.op != ScopeMath::Op::Off;
        math.tip = "Math: add, subtract, multiply or divide two channels, or show a channel's spectrum (FFT)";
        if (room && last.x1 == cur.r.x1 && fits(math.r)) l.buttons.push_back(math), last = math.r;   // else in each channel's menu
        Button xy;
        xy.label = "XY";
        xy.r = {last.x1 + 4, last.y0, last.x1 + 36, last.y1};
        xy.act = Act::XY;
        xy.on = s.xy.on;
        xy.tip = "XY mode: one channel across and another up, for Lissajous figures, phase and transfer curves";
        if (room && last.x1 == math.r.x1 && fits(xy.r)) l.buttons.push_back(xy), last = xy.r;
        Button glow;   // Act::Math with key "glow": the afterglow's menu
        glow.label = "Afterglow";
        glow.r = {last.x1 + 4, last.y0, last.x1 + 80, last.y1};
        glow.act = Act::Math;
        glow.key = "glow";
        glow.on = s.prefs.afterglow > 0;
        glow.tip = "Afterglow: earlier screens fade out behind the newest, as on an analog scope, so jitter, noise and rare glitches show";
        if (room && last.x1 == xy.r.x1 && fits(glow.r)) l.buttons.push_back(glow), last = glow.r;
        Button ref;   // Act::Math with key "ref": the reference traces' menu
        ref.label = "Ref";
        ref.r = {last.x1 + 4, last.y0, last.x1 + 44, last.y1};
        ref.act = Act::Math;
        ref.key = "ref";
        ref.on = !s.refs.empty();
        ref.tip = "Reference traces: save a channel's screen as Ref A to D and compare later ones with it";
        if (room && last.x1 == glow.r.x1 && fits(ref.r)) l.buttons.push_back(ref), last = ref.r;
        if (room && e.real()) {   // Real mode: the tolerance ghosts
            Button gh;
            gh.label = "Ghosts";
            gh.r = {last.x1 + 4, last.y0, last.x1 + 54, last.y1};
            gh.act = Act::Ghosts;
            gh.on = e.doc().ghosts;
            gh.tip = "Show the spread of real builds: 8 faint traces of the circuit with every R, C and L somewhere in its tolerance";
            if (fits(gh.r)) l.buttons.push_back(gh);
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
