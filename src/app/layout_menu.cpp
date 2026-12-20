// src/app/layout_menu.cpp - the surfaces (the main window and the detached panels' windows), and where the open
// context menu is: its box, kept inside the surface it was opened on, and its rows.  Drawing (render_menu.cpp) and
// clicking (app_menu.cpp) both use it.
#include "ui.h"

#include <algorithm>

namespace ohm {

namespace {

constexpr float kRowH = 26, kSepH = 9, kPad = 4;

/// Characters of UTF-8 text (an ellipsis is one).
size_t chars(const std::string& s) {
    size_t n = 0;
    for (const char c : s)
        if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) ++n;
    return n;
}

}  // namespace

Rc surfaceRect(const UiState& s, Surface which) {
    switch (which) {
        case Surface::Scope:   // while swapped, the second panel's window plays the scope's, and the other way round
        case Surface::Tabs: {
            const float x = (which == Surface::Tabs) != s.docks.swapped ? kTabsFloatX : kScopeFloatX;
            const PanelPlace& p = s.docks.of(which);
            return {x, 0, x + std::max(p.fw, 320.0f), std::max(p.fh, 160.0f)};
        }
        case Surface::Props: return {kPropsFloatX, 0, kPropsFloatX + std::max(s.docks.props.fw, 200.0f), std::max(s.docks.props.fh, 200.0f)};
        case Surface::Palette: return {kPaletteFloatX, 0, kPaletteFloatX + std::max(s.docks.palette.fw, 120.0f), std::max(s.docks.palette.fh, 200.0f)};
        default: return {0, 0, s.w, s.h};
    }
}

Surface surfaceAt(const UiState& s, float x, float) {
    if (x >= kTabsFloatX) return s.docks.swapped ? Surface::Scope : s.docks.floating(Surface::Tabs) ? Surface::Tabs : Surface::Main;
    if (s.docks.floating(Surface::Palette) && x >= kPaletteFloatX) return Surface::Palette;
    if (s.docks.floating(Surface::Props) && x >= kPropsFloatX && x < kPaletteFloatX) return Surface::Props;
    if (x >= kScopeFloatX && x < kPropsFloatX)
        return s.docks.swapped ? (s.docks.floating(Surface::Tabs) ? Surface::Tabs : Surface::Main) : s.docks.floating(Surface::Scope) ? Surface::Scope : Surface::Main;
    return Surface::Main;
}

MenuGeom menuGeom(const UiState& s) {
    MenuGeom g;
    const ContextMenu& m = s.menu;
    if (!m.open || m.items.empty()) return g;
    size_t label = 0, shortcut = 0;
    float h = 2 * kPad;
    for (const MenuItem& it : m.items) {
        label = std::max(label, chars(it.label));
        shortcut = std::max(shortcut, chars(it.shortcut));
        h += it.label.empty() ? kSepH : kRowH;
    }
    // A check column, the labels, a gap and the shortcuts: about 7 px a character at the menu's 13 px font.
    float w = 30 + 7.0f * static_cast<float>(label) + 16;
    if (shortcut > 0) w += 24 + 6.5f * static_cast<float>(shortcut);
    w = std::max(w, 170.0f);
    // Below and right of the click; above or left of it when there is no room, and never outside its window.
    const Rc a = surfaceRect(s, surfaceAt(s, m.x, m.y));
    float x = m.x + 2, y = m.y + 2;
    if (x + w > a.x1 - 2) x = m.x - w - 2;
    if (y + h > a.y1 - 2) y = m.y - h - 2;
    x = std::clamp(x, a.x0 + 2, std::max(a.x0 + 2, a.x1 - w - 2));
    y = std::clamp(y, a.y0 + 2, std::max(a.y0 + 2, a.y1 - h - 2));
    g.box = {x, y, x + w, y + h};
    float top = y + kPad;
    for (const MenuItem& it : m.items) {
        const float rh = it.label.empty() ? kSepH : kRowH;
        g.rows.push_back({x + kPad, top, x + w - kPad, top + rh});
        top += rh;
    }
    return g;
}

int menuItemAt(const UiState& s, float x, float y) {
    const MenuGeom g = menuGeom(s);
    for (size_t i = 0; i < g.rows.size(); ++i) {
        const MenuItem& it = s.menu.items[i];
        if (g.rows[i].has(x, y) && !it.label.empty() && it.enabled) return static_cast<int>(i);
    }
    return -1;
}

int menuStep(const ContextMenu& m, int from, int step) {
    const int n = static_cast<int>(m.items.size());
    if (n == 0) return -1;
    int i = from < 0 ? (step > 0 ? -1 : n) : from;
    for (int k = 0; k < n; ++k) {
        i = ((i + step) % n + n) % n;
        if (!m.items[static_cast<size_t>(i)].label.empty() && m.items[static_cast<size_t>(i)].enabled) return i;
    }
    return -1;
}

}  // namespace ohm
