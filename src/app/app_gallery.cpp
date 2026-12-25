// src/app/app_gallery.cpp - the examples browser at work: opened with Ctrl+E or from the Examples menu, typed into,
// moved in with the arrow keys and the wheel; a click on a card or Enter opens the circuit.
#include "app_internal.h"

#include <algorithm>
#include <cmath>

namespace ohm {

namespace {

/// Looks again after the text or the area changed; the first card is the chosen one.
void lookAgain(Gallery& v) {
    v.areas = galleryAreas(v.text);
    v.found = galleryFind(v.group, v.text);
    v.hot = v.found.empty() ? -1 : 0;
    v.top = 0;
}

void showHot(UiState& ui) {
    const GalleryGeom g = galleryGeom(ui);
    if (ui.gallery.hot < 0) return;
    const int row = ui.gallery.hot / g.columns;
    ui.gallery.top = std::clamp(g.top, std::max(0, row - g.rows + 1), row);
}

int cardAt(const GalleryGeom& g, float x, float y) {
    for (size_t k = 0; k < g.cards.size(); ++k)
        if (g.cards[k].has(x, y)) return g.first() + static_cast<int>(k);
    return -1;
}

void barTo(UiState& ui, float y) {   // the middle of the bar's handle to the mouse
    const GalleryGeom g = galleryGeom(ui);
    if (g.bar.h() <= 0) return;
    const float row = (y - g.bar.y0) / g.bar.h() * static_cast<float>(g.total) - static_cast<float>(g.rows) / 2;
    ui.gallery.top = std::clamp(static_cast<int>(std::lround(row)), 0, std::max(0, g.total - g.rows));
}

}  // namespace

/// The examples browser at an area ("": all of them; "*": where it was the last time).
void App::openGallery(const std::string& area) {
    closeDialogs();
    captureLost();
    ui.menu.open = false;
    ui.mode = Mode::Select;
    ui.wireStarted = false;
    Gallery& v = ui.gallery;
    const int hot = v.hot, top = v.top;   // back where the person was
    const bool same = v.text.empty() && (area == "*" || area == v.group);
    v.text.clear();
    if (area != "*") v.group = area;
    lookAgain(v);
    if (same && hot < static_cast<int>(v.found.size())) v.hot = std::max(hot, 0), v.top = top;
    v.open = true;
    dirtyPicture_ = true;
}

void FrameDesk::galleryTake(App& a, int card) {
    Gallery& v = a.ui.gallery;
    if (card < 0 || card >= static_cast<int>(v.found.size())) return;
    v.hot = card;
    const std::string key = examples()[static_cast<size_t>(v.found[static_cast<size_t>(card)])].key;
    a.closeDialogs();
    a.openExample(key);
}

void FrameDesk::galleryText(App& a, const std::string& text) {   // a search is over all areas
    Gallery& v = a.ui.gallery;
    v.text = text;
    v.group.clear();
    lookAgain(v);
}

void FrameDesk::galleryKey(App& a, int k, Mods m) {
    Gallery& v = a.ui.gallery;
    const int n = static_cast<int>(v.found.size());
    if (k == App::kEnter) {
        galleryTake(a, v.hot);
    } else if ((k == App::kLeft || k == App::kRight || k == App::kUp || k == App::kDown) && n > 0) {
        const int columns = galleryGeom(a.ui).columns;
        const int to = v.hot + (k == App::kLeft ? -1 : k == App::kRight ? 1 : k == App::kUp ? -columns : columns);
        if (to >= 0 && to < n) v.hot = to;
        else if (k == App::kDown && v.hot / columns < (n - 1) / columns) v.hot = n - 1;   // the last row is short
        showHot(a.ui);
    } else if (k == App::kTab) {   // the next area with something in it
        const int count = static_cast<int>(v.areas.size());
        int at = 0;
        while (at + 1 < count && v.areas[static_cast<size_t>(at)].group != v.group) ++at;
        for (int tries = 0; tries < count; ++tries) {
            at = (at + (m.shift ? count - 1 : 1)) % count;
            if (v.areas[static_cast<size_t>(at)].count > 0) break;
        }
        v.group = v.areas[static_cast<size_t>(at)].group;
        lookAgain(v);
    } else if (k == App::kBackspace && !v.text.empty()) {
        std::string t = v.text;
        while (!t.empty() && (static_cast<unsigned char>(t.back()) & 0xC0) == 0x80) t.pop_back();
        if (!t.empty()) t.pop_back();
        galleryText(a, m.ctrl ? std::string() : t);
    }
}

void FrameDesk::galleryPress(App& a, MouseButton b, float x, float y) {
    Gallery& v = a.ui.gallery;
    const GalleryGeom g = galleryGeom(a.ui);
    if (!g.box.has(x, y) || (g.close.has(x, y) && b == MouseButton::Left)) return a.closeDialogs();
    if (b != MouseButton::Left) return;
    for (size_t k = 0; k < g.areas.size(); ++k)
        if (g.areas[k].has(x, y)) {
            v.group = v.areas[k].group;
            lookAgain(v);
            return;
        }
    if (g.bar.has(x, y)) {
        v.drag = true;
        barTo(a.ui, y);
        return;
    }
    galleryTake(a, g.open.has(x, y) ? v.hot : cardAt(g, x, y));
}

bool FrameDesk::galleryMove(App& a, float x, float y) {
    if (!a.ui.gallery.open) return false;
    if (a.ui.gallery.drag) barTo(a.ui, y);
    else if (const int at = cardAt(galleryGeom(a.ui), x, y); at >= 0) a.ui.gallery.hot = at;
    return a.ui.gallery.drag;
}

void FrameDesk::galleryWheel(App& a, float x, float y, int steps) {
    const GalleryGeom g = galleryGeom(a.ui);
    a.ui.gallery.top = std::clamp(g.top - steps, 0, std::max(0, g.total - g.rows));
    if (const int at = cardAt(galleryGeom(a.ui), x, y); at >= 0) a.ui.gallery.hot = at;
}

}  // namespace ohm
