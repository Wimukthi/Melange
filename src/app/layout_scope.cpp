// src/app/layout_scope.cpp - the scope's channel bar under the plot: one box per probe, as bench scopes show their
// channels.  The dot at its left shows or hides the trace; the box opens the channel's menu, the wheel over it steps the
// volts per division.  The drawing (render_scope.cpp) writes into the boxes.
#include "render_internal.h"

#include <algorithm>

namespace ohm {

void layoutChannels(UiLayout& l, const UiState& s, const Editor& e) {
    (void)s;
    const std::vector<std::string> ids = e.probeIds();
    if (ids.empty()) return;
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
