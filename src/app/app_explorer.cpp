// src/app/app_explorer.cpp - the parts explorer at work: opened with Ctrl+L, typed into, moved in with the arrow keys and
// the wheel.  A click chooses a part, Enter or a double click places it; the window stays open for the next one.
#include "app_internal.h"
#include "explorer.h"

#include <algorithm>
#include <cmath>

namespace ohm {

namespace {

constexpr size_t kMostUses = 4;

void choose(App& a, int row) {
    Explorer& x = a.ui.explorer;
    x.hot = row >= 0 && row < static_cast<int>(x.found.size()) ? row : -1;
    x.uses = x.hot < 0 ? std::vector<int>() : explorerUses(x.found[static_cast<size_t>(x.hot)].part, kMostUses);
}

void look(App& a) {
    explorerLook(a.ui.explorer, a.ed.library());
    choose(a, a.ui.explorer.hot);
}

void showHot(App& a) {
    Explorer& x = a.ui.explorer;
    const ExplorerGeom g = explorerGeom(a.ui, a.ed);
    if (x.hot >= 0) x.top = std::clamp(g.top, std::max(0, x.hot - g.room + 1), x.hot);
}

void barTo(App& a, float y) {   // the middle of the bar's handle to the mouse
    const ExplorerGeom g = explorerGeom(a.ui, a.ed);
    if (g.bar.h() <= 0) return;
    const int n = static_cast<int>(a.ui.explorer.found.size());
    const float row = (y - g.bar.y0) / g.bar.h() * static_cast<float>(n) - static_cast<float>(g.room) / 2;
    a.ui.explorer.top = std::clamp(static_cast<int>(std::lround(row)), 0, std::max(0, n - g.room));
}

int rowAt(const ExplorerGeom& g, float x, float y) {
    for (size_t k = 0; k < g.rows.size(); ++k)
        if (g.rows[k].has(x, y)) return g.top + static_cast<int>(k);
    return -1;
}

}  // namespace

/// Opened where it was the last time; with a text, a search over all parts.
void FrameDesk::openExplorer(App& a, const std::string& text) {
    showDialog(a, Surface::Explorer);
    Explorer& x = a.ui.explorer;
    const int hot = x.hot, top = x.top;
    const bool same = text.empty() || text == x.text;
    if (!same) x.text = text, x.group.clear(), x.section.clear();
    x.open = true;
    look(a);   // the library may have changed
    if (same && hot >= 0 && hot < static_cast<int>(x.found.size())) choose(a, hot), x.top = top;
    a.dirtyPicture_ = true;
}

void FrameDesk::explorerText(App& a, const std::string& text) {   // a search is over all parts
    Explorer& x = a.ui.explorer;
    x.text = text;
    x.group.clear();
    x.section.clear();
    look(a);
}

/// The chosen part goes to the mouse, over the drawing.
void FrameDesk::explorerPlace(App& a) {
    const Explorer& x = a.ui.explorer;
    if (x.hot < 0) return;
    const FinderRow r = x.found[static_cast<size_t>(x.hot)].part;
    a.captureLost();
    enterPlace(a, r.what, r.type);
    a.ui.placeModel = r.model;
    if (!r.model.empty()) a.ui.placePins = r.pins;
    a.ui.dialogs.active = Surface::Main;
    a.ui.dialogs.toMain = true;
}

void FrameDesk::explorerKey(App& a, int k, Mods m) {
    Explorer& x = a.ui.explorer;
    const int n = static_cast<int>(x.found.size());
    if (k == App::kEnter) {
        explorerPlace(a);
    } else if ((k == App::kUp || k == App::kDown) && n > 0) {
        choose(a, std::clamp(x.hot + (k == App::kUp ? -1 : 1), 0, n - 1));
        showHot(a);
    } else if (k == App::kTab) {   // the next area with something in it
        const int count = static_cast<int>(x.areas.size());
        int at = 0;
        while (at + 1 < count && (x.areas[static_cast<size_t>(at)].group != x.group || x.areas[static_cast<size_t>(at)].section != x.section)) ++at;
        for (int tries = 0; tries < count; ++tries) {
            at = (at + (m.shift ? count - 1 : 1)) % count;
            if (x.areas[static_cast<size_t>(at)].count > 0) break;
        }
        explorerArea(a, at);
    } else if (k == App::kBackspace && !x.text.empty()) {
        std::string t = x.text;
        while (!t.empty() && (static_cast<unsigned char>(t.back()) & 0xC0) == 0x80) t.pop_back();
        if (!t.empty()) t.pop_back();
        explorerText(a, m.ctrl ? std::string() : t);
    }
}

void FrameDesk::explorerArea(App& a, int index) {
    Explorer& x = a.ui.explorer;
    if (index < 0 || index >= static_cast<int>(x.areas.size())) return;
    const ExplorerArea to = x.areas[static_cast<size_t>(index)];
    x.group = to.group;
    x.section = to.section;
    look(a);
    int at = 0, end = 0;   // it and its sections in view
    for (size_t k = 0; k < x.areas.size(); ++k) {
        if (x.areas[k].group == to.group && x.areas[k].section == to.section) at = static_cast<int>(k);
        if (x.areas[k].group == to.group) end = static_cast<int>(k);
    }
    const int room = explorerGeom(a.ui, a.ed).areaRoom;
    x.areaTop = std::clamp(std::max(x.areaTop, end - room + 1), 0, at);
}

void FrameDesk::explorerPress(App& a, MouseButton b, float mx, float my) {
    Explorer& x = a.ui.explorer;
    if (b != MouseButton::Left) return;
    const ExplorerGeom g = explorerGeom(a.ui, a.ed);
    for (size_t k = 0; k < g.areas.size(); ++k)
        if (g.areas[k].has(mx, my)) return explorerArea(a, g.areaTop + static_cast<int>(k));
    for (int k = 0; k < 3; ++k)   // by name, voltage, current: up, down, as in the library
        if (g.columns[static_cast<size_t>(k)].has(mx, my)) {
            x.sort = x.sort == k + 1 ? -(k + 1) : x.sort == -(k + 1) ? 0 : k + 1;
            return look(a);
        }
    if (g.bar.has(mx, my)) {
        x.drag = true;
        return barTo(a, my);
    }
    if (g.place.has(mx, my)) return explorerPlace(a);
    if (g.use.has(mx, my)) {
        const std::string model = x.found[static_cast<size_t>(x.hot)].part.model;
        std::string error;
        if (a.ed.setField(a.ed.selectedParts()[0], "model", model, error)) a.sync();
        else a.say(error, true);
        return;
    }
    for (size_t k = 0; k < g.uses.size(); ++k)
        if (g.uses[k].has(mx, my)) return a.openExample(examples()[static_cast<size_t>(x.uses[k])].key);
    if (const int at = rowAt(g, mx, my); at >= 0) choose(a, at);
}

void FrameDesk::explorerTwice(App& a, float mx, float my) {
    if (rowAt(explorerGeom(a.ui, a.ed), mx, my) >= 0) explorerPlace(a);
}

bool FrameDesk::explorerMove(App& a, float y) {
    if (a.ui.explorer.drag) barTo(a, y);
    return a.ui.explorer.drag;
}

void FrameDesk::explorerWheel(App& a, float mx, int steps) {
    Explorer& x = a.ui.explorer;
    const ExplorerGeom g = explorerGeom(a.ui, a.ed);
    if (mx < g.table.x0 - 6) x.areaTop = std::clamp(g.areaTop - steps, 0, std::max(0, static_cast<int>(x.areas.size()) - g.areaRoom));
    else x.top = std::clamp(g.top - 3 * steps, 0, std::max(0, static_cast<int>(x.found.size()) - g.room));
}

}  // namespace ohm
