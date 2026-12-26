// src/app/palette.cpp - the part palette of palette.h.
#include "palette.h"

#include "help_text.h"
#include "render_internal.h"
#include "settings.h"
#include "symbols.h"

#include <algorithm>
#include <map>

namespace ohm {

namespace {

/// The heights of a heading and a cell, and the columns, at each Settings::paletteSize.
struct Density {
    float heading, cell;
    int columns;
};
Density densityOf(const Settings& prefs) {
    const int k = std::clamp(static_cast<int>(prefs.paletteSize), 0, 2);
    const Density d[3] = { { 22, 44, 2 }, { 20, 34, 2 }, { 20, 30, 3 } };
    return d[k];
}

/// The palette's names of the types, where its title is too long, and their keys.
const std::map<std::string, const char*>& shortNames() {
    static const std::map<std::string, const char*> names = {
        {"V", "Voltage"}, {"I", "Current"}, {"NPN", "NPN"}, {"PNP", "PNP"}, {"NMOS", "NMOS"}, {"PMOS", "PMOS"}, {"NJFET", "N-JFET"}, {"PJFET", "P-JFET"}, {"E", "VCVS (E)"}, {"G", "VCCS (G)"},
        {"F", "CCCS (F)"}, {"H", "CCVS (H)"}, {"K", "Coupling (K)"}, {"B", "Behavioural"}, {"T", "Transm. line"}, {"Laplace", "Laplace H(s)"}, {"OpAmp", "Op-amp"}, {"Gate", "Logic gate"},
        {"DFF", "D flip-flop"}, {"JKFF", "JK flip-flop"}, {"X", "Subcircuit"}};
    return names;
}
const std::map<std::string, const char*>& keys() {
    static const std::map<std::string, const char*> k = {
        {"R", "R"}, {"C", "C"}, {"L", "L"}, {"V", "V"}, {"I", "I"}, {"D", "D"}, {"NPN", "N"}, {"PNP", "P"}, {"NMOS", "M"}, {"PMOS", "K"},
        {"NJFET", "J"}, {"E", "E"}, {"H", "H"}, {"K", "X"}, {"B", "B"}, {"OpAmp", "O"}, {"Switch", "S"}, {"X", "U"}};
    return k;
}

/// The group of a part type, by its index in paletteGroups.
int groupOf(const TypeInfo& t) {
    static const std::map<std::string, int> groups = {
        {"R", 1}, {"C", 1}, {"L", 1}, {"Switch", 1}, {"K", 1}, {"T", 1}, {"V", 2}, {"I", 2}, {"D", 3}, {"NPN", 3}, {"PNP", 3}, {"NMOS", 3},
        {"PMOS", 3}, {"NJFET", 3}, {"PJFET", 3}, {"NMOS4", 3}, {"PMOS4", 3}, {"NVDMOS", 3}, {"PVDMOS", 3}, {"OpAmp", 4}, {"X", 4},
        {"E", 6}, {"G", 6}, {"F", 6}, {"H", 6}, {"B", 6}, {"Laplace", 6}};
    const auto it = groups.find(t.name);
    return it != groups.end() ? it->second : !t.digital.empty() ? 5 : 4;
}

/// The items of a setting that lists them apart by ';'.
std::vector<std::string> listOf(const std::string& text) {
    std::vector<std::string> out;
    size_t at = 0;
    while (at <= text.size()) {
        const size_t end = std::min(text.find(';', at), text.size());
        if (end > at) out.push_back(text.substr(at, end - at));
        at = end + 1;
    }
    return out;
}
std::vector<std::string> foldedList(const Settings& prefs) { return listOf(prefs.paletteFolded); }
std::string joined(const std::vector<std::string>& items) {
    std::string out;
    for (const std::string& t : items) out += (out.empty() ? "" : ";") + t;
    return out;
}

/// A model with a cell of its own.
bool hasCell(const std::string& model) { return model == kLedModel || model == kMicroModel; }

bool isOn(const PaletteEntry& pe, const UiState& s) {
    const bool sheet = s.placeModel.rfind("sheet:", 0) == 0;
    const bool placing = s.mode == Mode::Place;
    switch (pe.act) {
        case Act::Select: return s.mode == Mode::Select;
        case Act::Wire: return s.mode == Mode::Wire && !s.wireBus;
        case Act::WireBus: return s.mode == Mode::Wire && s.wireBus;
        case Act::PlaceKind: return placing && s.placeType == Part::Type::Component && s.placeKind == pe.kind && !sheet && (hasCell(s.placeModel) ? s.placeModel == pe.model : pe.model.empty());
        case Act::PlaceSheet: return placing && s.placeType == Part::Type::Component && sheet;
        case Act::PlacePort: return placing && s.placeType == Part::Type::Label && s.placeModel == "port";
        case Act::PlaceGround: return placing && s.placeType == Part::Type::Ground;
        case Act::NewComponent: return s.component.open;
        case Act::PlaceProbe: return placing && s.placeType == Part::Type::Probe;
        case Act::PlaceLabel: return placing && s.placeType == Part::Type::Label && s.placeModel != "port";
        case Act::PlaceNote: return placing && s.placeType == Part::Type::Note;
        default: return false;
    }
}

}  // namespace

const std::vector<PaletteGroup>& paletteGroups() {
    static const std::vector<PaletteGroup> groups = [] {
        std::vector<PaletteGroup> g = {{"Draw", {}}, {"Passive", {}}, {"Sources", {}}, {"Semiconductors", {}}, {"Analog ICs", {}}, {"Digital", {}}, {"Advanced", {}}};
        g[0].entries = {{Act::Select, "R", "Select", "Esc"}, {Act::Wire, "R", "Wire", "W"},      {Act::WireBus, "", "Bus", "Y"},
                        {Act::PlaceLabel, "", "Net label", "A"}, {Act::PlacePort, "", "Port", "Z"}, {Act::PlaceGround, "", "Ground", "G"},
                        {Act::PlaceProbe, "", "Probe", "T"},     {Act::PlaceNote, "", "Text", "Q"},  {Act::PlaceSheet, "X", "Sheet", ""}};
        for (const TypeInfo& ti : partTypes()) {
            if (!ti.palette) continue;
            if (ti.name == "NPN") g[3].entries.push_back({Act::PlaceKind, "D", "LED", "", kLedModel});   // after the diode
            const auto name = shortNames().find(ti.name);
            const auto key = keys().find(ti.name);
            g[static_cast<size_t>(groupOf(ti))].entries.push_back(
                {Act::PlaceKind, ti.name, name == shortNames().end() ? ti.title.c_str() : name->second, key == keys().end() ? "" : key->second});
        }
        g[5].entries.push_back({Act::PlaceKind, "X", "Arduino Uno", "", kMicroModel});
        g[5].entries.push_back({Act::FindPart, "X", "More micros\xE2\x80\xA6", "", "microcontroller"});
        g[4].entries.push_back({Act::NewComponent, "X", "New part\xE2\x80\xA6", ""});   // the component editor
        return g;
    }();
    return groups;
}

std::string paletteGroupOf(const TypeInfo& t) { return paletteGroups()[static_cast<size_t>(groupOf(t))].title; }

bool paletteFolded(const Settings& prefs, const std::string& title) {
    const std::vector<std::string> f = foldedList(prefs);
    return std::find(f.begin(), f.end(), title) != f.end();
}

void togglePaletteGroup(Settings& prefs, const std::string& title) {
    std::vector<std::string> f = foldedList(prefs);
    const auto it = std::find(f.begin(), f.end(), title);
    if (it != f.end()) f.erase(it);
    else f.push_back(title);
    prefs.paletteFolded = joined(f);
}

std::string recentName(const std::string& kind, const std::string& model) { return hasCell(model) ? kind + ":" + model : kind; }

void notePlaced(Settings& prefs, const std::string& kind) {
    if (kind.empty() || kind.find(';') != std::string::npos) return;
    std::vector<std::string> r = listOf(prefs.recentParts);
    r.erase(std::remove(r.begin(), r.end(), kind), r.end());
    r.insert(r.begin(), kind);
    if (r.size() > kRecentParts) r.resize(kRecentParts);
    prefs.recentParts = joined(r);
}

PaletteGroup recentGroup(const Settings& prefs) {
    PaletteGroup g{"Recent", {}};
    for (const std::string& kind : listOf(prefs.recentParts)) {
        const PaletteEntry* found = nullptr;   // as its group shows it, with its name and key
        for (const PaletteGroup& other : paletteGroups())
            for (const PaletteEntry& e : other.entries)
                if (e.act == Act::PlaceKind && recentName(e.kind, e.model) == kind) found = &e;
        if (found != nullptr) g.entries.push_back(*found);
        else if (const TypeInfo* t = findType(kind)) g.entries.push_back({Act::PlaceKind, t->name, t->title.c_str(), ""});   // one from Find part
        if (g.entries.size() == kRecentParts) break;
    }
    return g;
}

void layoutPalette(UiLayout& l, const UiState& s) {
    std::vector<const PaletteGroup*> groups;
    const PaletteGroup recent = recentGroup(s.prefs);
    if (!recent.entries.empty()) groups.push_back(&recent);
    for (const PaletteGroup& g : paletteGroups()) groups.push_back(&g);
    const Density d = densityOf(s.prefs);
    const size_t cols = static_cast<size_t>(d.columns);
    const auto rows = [&](const PaletteGroup& g) { return static_cast<float>((g.entries.size() + cols - 1) / cols); };
    float total = 0;   // the whole height first: the scroll stays within it
    for (const PaletteGroup* gp : groups) total += d.heading + (paletteFolded(s.prefs, gp->title) ? 0 : d.cell * rows(*gp)) + 4;
    l.paletteTotal = total;
    const Rc& pl = l.paletteList;
    const float cellW = (pl.w() - (total > pl.h() ? 6.0f : 0.0f)) / static_cast<float>(d.columns);   // room for the scroll bar
    const float scroll = std::clamp(s.paletteScroll, 0.0f, std::max(0.0f, total - pl.h()));
    float y = pl.y0 - scroll;
    const auto shown = [&](float y0, float y1) { return y1 > pl.y0 && y0 < pl.y1; };
    for (const PaletteGroup* gp : groups) {
        const PaletteGroup& g = *gp;
        const bool folded = paletteFolded(s.prefs, g.title);
        if (shown(y, y + d.heading)) {
            Button b;
            b.r = {pl.x0, y, pl.x1, y + d.heading};
            b.act = Act::PaletteGroup;
            b.key = b.label = g.title;
            b.on = !folded;
            b.tip = folded ? "Click to show this group" : "Click to fold this group away";
            l.buttons.push_back(b);
        }
        y += d.heading;
        if (!folded)
            for (size_t i = 0; i < g.entries.size(); ++i) {
                const PaletteEntry& pe = g.entries[i];
                const float x0 = pl.x0 + static_cast<float>(i % cols) * cellW, y0 = y + static_cast<float>(i / cols) * d.cell;
                if (!shown(y0, y0 + d.cell)) continue;
                Button b;
                b.r = {x0, y0, x0 + cellW, y0 + d.cell};
                b.act = pe.act;
                b.kind = pe.kind;
                b.model = pe.model;
                b.label = d.columns == 3 ? "" : pe.name;   // icons only: the status bar names it
                b.key = b.shortcut = pe.key;
                b.tip = placeTip(pe.act, pe.model.empty() ? pe.kind : pe.model == kLedModel ? "LED" : "Micro");
                if (b.label.empty() && b.tip.rfind(pe.name, 0) != 0) b.tip = std::string(pe.name) + ": " + b.tip;
                b.on = isOn(pe, s);
                l.buttons.push_back(b);
            }
        y += (folded ? 0 : d.cell * rows(g)) + 4;
    }
}

void drawPaletteScroll(ID2D1RenderTarget& rt, StyleCache& sc, const UiLayout& l, const UiState& s) {
    const Rc& pl = l.paletteList;
    const float h = pl.h();
    if (l.paletteTotal <= h) return;
    const float scroll = std::clamp(s.paletteScroll, 0.0f, l.paletteTotal - h);
    const float y0 = pl.y0 + h * scroll / l.paletteTotal, y1 = y0 + h * h / l.paletteTotal;
    rt.FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(pl.x1 - 5, y0 + 2, l.palette.x1 - 2, y1 - 2), 1.5f, 1.5f),
                            sc.brush(rt, theme::mix(theme::kPanel, theme::kText, 0.3)));
}

