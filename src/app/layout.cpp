// src/app/layout.cpp - the one place that decides positions: layoutUi, fitView, describeHover.
#include "render_internal.h"

#include "editor_internal.h"
#include "../core/sch_analysis.h"
#include "viewer.h"
#include "help_text.h"
#include "overview.h"
#include "palette.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace ohm {

namespace {

/// An estimated character width; the layout has no text measurement, the drawing does.
float charWidth(float fontSize) { return 0.6f * fontSize; }

Button textButton(Rc r, Act act, const char* label, const char* shortcut, bool enabled = true, bool on = false) {
    Button b;
    b.r = r;
    b.act = act;
    b.label = label;
    b.shortcut = shortcut ? shortcut : "";
    b.enabled = enabled;
    b.on = on;
    return b;
}

}  // namespace

PanelTarget panelTarget(const UiState& s, const Editor& e) {
    PanelTarget t;
    const std::vector<int>& sel = e.selectedParts();
    if (sel.size() == 1) t.part = sel[0];
    else if (sel.empty() && e.selectedWires().empty() && tabShown(s, Tab::Results) && s.analysis >= 0 &&
             s.analysis < static_cast<int>(e.doc().analyses.size()))
        t.analysis = s.analysis;
    return t;
}

std::vector<Field> panelFields(const UiState& s, const Editor& e) {
    const PanelTarget t = panelTarget(s, e);
    if (t.part >= 0) return e.fields(t.part);
    if (t.analysis >= 0) return e.analysisFields(t.analysis);
    return {};
}

const SimRun* shownRun(const UiState& s, const std::vector<SimRun>& runs) {
    const SimRun* first = nullptr;
    for (auto it = runs.rbegin(); it != runs.rend(); ++it)
        if (it->analysis == s.analysis && s.analysis >= 0) {
            if (!it->live || !it->running) return &*it;
            if (first == nullptr) first = &*it;   // following the circuit: the last result stays until this one is done
        }
    return first;
}

