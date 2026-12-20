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
    }
    const float y0 = l.plot.y1 + 5, y1 = y0 + theme::kChannelBarH - 6;
    const float gap = 6;
    const float avail = l.plot.w();
    const float w = std::clamp((avail - gap * static_cast<float>(ids.size() - 1)) / static_cast<float>(ids.size()), 54.0f, 190.0f);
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
}

}  // namespace ohm