/// One palette cell: symbol, name and key.
void drawPaletteCell(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover) {
    uint32_t bg = theme::kPanel;
    if (b.on) bg = theme::mix(theme::kPanel, theme::kAccent, 0.2);
    else if (hover) bg = theme::mix(theme::kPanel, theme::kText, 0.08);
    rt.FillRectangle(D2D1::RectF(b.r.x0, b.r.y0, b.r.x1, b.r.y1), sc.brush(rt, bg));
    if (b.on)
        rt.DrawRectangle(D2D1::RectF(b.r.x0 + 0.5f, b.r.y0 + 0.5f, b.r.x1 - 0.5f, b.r.y1 - 0.5f),
                         sc.brush(rt, theme::kAccent), 1.0f);
    // Normal cells are 44 high, compact ones 34 with a smaller symbol and name, icons only 30 with no name.
    const bool tight = b.r.h() < 40, icon = b.label.empty();
    const float cx = b.r.x0 + b.r.w() / 2, cy = icon ? b.r.y0 + b.r.h() / 2 + 1 : b.r.y0 + (tight ? 14 : 19), shrink = tight ? 0.78f : 1.0f;
    const uint32_t inkColor = b.on ? theme::kAccent : theme::kText;
    if (b.act == Act::Select) {  // a small pointer
        const D2D1_POINT_2F p[4] = {{cx - 5, cy - 7}, {cx - 5, cy + 7}, {cx - 1, cy + 3}, {cx + 4, cy + 6}};
        ID2D1SolidColorBrush* ptrInk = sc.brush(rt, inkColor);
        for (int i = 0; i < 3; ++i) rt.DrawLine(p[i], p[i + 1], ptrInk, 1.6f);
        rt.DrawLine(p[3], p[0], ptrInk, 1.6f);
    } else if (b.act == Act::Wire) {  // a wire with two ends
        rt.DrawLine({cx - 14, cy}, {cx + 14, cy}, sc.brush(rt, inkColor), 2.0f);
        rt.FillEllipse(D2D1::Ellipse({cx - 14, cy}, 2.2f, 2.2f), sc.brush(rt, inkColor));
        rt.FillEllipse(D2D1::Ellipse({cx + 14, cy}, 2.2f, 2.2f), sc.brush(rt, inkColor));
    } else if (b.act == Act::WireBus) {
        rt.DrawLine({cx - 14, cy}, {cx + 14, cy}, sc.brush(rt, b.on ? theme::kAccent : theme::kBus), 4.5f);
    } else if (b.act == Act::PlacePort) {
        drawPort(rt, sc, "in", cx - 12 * shrink, cy, 0, 15 * shrink, inkColor);
    } else if (b.act == Act::PlaceLabel || b.act == Act::PlaceNote) {
        drawAnnotation(rt, sc, b.act == Act::PlaceLabel ? Part::Type::Label : Part::Type::Note, b.act == Act::PlaceLabel ? "net" : "Abc", cx - 12 * shrink, cy, 0, 15 * shrink,
                       inkColor);
    } else if (b.act == Act::NewComponent || b.act == Act::FindPart) {   // a chip with a plus, or with three dots
        const float r = 9 * shrink;
        ID2D1SolidColorBrush* ink = sc.brush(rt, inkColor);
        rt.DrawRectangle(D2D1::RectF(cx - r - 3, cy - r, cx + r + 3, cy + r), ink, 1.4f);
        for (const float dy : {-0.5f, 0.5f}) {
            rt.DrawLine({cx - r - 7, cy + dy * r}, {cx - r - 3, cy + dy * r}, ink, 1.4f);
            rt.DrawLine({cx + r + 3, cy + dy * r}, {cx + r + 7, cy + dy * r}, ink, 1.4f);
        }
        if (b.act == Act::FindPart) {
            for (const float dx : {-6.0f, 0.0f, 6.0f}) rt.FillEllipse(D2D1::Ellipse({cx + dx * shrink, cy}, 1.7f, 1.7f), ink);
        } else {
            rt.DrawLine({cx - 4, cy}, {cx + 4, cy}, ink, 1.8f);
            rt.DrawLine({cx, cy - 4}, {cx, cy + 4}, ink, 1.8f);
        }
    } else {
        SymbolSpec d;
        d.cx = cx;
        d.cy = cy;
        const bool micro = b.model == kMicroModel;
        const bool tall = b.kind == "DFF" || b.kind == "JKFF" || b.kind == "Clock" || b.kind == "PWM" || micro;   // a compact cell has no room for their height
        d.scale = (micro ? 2.9 : 5.5) * (tight && tall ? 0.6f : shrink);
        d.type = micro ? "MCU" : b.kind;
        d.led = b.model == kLedModel;
        d.probe = b.act == Act::PlaceProbe;
        d.ground = b.act == Act::PlaceGround;
        d.ink = sc.brush(rt, inkColor);
        d.width = 1.5f;
        if (d.probe) d.ink = sc.brush(rt, theme::traceColor(0));
        drawSymbol(rt, d);
    }
    if (!icon)
        drawCentered(rt, sc, wide(b.label), {b.r.x0, b.r.y0 + (tight ? 23 : 30), b.r.x1, b.r.y0 + (tight ? 34 : 44)},
                     b.on ? theme::kText : theme::kDim, tight ? theme::kFontTiny - 1 : theme::kFontTiny);
    const std::wstring key = wide(b.key);
    float kw = 0, kh = 0;
    textSize(sc, key, theme::kFontTiny, DWRITE_FONT_WEIGHT_NORMAL, kw, kh);
    drawText(rt, sc, key, b.r.x1 - kw - 4, b.r.y0 + 2, theme::kDim, theme::kFontTiny, b.r.w() - 6);
}