UiLayout layoutUi(const UiState& s, const Editor& e, const Engine& g) {
    UiLayout l;
    const float w = std::max(s.w, 480.0f), h = std::max(s.h, 360.0f);
    l.toolbar = {0, 0, w, theme::kToolbarH};
    l.status = {0, h - theme::kStatusH, w, h};
    // The panels around the drawing, or in windows of their own (layout_dock.cpp).
    const DockGeom dg = dockGeom(s);
    l.palette = dg.palette;
    l.props = dg.props;
    l.scope = dg.scope;
    l.canvas = dg.canvas;
    l.paletteList = {l.palette.x0, l.palette.y0 + theme::kPanelHeadH, l.palette.x1, l.palette.y1};
    const bool scopeFloat = s.docks.floating(Surface::Scope), propsFloat = s.docks.floating(Surface::Props);

    // The scope controls, right-aligned in the scope header.  "+" gives more seconds per
    // division, "-" less; their tips and the status bar explain them.
    const Rc& sh = l.scope;
    // A narrow scope (docked left or right) has two rows in its header: the time base and the trigger above, the tabs below.
    const float headH = sh.w() < 1250 ? 2 * theme::kScopeHeaderH : theme::kScopeHeaderH;   // under 1250: Measure, Cursors, FFT and Math need a row
    l.scopeHead = headH;
    const float hdrY = sh.y0 + headH - theme::kScopeHeaderH + 1, hdrH = theme::kScopeHeaderH - 2;
    float x = sh.x1 - 8;
    auto place = [&](float width) {
        x -= width;
        return Rc{x, hdrY, x + width, hdrY + hdrH};
    };
    {
        const Rc d = place(scopeFloat ? 50.0f : 64.0f);
        l.buttons.push_back(textButton(d, Act::DetachScope, scopeFloat ? "Dock" : "Undock", ""));
        l.buttons.back().tip = scopeFloat ? "Put this panel back where it was docked (or drag its header onto a marker)"
                                          : "Move this panel into a window of its own (or drag its header)";
        place(6);
        int bad = 0;
        for (const LogEntry& m : s.checks) bad += m.kind != LogEntry::Kind::Info;
        for (const LogEntry& m : s.log) bad += m.kind != LogEntry::Kind::Info;
        const std::string ml = bad > 0 ? "Messages " + std::to_string(std::min(bad, 999)) : "Messages";
        // The tabs of this panel (Docks::moved: those in the other); drag one out, or right-click it, to move it.
        const auto here = [&](Tab t) { return (s.docks.moved & tabBit(t)) == 0; };
        const char* drag = s.docks.swapped ? "; drag it to the scope panel to move it back" : "; drag it out to put it beside the scope or anywhere else";
        const auto split = [&](Tab t, const char* name) {   // the icon after the tab: one click, beside the scope or back
            Button b;
            b.r = place(20);
            b.act = Act::Math;
            b.key = "split|" + std::to_string(static_cast<int>(t));
            b.tip = s.docks.swapped ? std::string("Put ") + name + " back in the scope panel" : std::string("Show ") + name + " beside the scope (or drag its tab where you want it)";
            l.buttons.push_back(b);
        };
        if (here(Tab::Messages)) {
            split(Tab::Messages, "Messages");
            const Rc mb = place(bad > 0 ? 100.0f : 76.0f);
            l.buttons.push_back(textButton(mb, Act::TabMessages, ml.c_str(), ""));
            l.buttons.back().on = s.tab == Tab::Messages;
            l.buttons.back().tip = std::string("Show the errors and warnings of the runs, the files, the library and the circuit") + drag;
        }
        if (here(Tab::Results)) {
            split(Tab::Results, "Results");
            const Rc r = place(62);
            l.buttons.push_back(textButton(r, Act::TabResults, "Results", ""));
            l.buttons.back().on = s.tab == Tab::Results;
            l.buttons.back().tip = std::string("Show the analyses and their results (Simulate menu)") + drag;
        }
        if (here(Tab::Scope)) {
            const Rc c = place(50);
            l.buttons.push_back(textButton(c, Act::TabScope, "Scope", ""));
            l.buttons.back().on = s.tab == Tab::Scope;
            l.buttons.back().tip = "Show the scope";
        }
    }
    float signalsY = 0;   // Results tab: where the list of the shown run's signals starts
    if (s.tab == Tab::Results) {
        const bool chosen = s.analysis >= 0 && s.analysis < static_cast<int>(e.doc().analyses.size());
        const Rc rm = place(64);
        l.buttons.push_back(textButton(rm, Act::RemoveAnalysis, "Remove", "", chosen));
        l.buttons.back().tip = "Remove the chosen analysis from the circuit";
        const Rc c = place(56);
        l.buttons.push_back(textButton(c, Act::CancelAnalysis, "Cancel", "", s.analysesRunning));
        l.buttons.back().tip = "Stop the analyses that are running";
        const Rc r = place(40);
        l.buttons.push_back(textButton(r, Act::RunAnalysis, "Run", "", chosen));
        l.buttons.back().tip = "Run the chosen analysis";
        // The column of analyses, one row each.
        l.list = {sh.x0 + 6, sh.y0 + headH + 4, sh.x0 + 236, sh.y1 - 6};
        float y = l.list.y0;
        // With a plot shown the analyses leave room below them for its signals.
        const float lastY = !viewerShown(s.view) ? l.list.y1 : std::max(l.list.y0 + 52, l.list.y0 + l.list.h() * 0.4f);
        for (size_t k = 0; k < e.doc().analyses.size() && y + 24 <= lastY; ++k, y += 26) {
            Button b;
            b.r = {l.list.x0, y, l.list.x1, y + 24};
            b.act = Act::PickAnalysis;
            b.key = std::to_string(k);
            b.label = analysisSummary(e.doc().analyses[k]);
            b.on = static_cast<int>(k) == s.analysis;
            b.tip = "Show this analysis: its settings in the properties, its newest result here";
            l.buttons.push_back(b);
        }
        signalsY = y + 4;
    } else if (s.tab != Tab::Messages) {
        const Rc p = place(52);
        l.buttons.push_back(textButton(p, Act::Pause, "Pause", ""));
        l.buttons.back().on = s.scopePaused;
        l.buttons.back().tip = "Pause the scope";
        const Rc f = place(28);
        l.buttons.push_back(textButton(f, Act::Slower, "+", ""));
        l.buttons.back().tip = "More time per division";
        const Rc sl = place(28);
        l.buttons.push_back(textButton(sl, Act::Faster, "-", ""));
        l.buttons.back().tip = "Less time per division";
    }

    // The splitters: one at the inner edge of each side that has panels.
    for (const DockGeom::Split& sp : dg.splits) {
        Button b;
        b.r = sp.r;
        b.act = Act::Splitter;
        b.key = dockName(sp.side);
        b.tip = sp.side == Dock::Top || sp.side == Dock::Bottom ? "Drag to resize the scope" : "Drag to resize the panels on this side";
        l.buttons.push_back(b);
    }

    // The toolbar buttons.  No shortcut text on the buttons themselves: the status bar shows the
    // tip and the shortcut of the button under the mouse.
    {
        float bx = 10;
        const float by = theme::kToolbarH / 2 - 15, bh = 30;
        // Too narrow a window for the names: icons only, the name first in the tip.
        constexpr int kChars = 64;   // the names' letters (Ideal or Real: 5), New ... Find part
        const bool iconsOnly = 10 + 11 * 48 + 24 + charWidth(theme::kFont) * kChars + 34 > w;
        auto tb = [&](const char* label, Act act, const char* shortcut, const char* tip, bool enabled = true,
                      bool on = false) {
            const float bw = iconsOnly ? 34 : 42 + charWidth(theme::kFont) * static_cast<float>(std::string(label).size());
            l.buttons.push_back(textButton(Rc{bx, by, bx + bw, by + bh}, act, iconsOnly ? "" : label, shortcut, enabled, on));
            l.buttons.back().tip = iconsOnly ? std::string(label) + ": " + tip : tip;
            bx += bw + 6;
        };
        tb("New", Act::New, "Ctrl+N", "New circuit");
        tb("Open", Act::Open, "Ctrl+O", "Open a circuit: from Melange, KiCad or LTspice, or a SPICE netlist");
        tb("Save", Act::Save, "Ctrl+S", "Save the circuit");
        bx += 8;
        tb("Undo", Act::Undo, "Ctrl+Z", "Undo", e.canUndo());
        tb("Redo", Act::Redo, "Ctrl+Y", "Redo", e.canRedo());
        bx += 8;
        tb(g.running() ? "Stop" : "Run", Act::Run, "",
           g.running() ? "Stop the simulation" : "Run the simulation", true, g.running());
        tb("Restart", Act::Restart, "", "Restart the simulation");
        tb(e.real() ? "Real" : "Ideal", Act::RealMode, "",
           e.real() ? "Real parts: their ESR, ESL, leakage and source resistance are in the simulation; click for ideal parts"
                    : "Ideal parts; click to simulate real ones, with their ESR, ESL, leakage and source resistance", true, e.real());
        tb("Analyze", Act::Math, "", "Analyze the circuit: a transient, an AC sweep, a spectrum (FFT) and more; each runs at once and shows its result");
        l.buttons.back().key = "analyze";
        bx += 8;
        tb("Fit", Act::Fit, "F", "Fit the view");
        tb("Find part", Act::FindPart, "Ctrl+F", "Search the parts and the library's models");
    }

    // The palette: its groups, folded or not, in two columns; it scrolls.
    layoutPalette(l, s);

    // In a sheet: the way to it, from the main drawing, over the canvas's corner.
    if (const std::vector<std::string> ids = e.path(), names = e.pathSheets(); !ids.empty()) {
        float bx = l.canvas.x0 + 10;
        for (size_t k = 0; k <= ids.size(); ++k) {
            const std::string label = k == 0 ? std::string("Main drawing") : ids[k - 1] + "  " + names[k - 1];
            const float bw = 22 + charWidth(theme::kFont) * static_cast<float>(label.size());
            Button b = textButton({bx, l.canvas.y0 + 10, bx + bw, l.canvas.y0 + 36}, Act::GoSheet, label.c_str(), "", true, k == ids.size());
            b.key = std::to_string(k);
            b.tip = k == ids.size() ? "The sheet shown here (Backspace leaves it)" : "Go up to this drawing";
            l.buttons.push_back(b);
            bx += bw + 6;
        }
    }

    // The properties: one row of 34 for each field of the selected part or the chosen analysis.
    {
        const std::vector<Field> fs = panelFields(s, e);
        float y = l.props.y0 + 30;
        std::string type;
        if (const PanelTarget t = panelTarget(s, e); t.part >= 0) type = e.doc().parts[static_cast<size_t>(t.part)].comp.type;
        else if (t.analysis >= 0) type = analysisKeyword(e.doc().analyses[static_cast<size_t>(t.analysis)].type);
        for (const Field& f : fs) {
            Button b;
            b.r = {l.props.x0 + 8, y, l.props.x1 - 8, y + theme::kFieldRowH - 4};
            b.act = Act::Field;
            b.key = f.key;
            b.label = f.label;
            l.buttons.push_back(b);
            l.buttons.back().tip = f.choice ? "Click to change it (or turn the mouse wheel over it)" : fieldHint(f.key, f.unit, type);
            y += theme::kFieldRowH;
        }
        if (const PanelTarget t = panelTarget(s, e); t.part >= 0) {
            const Part& q = e.doc().parts[static_cast<size_t>(t.part)];
            if (q.type == Part::Type::Component && (q.comp.type == "V" || q.comp.type == "I")) {
                l.buttons.push_back(textButton({l.props.x0 + 8, y + 4, l.props.x1 - 8, y + 34}, Act::EditSource, "Edit waveform", ""));
                l.buttons.back().tip = "Edit the waveform with a preview of it (or double-click the source)";
            }
        }
        for (const OverviewRow& r : overviewRows(s, e, g, l.props)) {   // the overview's rows, or those below the fields
            if (r.kind != OverviewRow::Kind::Row) continue;
            Button b;
            b.r = r.r;
            b.act = Act::Overview;
            b.key = r.key;
            b.label = narrow(r.text);
            b.shortcut = narrow(r.value);
            b.on = r.key[0] == 'm' && r.key != "messages";
            b.kind = r.tone == LogEntry::Kind::Error ? "e" : "w";
            b.tip = r.key == "messages" ? "Show every problem in the Messages tab"
                    : r.key == "do:run" ? "Run this analysis with the settings above"
                    : r.key == "do:cancel" ? "Stop the run"
                    : r.key == "do:spectrum" ? "The frequencies in this run, as a plot of its own"
                    : r.key == "do:step" ? "One curve for each of several values of a part, or for several temperatures"
                    : r.key == "do:mc" ? "Many builds with every part somewhere in its tolerance: what a batch of real boards would do"
                    : r.key == "do:hist" ? "How many builds give which value: a bar chart of one figure"
                    : r.key == "do:reseed" ? "Draws the values by chance again; the same circuit file always gives the same builds"
                    : r.key == "do:unstep" ? "Back to one run, with the values of the drawing"
                    : r.key == "do:fit" ? "Show the whole sweep and every value"
                    : r.key == "do:csv" ? "Save what the plot shows as a table for a spreadsheet"
                    : r.key[0] == 'm' ? "Show where it is" : r.key[0] == 'p' ? "Select this probe" : "Show this analysis in the Results tab";
            l.buttons.push_back(b);
        }
        Button d = textButton({l.props.x1 - (propsFloat ? 58 : 72), l.props.y1 - 30, l.props.x1 - 8, l.props.y1 - 8}, Act::DetachProps,
                              propsFloat ? "Dock" : "Undock", "");
        d.tip = propsFloat ? "Put the properties back where they were docked (or drag their header onto a marker)"
                           : "Move the properties into a window of their own (or drag their header)";
        l.buttons.push_back(d);
    }

    // The plot: the 10 x 8 grid fills the scope panel except the readouts' column on the right
    // and a small margin; the divisions need not be square.
    if (s.tab == Tab::Scope) {
        const float headerH = headH;
        const float colW = theme::scopeReadoutWidth(sh.w());
        l.plot = {sh.x0 + 6, sh.y0 + headerH, sh.x1 - colW - 6, sh.y1 - 6 - theme::kChannelBarH - measureTableH(s)};
        if (s.math.op == ScopeMath::Op::FFT && l.plot.h() > 160) {   // the spectrum's pane on top, its axis labels between
            l.fft = {l.plot.x0, l.plot.y0, l.plot.x1, l.plot.y0 + std::floor(l.plot.h() * 0.45f)};
            l.plot.y0 = l.fft.y1 + 18;
        }
        layoutChannels(l, s, e, g);
    } else if (s.tab == Tab::Messages) {
        const Rc cb = place(54);
        l.buttons.push_back(textButton(cb, Act::ClearMessages, "Clear", "", !s.log.empty()));
        l.buttons.back().tip = "Forget the log (what is wrong with the circuit now stays)";
        l.plot = {sh.x0 + 6, sh.y0 + headH + 4, sh.x1 - 6, sh.y1 - 6};
        layoutMessages(l, s, e);
    } else {
        l.plot = {l.list.x1 + 8, sh.y0 + headH + 4, sh.x1 - 8, sh.y1 - 6};
        layoutViewer(l, s, signalsY);
    }

    // Last, so that every button over them comes first: the panels' headers, which drag the panels about.
    for (const Surface p : kPanels) {   // the second panel's is its own, laid out while it plays the scope panel
        if (p == Surface::Tabs) continue;
        const Rc r = p == Surface::Palette ? l.palette : p == Surface::Scope ? l.scope : l.props;
        Button b;
        b.r = {r.x0, r.y0, r.x1, r.y0 + (p == Surface::Scope ? headH : theme::kPanelHeadH)};
        b.act = Act::PanelGrip;
        b.key = panelName(p);
        b.tip = "Drag to move this panel: onto a marker to dock it there, anywhere else for a window of its own";
        l.buttons.push_back(b);
    }
    return l;
}

}  // namespace ohm
