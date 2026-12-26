// src/app/layout.cpp - the one place that decides positions: layoutUi, fitView, describeHover.
#include "render_internal.h"

#include "editor_internal.h"
#include "../core/sch_analysis.h"
#include "viewer.h"
#include "help_text.h"
#include "overview.h"
#include "page.h"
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
    if (!pageTopic(s, e).empty()) return t;   // the settings of what was clicked in the bottom panel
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
    if (t.analysis < 0) return {};
    std::vector<Field> fs = e.analysisFields(t.analysis);   // without the part to step when Repeat it says once or real builds
    const Analysis& a = e.doc().analyses[static_cast<size_t>(t.analysis)];
    if (a.step.part.empty() || spreads(a)) std::erase_if(fs, [](const Field& f) { return f.key == "step"; });
    return fs;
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
    const bool propsFloat = s.docks.floating(Surface::Props);

    layoutFrame(l, s, e, g);   // the bottom panel: tabs, controls, plot, trace boxes (layout_frame.cpp)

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
        tb("Open", Act::Open, "Ctrl+O", "Open a circuit: from Melange, KiCad or LTspice, a SPICE netlist, or an Arduino sketch");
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
        const PanelRows rows = panelRows(s, e, l.props);
        const float y = rows.end;
        size_t at = 0;
        std::string type;
        if (const PanelTarget t = panelTarget(s, e); t.part >= 0) type = e.doc().parts[static_cast<size_t>(t.part)].comp.type;
        else if (t.analysis >= 0) type = analysisKeyword(e.doc().analyses[static_cast<size_t>(t.analysis)].type);
        for (const Field& f : fs) {
            Button b;
            b.r = rows.fields[at++];
            b.act = Act::Field;
            b.key = f.key;
            b.label = f.label;
            l.buttons.push_back(b);
            l.buttons.back().tip = f.choice ? "Click for the list of choices (or turn the mouse wheel over it)" : fieldHint(f.key, f.unit, type);
        }
        if (const PanelTarget t = panelTarget(s, e); t.part >= 0) {
            const Part& q = e.doc().parts[static_cast<size_t>(t.part)];
            if (q.type == Part::Type::Component && (q.comp.type == "V" || q.comp.type == "I")) {
                l.buttons.push_back(textButton({l.props.x0 + 8, y + 4, l.props.x1 - 8, y + 34}, Act::EditSource, "Edit waveform", ""));
                l.buttons.back().tip = "Edit the waveform with a preview of it (or double-click the source)";
            }
        }
        std::vector<PageItem> items = pageOf(s, e, g, l.props, false).items;
        items.insert(items.end(), rows.items.begin(), rows.items.end());
        for (const PageItem& it : items) {
            if (it.cmd.empty() && it.tip.empty()) continue;
            Button b;
            b.r = it.r;
            b.act = Act::Page;
            b.kind = "item";   // drawn by the page (render_page.cpp)
            b.key = it.cmd;
            b.label = it.text;
            b.tip = it.tip;
            b.on = it.on;
            b.enabled = it.enabled;
            l.buttons.push_back(b);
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
                    : r.key == "do:hist" ? "How many builds give which value: a bar chart of one figure"
                    : r.key == "do:reseed" ? "Draws the values by chance again; the same circuit file always gives the same builds"
                    : r.key == "do:fit" ? "Show the whole sweep and every value"
                    : r.key == "do:csv" ? "Save what the plot shows as a table for a spreadsheet"
                    : r.key.rfind("ai:", 0) == 0 ? "Opens the AI's page here; nothing is sent before you say so"
                    : r.key[0] == 'm' ? "Show where it is" : r.key[0] == 'p' ? "Select this probe" : "Show this analysis";
            l.buttons.push_back(b);
        }
        Button d = textButton({l.props.x1 - (propsFloat ? 58 : 72), l.props.y1 - 30, l.props.x1 - 8, l.props.y1 - 8}, Act::DetachProps,
                              propsFloat ? "Dock" : "Undock", "");
        d.tip = propsFloat ? "Put the properties back where they were docked (or drag their header onto a marker)"
                           : "Move the properties into a window of their own (or drag their header)";
        l.buttons.push_back(d);
    }

    Button all = textButton({l.palette.x1 - 80, l.palette.y0 + 4, l.palette.x1 - 8, l.palette.y0 + 24}, Act::ExploreParts, "Browse all", "Ctrl+L");
    all.tip = "The parts explorer: every part of the library by its kind, with its figures";
    l.buttons.push_back(all);
    // Last, so that every button over them comes first: the panels' headers, which drag the panels about.
    for (const Surface p : kPanels) {   // the second panel's is its own, laid out while it plays the scope panel
        if (p == Surface::Tabs) continue;
        const Rc r = p == Surface::Palette ? l.palette : p == Surface::Scope ? l.scope : l.props;
        Button b;
        b.r = {r.x0, r.y0, r.x1, r.y0 + (p == Surface::Scope ? l.scopeHead : theme::kPanelHeadH)};
        b.act = Act::PanelGrip;
        b.key = panelName(p);
        b.tip = "Drag to move this panel: onto a marker to dock it there, anywhere else for a window of its own";
        l.buttons.push_back(b);
    }
    return l;
}

}  // namespace ohm
