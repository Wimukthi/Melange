// src/app/layout_viewer.cpp - the tools of an analysis's plot, in the control row (layout_frame.cpp).
#include "viewer.h"

#include <algorithm>

namespace ohm {

namespace {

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
    add(out, 64, Act::ViewFit, "Auto set", "Show the whole run, every trace on a scale that fits it (or double-click the plot)");
    add(out, 64, Act::ViewCursors, "Cursors", "Two lines to drag over the traces: the values at each and the difference (a click moves A)", v.cursors);
    add(out, 50, Act::ViewLogX, "Log X", "A logarithmic x axis", v.logX);
    add(out, 50, Act::ViewLogY, "Log Y", "A logarithmic y axis for the chosen pane", p.logY);
    if (v.complex) {
        const YPart part = p.part == YPart::Value ? YPart::Db : p.part;
        add(out, 104, Act::ViewPart, std::string("Shows ") + partName(part) + " \xE2\x96\xBE", "What the chosen pane shows: dB, phase, magnitude, real or imaginary part");
    }
    add(out, 54, Act::AddPane, "+ Pane", "Another plot below with a scale of its own: what you then add goes there", false, v.panes.size() < 6);
    add(out, 54, Act::RemovePane, "- Pane", "Remove the chosen pane", false, v.panes.size() > 1);
    add(out, 44, Act::ExportCsv, "CSV", "Save what is shown as CSV: the x range shown, every trace");
    return out;
}

}  // namespace ohm
