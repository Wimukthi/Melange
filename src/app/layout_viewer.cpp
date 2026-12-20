// src/app/layout_viewer.cpp - where the waveform viewer's buttons and its list of signals are (viewer.h layoutViewer).
#include "viewer.h"

#include <algorithm>

namespace ohm {

namespace {

constexpr float kRowH = 18;

void add(std::vector<Button>& out, float w, Act act, const std::string& label, const char* tip, bool on = false, bool enabled = true) {
    Button b;
    b.r = { 0, 0, w, 0 };
    b.act = act;
    b.label = label;
    b.tip = tip;
    b.on = on;
    b.enabled = enabled;
    out.push_back(b);
}

}  // namespace

std::vector<Button> viewerTools(const UiState& s) {
    const Viewer& v = s.view;
    std::vector<Button> out;
    if (v.panes.empty()) return out;
    const Pane& p = v.panes[static_cast<size_t>(std::clamp(v.active, 0, static_cast<int>(v.panes.size()) - 1))];
    add(out, 38, Act::ViewFit, "Fit", "Show all of the sweep and every value (or double-click the plot)");
    add(out, 64, Act::ViewCursors, "Cursors", "Two cursors and their difference: left click moves A, right click B, or drag them", v.cursors);
    add(out, 50, Act::ViewLogX, "Log X", "A logarithmic x axis", v.logX);
    add(out, 50, Act::ViewLogY, "Log Y", "A logarithmic y axis for the chosen pane", p.logY);
    if (v.complex) {
        const YPart part = p.part == YPart::Value ? YPart::Db : p.part;
        add(out, 62, Act::ViewPart, partName(part), "What the chosen pane shows: dB, phase, magnitude, real or imaginary part");
    }
    add(out, 52, Act::ViewProbe, "Probe", "Click a net in the schematic for its voltage, a part for its current; drag from one net to another for the difference (Esc ends)", v.probing);
    add(out, 50, Act::AddMath, "Math", "A trace computed from others, such as v(P1)/v(P2) or v(P1)*i(R1)");
    add(out, 54, Act::AddPane, "+ Pane", "Another pane below: the signals you then click go there", false, v.panes.size() < 6);
    add(out, 54, Act::RemovePane, "- Pane", "Remove the chosen pane", false, v.panes.size() > 1);
    add(out, 44, Act::ExportCsv, "CSV", "Save what is shown as CSV: the x range shown, every trace");
    return out;
}

void layoutViewer(UiLayout& l, const UiState& s, float listY) {
    const Viewer& v = s.view;
    if (!viewerShown(v)) return;
    const ViewerGeom g = viewerGeom(v, l.plot);
    const size_t active = static_cast<size_t>(std::clamp(v.active, 0, static_cast<int>(v.panes.size()) - 1));
    const Pane& p = v.panes[active];
    // The tools in the strip while they fit inside it; the rest in More's menu (Act::Math key vmore:N).
    const std::vector<Button> tools = viewerTools(s);
    constexpr float kMoreW = 58;
    const float right = std::min(g.strip.x1, l.scope.x1 - 6);
    float x = g.strip.x0;
    size_t shown = 0;
    for (; shown < tools.size(); ++shown) {
        const float w = tools[shown].r.w(), need = w + (shown + 1 == tools.size() ? 0.0f : 4 + kMoreW);
        if (x + need > right) break;
        Button b = tools[shown];
        b.r = { x, g.strip.y0, x + w, g.strip.y1 };
        l.buttons.push_back(b);
        x += w + 4;
    }
    if (shown < tools.size()) {
        Button more;
        more.r = { x, g.strip.y0, x + kMoreW, g.strip.y1 };
        more.act = Act::Math;
        more.key = "vmore:" + std::to_string(shown);
        more.label = "More \xE2\x96\xBE";
        more.tip = "More of the viewer's tools:";
        for (size_t k = shown; k < tools.size(); ++k) more.tip += (k == shown ? " " : ", ") + tools[k].label, more.on = more.on || tools[k].on;
        l.buttons.push_back(more);
    }

    // The signals, below the analyses; the wheel scrolls them.
    if (listY <= 0 || listY + kRowH * 2 > l.list.y1) return;
    l.signals = { l.list.x0, listY + kRowH, l.list.x1, l.list.y1 };
    const int rows = std::max(1, static_cast<int>(l.signals.h() / kRowH));
    const int n = static_cast<int>(v.names.size());
    const int top = std::clamp(v.listTop, 0, std::max(0, n - rows));
    float y = l.signals.y0;
    for (int k = top; k < n && y + kRowH <= l.signals.y1 + 0.5f; ++k, y += kRowH) {
        Button b;
        b.r = { l.signals.x0, y, l.signals.x1, y + kRowH - 1 };
        b.act = Act::ToggleTrace;
        b.key = v.names[static_cast<size_t>(k)];
        b.label = b.key;
        b.on = std::find(p.signals.begin(), p.signals.end(), b.key) != p.signals.end();
        b.tip = "Show or hide this signal in the chosen pane";
        l.buttons.push_back(b);
    }
}

}  // namespace ohm
