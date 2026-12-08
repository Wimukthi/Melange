// src/app/layout.cpp - the one place that decides positions: layoutUi, fitView, describeHover.
#include "render_internal.h"

#include "editor_internal.h"

#include <algorithm>
#include <string>
#include <vector>

namespace ohm {

namespace {

/// A palette entry: what it does, which kind it places, and how it is labelled.
struct PaletteEntry {
    Act act;
    Kind kind;
    const char* name;
    const char* key;
};

const PaletteEntry kPalette[] = {
    {Act::Select, Kind::R, "Select", "Esc"},
    {Act::Wire, Kind::R, "Wire", "W"},
    {Act::PlaceKind, Kind::R, "Resistor", "R"},
    {Act::PlaceKind, Kind::C, "Capacitor", "C"},
    {Act::PlaceKind, Kind::L, "Inductor", "L"},
    {Act::PlaceKind, Kind::V, "Volt source", "V"},
    {Act::PlaceKind, Kind::I, "Curr source", "I"},
    {Act::PlaceKind, Kind::D, "Diode", "D"},
    {Act::PlaceKind, Kind::NPN, "NPN", "N"},
    {Act::PlaceKind, Kind::PNP, "PNP", "P"},
    {Act::PlaceKind, Kind::NMOS, "NMOS", "M"},
    {Act::PlaceKind, Kind::OpAmp, "Op-amp", "O"},
    {Act::PlaceKind, Kind::Switch, "Switch", "S"},
    {Act::PlaceGround, Kind::R, "Ground", "G"},
    {Act::PlaceProbe, Kind::R, "Probe", "T"},
};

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

UiLayout layoutUi(const UiState& s, const Editor& e, const Engine& g) {
    UiLayout l;
    const float w = std::max(s.w, 480.0f), h = std::max(s.h, 360.0f);
    l.toolbar = {0, 0, w, theme::kToolbarH};
    l.status = {0, h - theme::kStatusH, w, h};
    l.palette = {0, theme::kToolbarH, theme::kPaletteW, h - theme::kStatusH};
    l.props = {w - theme::kPropsW, theme::kToolbarH, w, h - theme::kStatusH};

    // The area between palette and properties, split by the splitter into canvas and scope.
    const float mx0 = theme::kPaletteW, mx1 = w - theme::kPropsW;
    const float midY0 = theme::kToolbarH, midY1 = h - theme::kStatusH;
    const float share = std::clamp(s.scopeShare, 0.15f, 0.7f);
    float scopeH = std::clamp(share * (midY1 - midY0), 70.0f, (midY1 - midY0) - 40.0f);
    const float splitY = midY1 - scopeH;
    l.scope = {mx0, splitY, mx1, midY1};
    l.canvas = {mx0, midY0, mx1, splitY - theme::kSplitterH / 2};
    if (l.canvas.h() < 40) l.canvas = {mx0, midY0, mx1, midY0 + 40};

    // The scope controls, right-aligned in the scope header.
    const Rc& sh = l.scope;
    const float hdrY = sh.y0 + 1, hdrH = theme::kScopeHeaderH - 2;
    float x = sh.x1 - 8;
    auto place = [&](float width) {
        x -= width;
        return Rc{x, hdrY, x + width, hdrY + hdrH};
    };
    {
        const Rc b = place(46);
        l.buttons.push_back(textButton(b, Act::TabBode, "Bode", ""));
        l.buttons.back().on = s.tab == Tab::Bode;
        const Rc c = place(50);
        l.buttons.push_back(textButton(c, Act::TabScope, "Scope", ""));
        l.buttons.back().on = s.tab == Tab::Scope;
        const Rc p = place(52);
        l.buttons.push_back(textButton(p, Act::Pause, "Pause", ""));
        l.buttons.back().on = s.scopePaused;
        const Rc f = place(28);
        l.buttons.push_back(textButton(f, Act::Faster, "+", ""));
        l.buttons.back().tip = "Time base: faster (more seconds per division)";
        const Rc sl = place(28);
        l.buttons.push_back(textButton(sl, Act::Slower, "-", ""));
        l.buttons.back().tip = "Time base: slower";
    }

    // The splitter handle.
    {
        Button b;
        b.r = {mx0, splitY - theme::kSplitterH / 2, mx1, splitY + theme::kSplitterH / 2};
        b.act = Act::Splitter;
        b.tip = "Drag to resize the scope";
        l.buttons.push_back(b);
    }

    // The toolbar buttons.
    {
        float bx = 10;
        const float by = theme::kToolbarH / 2 - 15, bh = 30;
        auto tb = [&](const char* label, Act act, const char* shortcut, bool enabled = true, bool on = false) {
            const float bw = 22 + charWidth(theme::kFont) * static_cast<float>(std::string(label).size());
            l.buttons.push_back(textButton(Rc{bx, by, bx + bw, by + bh}, act, label, shortcut, enabled, on));
            bx += bw + 6;
        };
        tb("New", Act::New, "Ctrl+N");
        tb("Open", Act::Open, "Ctrl+O");
        tb("Save", Act::Save, "Ctrl+S");
        bx += 8;
        tb("Undo", Act::Undo, "Ctrl+Z", e.canUndo());
        tb("Redo", Act::Redo, "Ctrl+Y", e.canRedo());
        bx += 8;
        tb(g.running() ? "Stop" : "Run", Act::Run, "", true, g.running());
        tb("Restart", Act::Restart, "");
        bx += 8;
        tb("Fit", Act::Fit, "F");
    }

    // The palette: two columns, each entry with symbol, name and key.
    {
        const float cellW = theme::kPaletteW / 2, cellH = 54;
        for (size_t i = 0; i < sizeof(kPalette) / sizeof(kPalette[0]); ++i) {
            const PaletteEntry& pe = kPalette[i];
            const int col = static_cast<int>(i) % 2, row = static_cast<int>(i) / 2;
            Button b;
            b.r = {l.palette.x0 + col * cellW, l.palette.y0 + row * cellH,
                   l.palette.x0 + (col + 1) * cellW, l.palette.y0 + (row + 1) * cellH};
            b.act = pe.act;
            b.kind = pe.kind;
            b.label = pe.name;
            b.key = pe.key;
            b.on = (pe.act == Act::Select && s.mode == Mode::Select) ||
                   (pe.act == Act::Wire && s.mode == Mode::Wire) ||
                   (pe.act == Act::PlaceKind && s.mode == Mode::Place && s.placeKind == pe.kind) ||
                   (pe.act == Act::PlaceGround && s.mode == Mode::Place && s.placeType == Part::Type::Ground) ||
                   (pe.act == Act::PlaceProbe && s.mode == Mode::Place && s.placeType == Part::Type::Probe);
            l.buttons.push_back(b);
        }
    }

    // The properties: one row of 34 for each field of the selected part.
    const std::vector<int>& sel = e.selectedParts();
    if (sel.size() == 1) {
        const std::vector<Field> fs = e.fields(sel[0]);
        float y = l.props.y0 + 30;
        for (const Field& f : fs) {
            Button b;
            b.r = {l.props.x0 + 8, y, l.props.x1 - 8, y + theme::kFieldRowH - 4};
            b.act = Act::Field;
            b.key = f.key;
            b.label = f.label;
            l.buttons.push_back(b);
            y += theme::kFieldRowH;
        }
    }

    // The plot: the 10 x 8 grid inside the scope panel, or the Bode plot.
    if (s.tab == Tab::Scope) {
        const float headerH = theme::kScopeHeaderH;
        const float availH = sh.h() - headerH - 6;
        const float availW = sh.w() - 12 - 170;  // at least 170 for the readouts
        const float d = std::max(8.0f, std::min(availH / 8.0f, availW / 10.0f));
        l.plot = {sh.x0 + 6, sh.y0 + headerH, sh.x0 + 6 + 10 * d, sh.y0 + headerH + 8 * d};
    } else {
        l.plot = {sh.x0 + theme::kBodeMarginL, sh.y0 + theme::kBodeMarginT,
                  sh.x1 - theme::kBodeMarginR, sh.y1 - theme::kBodeMarginB};
    }
    return l;
}

void fitView(UiState& s, const Editor& e, const Engine& g) {
    const UiLayout l = layoutUi(s, e, g);
    const Rc& c = l.canvas;
    double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
    bool any = false;
    const auto expand = [&](double px, double py) {
        x0 = std::min(x0, px);
        y0 = std::min(y0, py);
        x1 = std::max(x1, px);
        y1 = std::max(y1, py);
        any = true;
    };
    for (const Part& p : e.doc().parts) {
        const Box b = partBox(p);
        expand(b.x0, b.y0);
        expand(b.x1, b.y1);
    }
    for (const Wire& w : e.doc().wires) {
        expand(w.a.x, w.a.y);
        expand(w.b.x, w.b.y);
    }
    if (!any) {
        s.zoom = 18;
        s.originX = c.x0 + c.w() / 2;
        s.originY = c.y0 + c.h() / 2;
        return;
    }
    x0 -= 2;
    y0 -= 2;
    x1 += 2;
    y1 += 2;  // a margin of two grid units
    const double bw = std::max(x1 - x0, 8.0), bh = std::max(y1 - y0, 8.0);
    const double z = std::min(static_cast<double>(c.w()) / bw, static_cast<double>(c.h()) / bh);
    s.zoom = std::clamp(z, 4.0, 80.0);
    s.originX = static_cast<float>(c.x0 + c.w() / 2 - (x0 + x1) / 2 * s.zoom);
    s.originY = static_cast<float>(c.y0 + c.h() / 2 - (y0 + y1) / 2 * s.zoom);
}

std::string describeHover(const UiState& s, const Editor& e, const Engine& g) {
    if (s.mouseX < 0 || s.mouseY < 0) return "";
    const Hit h = e.hit(s.toGrid(s.mouseX, s.mouseY));
    if (h.type == Hit::Type::None) return "";
    if (h.type == Hit::Type::Wire) {
        const std::vector<std::string> nodes = wireNodes(e, g);
        if (h.index >= 0 && h.index < static_cast<int>(nodes.size()) && !nodes[static_cast<size_t>(h.index)].empty())
            return "Wire   " + formatValue(g.nodeVoltage(nodes[static_cast<size_t>(h.index)]), " V");
        return "Wire";
    }
    const std::vector<Part>& parts = e.doc().parts;
    if (h.index < 0 || h.index >= static_cast<int>(parts.size())) return "";
    const Part& p = parts[static_cast<size_t>(h.index)];
    std::string out = p.comp.id;
    const std::vector<Field> fs = e.fields(h.index);
    if (fs.size() > 1) out += "   " + fs[1].text + fs[1].unit;
    if (p.type == Part::Type::Component) {
        out += "   " + formatValue(g.current(p.comp.id), " A");
        const std::vector<Pt> pins = pinPositions(p);
        if (pins.size() == 2)
            out += "   " + formatValue(g.pinVoltage(p.comp.id, 0) - g.pinVoltage(p.comp.id, 1), " V");
    } else if (p.type == Part::Type::Probe) {
        const auto it = g.netlist().probes.find(p.comp.id);
        if (it != g.netlist().probes.end()) out += "   " + formatValue(g.nodeVoltage(it->second), " V");
    } else {
        out += "   0 V";
    }
    return out;
}

}  // namespace ohm