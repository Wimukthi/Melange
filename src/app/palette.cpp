// src/app/palette.cpp - the part palette of palette.h.
#include "palette.h"

#include "help_text.h"
#include "render_internal.h"
#include "settings.h"

#include <algorithm>
#include <map>

namespace ohm {

namespace {

constexpr float kHeadingH = 22, kCellH = 44;

/// The palette's names of the types, where its title is too long, and their keys.
const std::map<std::string, const char*>& shortNames() {
    static const std::map<std::string, const char*> names = {
        {"V", "Voltage"}, {"I", "Current"}, {"NPN", "NPN"}, {"PNP", "PNP"}, {"NMOS", "NMOS"}, {"PMOS", "PMOS"}, {"NJFET", "N-JFET"}, {"PJFET", "P-JFET"}, {"E", "VCVS (E)"}, {"G", "VCCS (G)"},
        {"F", "CCCS (F)"}, {"H", "CCVS (H)"}, {"K", "Coupling (K)"}, {"B", "Behavioural"}, {"OpAmp", "Op-amp"}, {"Gate", "Logic gate"},
        {"DFF", "D flip-flop"}, {"JKFF", "JK flip-flop"}, {"MCU", "Micro (MCU)"}, {"X", "Subcircuit"}};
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
        {"R", 1}, {"C", 1}, {"L", 1}, {"Switch", 1}, {"K", 1}, {"V", 2}, {"I", 2}, {"D", 3}, {"NPN", 3}, {"PNP", 3}, {"NMOS", 3},
        {"PMOS", 3}, {"NJFET", 3}, {"PJFET", 3}, {"NMOS4", 3}, {"PMOS4", 3}, {"NVDMOS", 3}, {"PVDMOS", 3}, {"OpAmp", 4}, {"X", 4},
        {"E", 6}, {"G", 6}, {"F", 6}, {"H", 6}, {"B", 6}};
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

bool isOn(const PaletteEntry& pe, const UiState& s) {
    const bool sheet = s.placeModel.rfind("sheet:", 0) == 0;
    const bool placing = s.mode == Mode::Place;
    switch (pe.act) {
        case Act::Select: return s.mode == Mode::Select;
        case Act::Wire: return s.mode == Mode::Wire && !s.wireBus;
        case Act::WireBus: return s.mode == Mode::Wire && s.wireBus;
        case Act::PlaceKind: return placing && s.placeType == Part::Type::Component && s.placeKind == pe.kind && !sheet;
        case Act::PlaceSheet: return placing && s.placeType == Part::Type::Component && sheet;
        case Act::PlacePort: return placing && s.placeType == Part::Type::Label && s.placeModel == "port";
        case Act::PlaceGround: return placing && s.placeType == Part::Type::Ground;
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
            const auto name = shortNames().find(ti.name);
            const auto key = keys().find(ti.name);
            g[static_cast<size_t>(groupOf(ti))].entries.push_back(
                {Act::PlaceKind, ti.name, name == shortNames().end() ? ti.title.c_str() : name->second, key == keys().end() ? "" : key->second});
        }
        return g;
    }();
    return groups;
}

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
                if (e.act == Act::PlaceKind && e.kind == kind) found = &e;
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
    float total = 0;   // the whole height first: the scroll stays within it
    for (const PaletteGroup* gp : groups)
        total += kHeadingH + (paletteFolded(s.prefs, gp->title) ? 0 : kCellH * static_cast<float>((gp->entries.size() + 1) / 2)) + 4;
    l.paletteTotal = total;
    const float cellW = (theme::kPaletteW - (total > l.palette.h() ? 6.0f : 0.0f)) / 2;   // room for the scroll bar
    const float scroll = std::clamp(s.paletteScroll, 0.0f, std::max(0.0f, total - l.palette.h()));
    float y = l.palette.y0 - scroll;
    const auto shown = [&](float y0, float y1) { return y1 > l.palette.y0 && y0 < l.palette.y1; };
    for (const PaletteGroup* gp : groups) {
        const PaletteGroup& g = *gp;
        const bool folded = paletteFolded(s.prefs, g.title);
        if (shown(y, y + kHeadingH)) {
            Button b;
            b.r = {l.palette.x0, y, l.palette.x1, y + kHeadingH};
            b.act = Act::PaletteGroup;
            b.key = b.label = g.title;
            b.on = !folded;
            b.tip = folded ? "Click to show this group" : "Click to fold this group away";
            l.buttons.push_back(b);
        }
        y += kHeadingH;
        if (!folded)
            for (size_t i = 0; i < g.entries.size(); ++i) {
                const PaletteEntry& pe = g.entries[i];
                const float x0 = l.palette.x0 + static_cast<float>(i % 2) * cellW, y0 = y + static_cast<float>(i / 2) * kCellH;
                if (!shown(y0, y0 + kCellH)) continue;
                Button b;
                b.r = {x0, y0, x0 + cellW, y0 + kCellH};
                b.act = pe.act;
                b.kind = pe.kind;
                b.label = pe.name;
                b.key = b.shortcut = pe.key;
                b.tip = placeTip(pe.act, pe.kind);
                b.on = isOn(pe, s);
                l.buttons.push_back(b);
            }
        y += (folded ? 0 : kCellH * static_cast<float>((g.entries.size() + 1) / 2)) + 4;
    }
}

void drawPaletteScroll(ID2D1RenderTarget& rt, StyleCache& sc, const UiLayout& l, const UiState& s) {
    const float h = l.palette.h();
    if (l.paletteTotal <= h) return;
    const float scroll = std::clamp(s.paletteScroll, 0.0f, l.paletteTotal - h);
    const float y0 = l.palette.y0 + h * scroll / l.paletteTotal, y1 = y0 + h * h / l.paletteTotal;
    rt.FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(l.palette.x1 - 5, y0 + 2, l.palette.x1 - 2, y1 - 2), 1.5f, 1.5f),
                            sc.brush(rt, theme::mix(theme::kPanel, theme::kText, 0.3)));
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
