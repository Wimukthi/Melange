// src/app/layout_scope.cpp - the scope's channel bar under the plot: one box per probe, as bench scopes show their
// channels.  The dot at its left shows or hides the trace; the box opens the channel's settings, the wheel over it steps the
// volts per division.  The drawing (render_scope.cpp) writes into the boxes.  The tools of the live view's control row.
#include "render_internal.h"
#include "page.h"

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
    add("Cursors", Act::Cursors, "", s.cursors.time || s.cursors.volts, 62,
        "Lines to drag over the traces that read times and voltages: how long, how far apart, how high");
    add(s.measures.empty() ? "Measure" : "Measure " + std::to_string(s.measures.size()), Act::Measure, "", !s.measures.empty(), s.measures.empty() ? 66.0f : 80.0f,
        "Numbers for a trace: frequency, RMS, rise time, duty cycle and more, with statistics");
    add("XY", Act::XY, "", s.xy.on, 32, "One trace across and another up: phase, Lissajous figures and transfer curves");
    add("Afterglow", Act::Math, "glow", s.prefs.afterglow > 0, 74,
        "Earlier screens fade out behind the newest, as on an analog scope, so jitter, noise and rare glitches show");
    if (e.real())
        add("Ghosts", Act::Ghosts, "", e.doc().ghosts, 54, "Show the spread of real builds: 8 faint traces of the circuit with every R, C and L somewhere in its tolerance");
    return out;
}

void layoutChannels(UiLayout& l, const UiState& s, const Editor& e) {
    const std::vector<std::string> ids = e.probeIds();
    const std::string topic = pageTopic(s, e);   // the box whose settings are open is drawn stronger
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
    const float avail = l.plot.w() - kAddBoxW - gap;   // + Add after the boxes
    const size_t boxes = ids.size() + s.maths.size() + s.refs.size();   // the maths' boxes after the probes', then the references'
    const float w = std::clamp(boxes == 0 ? 0.0f : (avail - gap * static_cast<float>(boxes - 1)) / static_cast<float>(boxes), 54.0f, 190.0f);
    float x = l.plot.x0;
    for (const std::string& id : ids) {
        if (x + w > l.plot.x0 + avail + 1) break;   // more probes than room: the rest keep their settings, unseen here
        Button box;
        box.r = {x, y0, x + w, y1};
        box.act = Act::Channel;
        box.key = id;
        if (topic == "ch:" + id) box.kind = "open";
        box.tip = "Channel " + id + ": click for its settings on the right; the mouse wheel here makes it taller or flatter";
        Button dot;
        dot.r = {x + 3, y0 + 2, x + 19, y1 - 2};
        dot.act = Act::ChannelShow;
        dot.key = id;
        dot.tip = "Show or hide " + id;
        l.buttons.push_back(dot);   // first, so that a click on the dot is the dot's
        l.buttons.push_back(box);
        x += w + gap;
    }
    for (const ScopeMath& m : s.maths) {   // each math trace's and spectrum's box: its settings; the dot shows or hides it
        if (x + w > l.plot.x0 + avail + 1) break;
        const bool fft = m.op == ScopeMath::Op::FFT;
        Button dot, box;
        dot.r = {x + 3, y0 + 2, x + 19, y1 - 2};
        dot.act = box.act = Act::Math;
        dot.key = "mathdot|" + m.name;
        dot.tip = fft ? "Show or hide this spectrum" : "Show or hide " + m.name;
        box.r = {x, y0, x + w, y1};
        box.key = "mathbox|" + m.name;
        if (topic == "math:" + m.name) box.kind = "open";
        box.tip = fft ? "A spectrum: click to choose its trace and window" : m.name + ": click for what it computes; the mouse wheel here makes it taller or flatter";
        l.buttons.push_back(dot);
        l.buttons.push_back(box);
        x += w + gap;
    }
    for (const ScopeRef& r : s.refs) {   // each reference's box: its settings; the dot shows or hides it
        if (x + w > l.plot.x0 + avail + 1) break;
        Button dot, box;
        dot.r = {x + 3, y0 + 2, x + 19, y1 - 2};
        dot.act = box.act = Act::Math;
        dot.key = "refdot|" + r.name;
        dot.tip = "Show or hide " + r.name;
        box.r = {x, y0, x + w, y1};
        box.key = "refbox|" + r.name;
        if (topic == "refs") box.kind = "open";
        box.tip = r.name + ": " + r.probe + " as it was when kept; click for the copies' settings";
        l.buttons.push_back(dot);
        l.buttons.push_back(box);
        x += w + gap;
    }
    addBox(l, x, y0, y1);
}

}  // namespace ohm
