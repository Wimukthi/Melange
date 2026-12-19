// src/app/layout.cpp - the one place that decides positions: layoutUi, fitView, describeHover.
#include "render_internal.h"

#include "editor_internal.h"
#include "../core/sch_analysis.h"
#include "viewer.h"
#include "help_text.h"

#include <algorithm>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace ohm {

namespace {

/// A palette entry: what it does, which type it places, and how it is labelled.
struct PaletteEntry {
    Act act;
    std::string kind;
    const char* name;
    const char* key;
};

/// The palette: Select and Wire, then every part type of the table in its order with its short
/// name and key, then the two markers.  A type the table gains appears here without a change.
const std::vector<PaletteEntry>& palette() {
    static const std::map<std::string, const char*> kNames = {
        {"R", "Resistor"},   {"C", "Capacitor"},  {"L", "Inductor"},  {"V", "Volt source"},
        {"I", "Curr source"}, {"D", "Diode"},      {"NPN", "NPN"},     {"PNP", "PNP"},
        {"NMOS", "NMOS"},    {"PMOS", "PMOS"},     {"NJFET", "N-JFET"}, {"PJFET", "P-JFET"}, {"E", "VCVS (E)"}, {"G", "VCCS (G)"}, {"F", "CCCS (F)"}, {"H", "CCVS (H)"}, {"K", "Coupling (K)"}, {"B", "Behavioural (B)"}, {"OpAmp", "Op-amp"},  {"Switch", "Switch"}, {"Gate", "Logic gate"}, {"DFF", "D flip-flop"}, {"JKFF", "JK flip-flop"}, {"Clock", "Clock"}, {"PWM", "PWM"}, {"MCU", "Micro (MCU)"}, {"X", "Subcircuit"}};
    static const std::map<std::string, const char*> kKeys = {
        {"R", "R"}, {"C", "C"}, {"L", "L"}, {"V", "V"}, {"I", "I"}, {"D", "D"},
        {"NPN", "N"}, {"PNP", "P"}, {"NMOS", "M"}, {"PMOS", "K"}, {"NJFET", "J"}, {"E", "E"}, {"H", "H"}, {"K", "X"}, {"B", "B"}, {"OpAmp", "O"}, {"Switch", "S"}, {"X", "U"}};
    static const std::vector<PaletteEntry> entries = [] {
        std::vector<PaletteEntry> out;
        out.push_back({Act::Select, "R", "Select", "Esc"});
        out.push_back({Act::Wire, "R", "Wire", "W"});
        for (const TypeInfo& ti : partTypes()) {
            if (!ti.palette) continue;
            const auto name = kNames.find(ti.name);
            const auto key = kKeys.find(ti.name);
            out.push_back({Act::PlaceKind, ti.name, name == kNames.end() ? ti.title.c_str() : name->second,
                           key == kKeys.end() ? "" : key->second});
        }
        out.push_back({Act::PlaceGround, "", "Ground", "G"});
        out.push_back({Act::PlaceProbe, "", "Probe", "T"});
        out.push_back({Act::PlaceLabel, "", "Net label", "A"});
        out.push_back({Act::PlaceNote, "", "Text", "Q"});
        out.push_back({Act::WireBus, "", "Bus", "Y"});
        out.push_back({Act::PlaceSheet, "X", "Sheet", ""});
        out.push_back({Act::PlacePort, "", "Port", "Z"});
        return out;
    }();
    return entries;
}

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
    else if (sel.empty() && e.selectedWires().empty() && s.tab == Tab::Results && s.analysis >= 0 &&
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
    for (auto it = runs.rbegin(); it != runs.rend(); ++it)
        if (it->analysis == s.analysis && s.analysis >= 0) return &*it;
    return nullptr;
}

UiLayout layoutUi(const UiState& s, const Editor& e, const Engine& g) {
    UiLayout l;
    const float w = std::max(s.w, 480.0f), h = std::max(s.h, 360.0f);
    l.toolbar = {0, 0, w, theme::kToolbarH};
    l.status = {0, h - theme::kStatusH, w, h};
    l.palette = {0, theme::kToolbarH, theme::kPaletteW, h - theme::kStatusH};
    l.props = s.propsFloat ? surfaceRect(s, Surface::Props) : Rc{w - theme::kPropsW, theme::kToolbarH, w, h - theme::kStatusH};

    // The area between palette and properties, split by the splitter into canvas and scope; a detached scope leaves
    // all of it to the canvas, and detached properties give their column to it.
    const float mx0 = theme::kPaletteW, mx1 = s.propsFloat ? w : w - theme::kPropsW;
    const float midY0 = theme::kToolbarH, midY1 = h - theme::kStatusH;
    const float share = std::clamp(s.scopeShare, 0.15f, 0.7f);
    float scopeH = std::clamp(share * (midY1 - midY0), 70.0f, (midY1 - midY0) - 40.0f);
    const float splitY = midY1 - scopeH;
    if (s.scopeFloat) {
        l.scope = surfaceRect(s, Surface::Scope);
        l.canvas = {mx0, midY0, mx1, midY1};
    } else {
        l.scope = {mx0, splitY, mx1, midY1};
        l.canvas = {mx0, midY0, mx1, splitY - theme::kSplitterH / 2};
        if (l.canvas.h() < 40) l.canvas = {mx0, midY0, mx1, midY0 + 40};
    }

    // The scope controls, right-aligned in the scope header.  "+" gives more seconds per
    // division, "-" less; their tips and the status bar explain them.
    const Rc& sh = l.scope;
    const float hdrY = sh.y0 + 1, hdrH = theme::kScopeHeaderH - 2;
    float x = sh.x1 - 8;
    auto place = [&](float width) {
        x -= width;
        return Rc{x, hdrY, x + width, hdrY + hdrH};
    };
    {
        const Rc d = place(s.scopeFloat ? 50.0f : 64.0f);
        l.buttons.push_back(textButton(d, Act::DetachScope, s.scopeFloat ? "Dock" : "Undock", ""));
        l.buttons.back().tip = s.scopeFloat ? "Put this panel back below the drawing" : "Move this panel into a window of its own (another monitor)";
        place(6);
        int bad = 0;
        for (const LogEntry& m : s.checks) bad += m.kind != LogEntry::Kind::Info;
        for (const LogEntry& m : s.log) bad += m.kind != LogEntry::Kind::Info;
        const std::string ml = bad > 0 ? "Messages " + std::to_string(std::min(bad, 999)) : "Messages";
        const Rc mb = place(bad > 0 ? 100.0f : 76.0f);
        l.buttons.push_back(textButton(mb, Act::TabMessages, ml.c_str(), ""));
        l.buttons.back().on = s.tab == Tab::Messages;
        l.buttons.back().tip = "Show the errors and warnings of the runs, the files, the library and the circuit";
        const Rc r = place(62);
        l.buttons.push_back(textButton(r, Act::TabResults, "Results", ""));
        l.buttons.back().on = s.tab == Tab::Results;
        l.buttons.back().tip = "Show the analyses and their results (Simulate menu)";
        const Rc b = place(46);
        l.buttons.push_back(textButton(b, Act::TabBode, "Bode", ""));
        l.buttons.back().on = s.tab == Tab::Bode;
        l.buttons.back().tip = "Show the Bode plot";
        const Rc c = place(50);
        l.buttons.push_back(textButton(c, Act::TabScope, "Scope", ""));
        l.buttons.back().on = s.tab == Tab::Scope;
        l.buttons.back().tip = "Show the scope";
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
        l.list = {sh.x0 + 6, sh.y0 + theme::kScopeHeaderH + 4, sh.x0 + 236, sh.y1 - 6};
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

    // The splitter handle.
    if (!s.scopeFloat) {
        Button b;
        b.r = {mx0, splitY - theme::kSplitterH / 2, mx1, splitY + theme::kSplitterH / 2};
        b.act = Act::Splitter;
        b.tip = "Drag to resize the scope";
        l.buttons.push_back(b);
    }

    // The toolbar buttons.  No shortcut text on the buttons themselves: the status bar shows the
    // tip and the shortcut of the button under the mouse.
    {
        float bx = 10;
        const float by = theme::kToolbarH / 2 - 15, bh = 30;
        auto tb = [&](const char* label, Act act, const char* shortcut, const char* tip, bool enabled = true,
                      bool on = false) {
            const float bw = 42 + charWidth(theme::kFont) * static_cast<float>(std::string(label).size());
            l.buttons.push_back(textButton(Rc{bx, by, bx + bw, by + bh}, act, label, shortcut, enabled, on));
            l.buttons.back().tip = tip;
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
        bx += 8;
        tb("Fit", Act::Fit, "F", "Fit the view");
        tb("Find part", Act::FindPart, "Ctrl+F", "Search the parts and the library's models");
    }

    // The palette: two columns, each entry with symbol, name and key.
    {
        const std::vector<PaletteEntry>& kPalette = palette();
        const float cellW = theme::kPaletteW / 2, cellH = std::clamp(l.palette.h() / static_cast<float>((kPalette.size() + 1) / 2), 40.0f, 54.0f);
        for (size_t i = 0; i < kPalette.size(); ++i) {
            const PaletteEntry& pe = kPalette[i];
            const int col = static_cast<int>(i) % 2, row = static_cast<int>(i) / 2;
            Button b;
            b.r = {l.palette.x0 + col * cellW, l.palette.y0 + row * cellH,
                   l.palette.x0 + (col + 1) * cellW, l.palette.y0 + (row + 1) * cellH};
            b.act = pe.act;
            b.kind = pe.kind;
            b.label = pe.name;
            b.key = b.shortcut = pe.key;
            b.tip = placeTip(pe.act, pe.kind);
            const bool sheet = s.placeModel.rfind("sheet:", 0) == 0;
            b.on = (pe.act == Act::Select && s.mode == Mode::Select) ||
                   (pe.act == Act::Wire && s.mode == Mode::Wire && !s.wireBus) || (pe.act == Act::WireBus && s.mode == Mode::Wire && s.wireBus) ||
                   (pe.act == Act::PlaceKind && s.mode == Mode::Place && s.placeType == Part::Type::Component && s.placeKind == pe.kind && !sheet) ||
                   (pe.act == Act::PlaceSheet && s.mode == Mode::Place && s.placeType == Part::Type::Component && sheet) ||
                   (pe.act == Act::PlacePort && s.mode == Mode::Place && s.placeType == Part::Type::Label && s.placeModel == "port") ||
                   (pe.act == Act::PlaceGround && s.mode == Mode::Place && s.placeType == Part::Type::Ground) ||
                   (pe.act == Act::PlaceProbe && s.mode == Mode::Place && s.placeType == Part::Type::Probe) ||
                   (pe.act == Act::PlaceLabel && s.mode == Mode::Place && s.placeType == Part::Type::Label && s.placeModel != "port") ||
                   (pe.act == Act::PlaceNote && s.mode == Mode::Place && s.placeType == Part::Type::Note);
            l.buttons.push_back(b);
        }
    }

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
        Button d = textButton({l.props.x1 - (s.propsFloat ? 58 : 72), l.props.y1 - 30, l.props.x1 - 8, l.props.y1 - 8}, Act::DetachProps,
                              s.propsFloat ? "Dock" : "Undock", "");
        d.tip = s.propsFloat ? "Put the properties back beside the drawing" : "Move the properties into a window of their own (another monitor)";
        l.buttons.push_back(d);
    }

    // The plot: the 10 x 8 grid fills the scope panel except the readouts' column on the right
    // and a small margin; the divisions need not be square.  Or the Bode plot.
    if (s.tab == Tab::Scope) {
        const float headerH = theme::kScopeHeaderH;
        const float colW = theme::scopeReadoutWidth(sh.w());
        l.plot = {sh.x0 + 6, sh.y0 + headerH, sh.x1 - colW - 6, sh.y1 - 6};
    } else if (s.tab == Tab::Messages) {
        const Rc cb = place(54);
        l.buttons.push_back(textButton(cb, Act::ClearMessages, "Clear", "", !s.log.empty()));
        l.buttons.back().tip = "Forget the log (what is wrong with the circuit now stays)";
        l.plot = {sh.x0 + 6, sh.y0 + theme::kScopeHeaderH + 4, sh.x1 - 6, sh.y1 - 6};
        layoutMessages(l, s, e);
    } else if (s.tab == Tab::Results) {
        l.plot = {l.list.x1 + 8, sh.y0 + theme::kScopeHeaderH + 4, sh.x1 - 8, sh.y1 - 6};
        layoutViewer(l, s, signalsY);
    } else {
        l.plot = {sh.x0 + theme::kBodeMarginL, sh.y0 + theme::kBodeMarginT,
                  sh.x1 - theme::kBodeMarginR, sh.y1 - theme::kBodeMarginB};
    }
    return l;
}

}  // namespace ohm