void drawPaletteHeading(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover) {
    const uint32_t ink = hover ? theme::kText : theme::mix(theme::kDim, theme::kText, 0.35);
    if (hover) rt.FillRectangle(D2D1::RectF(b.r.x0, b.r.y0, b.r.x1, b.r.y1), sc.brush(rt, theme::mix(theme::kPanel, theme::kText, 0.06)));
    rt.DrawLine({b.r.x0 + 6, b.r.y0 + 0.5f}, {b.r.x1 - 6, b.r.y0 + 0.5f}, sc.brush(rt, theme::kLine), 1.0f);
    const float cx = b.r.x0 + 12, cy = b.r.y0 + b.r.h() / 2;
    ID2D1SolidColorBrush* brush = sc.brush(rt, ink);
    if (b.on) {   // open: pointing down
        rt.DrawLine({cx - 4, cy - 2}, {cx, cy + 2}, brush, 1.4f);
        rt.DrawLine({cx, cy + 2}, {cx + 4, cy - 2}, brush, 1.4f);
    } else {
        rt.DrawLine({cx - 2, cy - 4}, {cx + 2, cy}, brush, 1.4f);
        rt.DrawLine({cx + 2, cy}, {cx - 2, cy + 4}, brush, 1.4f);
    }
    float w = 0, h = 0;
    textSize(sc, wide(b.label), theme::kFontSmall, DWRITE_FONT_WEIGHT_SEMI_BOLD, w, h);
    drawText(rt, sc, wide(b.label), b.r.x0 + 22, cy - h / 2, ink, theme::kFontSmall, b.r.w() - 28, DWRITE_FONT_WEIGHT_SEMI_BOLD);
}

}  // namespace ohm
