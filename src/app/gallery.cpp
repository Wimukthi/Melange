// src/app/gallery.cpp - the examples browser: which circuits a text finds, and where everything is.
#include "gallery.h"

#include "ui.h"

#include <algorithm>
#include <cctype>

namespace ohm {

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::vector<std::string> wordsOf(const std::string& text) {
    std::vector<std::string> words(1);
    for (const char c : lower(text)) {
        if (c != ' ') words.back() += c;
        else if (!words.back().empty()) words.emplace_back();
    }
    if (words.back().empty()) words.pop_back();
    return words;
}

/// What a circuit is found by besides its title.
std::string wordsIn(const Example& e) {
    std::string all = e.key + " " + e.group + " " + e.description;
    for (const Part& p : e.schematic.parts) {
        if (p.type != Part::Type::Component) continue;
        const TypeInfo* t = findType(p.comp.type);
        all += " " + p.comp.model + " " + p.comp.subckt + (t != nullptr && p.comp.type != "X" ? " " + t->title : "");
    }
    return lower(all);
}

/// 0: a word is missing; 2: one is in the title; 1: all are elsewhere.
int fits(const Example& e, const std::vector<std::string>& words) {
    if (words.empty()) return 1;
    const std::string title = lower(e.name), rest = wordsIn(e);
    int best = 1;
    for (const std::string& w : words) {
        if (title.find(w) != std::string::npos) best = 2;
        else if (rest.find(w) == std::string::npos) return 0;
    }
    return best;
}

std::string areaOf(const Example& e) { return e.group.empty() ? "Other" : e.group; }

}  // namespace

std::vector<GalleryArea> galleryAreas(const std::string& text) {
    const std::vector<std::string> words = wordsOf(text);
    std::vector<GalleryArea> out = { { "", "All examples", 0 } };
    for (const Example& e : examples()) {
        const std::string area = areaOf(e);
        auto it = std::find_if(out.begin() + 1, out.end(), [&](const GalleryArea& a) { return a.group == area; });
        if (it == out.end()) it = out.insert(out.end(), { area, area, 0 });
        if (fits(e, words) == 0) continue;
        ++it->count;
        ++out[0].count;
    }
    return out;
}

std::vector<int> galleryFind(const std::string& group, const std::string& text) {
    const std::vector<std::string> words = wordsOf(text);
    std::vector<int> best, others;
    const std::vector<Example>& all = examples();
    for (size_t k = 0; k < all.size(); ++k) {
        if (!group.empty() && areaOf(all[k]) != group) continue;
        const int how = fits(all[k], words);
        if (how > 0) (how == 2 ? best : others).push_back(static_cast<int>(k));
    }
    best.insert(best.end(), others.begin(), others.end());
    return best;
}

GalleryGeom galleryGeom(const UiState& s) {
    GalleryGeom g;
    if (!s.gallery.open) return g;
    constexpr float kHead = 58, kFoot = 92, kGap = 12, kCardW = 236, kTitle = 30;
    const float w = std::min(1320.0f, s.w - 48), h = std::min(900.0f, s.h - 48);
    const float x = (s.w - w) / 2, y = (s.h - h) / 2;
    g.box = { x, y, x + w, y + h };
    g.close = { x + w - 42, y + 14, x + w - 14, y + 42 };
    const float listW = std::clamp(w * 0.2f, 130.0f, 220.0f);
    g.list = { x + 10, y + kHead, x + 10 + listW, y + h - kFoot };
    g.grid = { g.list.x1 + 14, y + kHead, x + w - 24, y + h - kFoot - 10 };
    g.input = { g.grid.x0, y + 13, std::min(g.close.x0 - 20, g.grid.x0 + 460), y + 44 };
    g.foot = { x, y + h - kFoot, x + w, y + h };
    g.open = { x + w - 124, g.foot.y0 + 14, x + w - 16, g.foot.y0 + 46 };

    const size_t areas = s.gallery.areas.size();
    const float row = std::min(28.0f, g.list.h() / static_cast<float>(std::max<size_t>(areas, 1)));
    for (size_t k = 0; k < areas; ++k) g.areas.push_back({ g.list.x0, g.list.y0 + row * static_cast<float>(k), g.list.x1, g.list.y0 + row * static_cast<float>(k + 1) });

    const int n = static_cast<int>(s.gallery.found.size());
    g.columns = std::max(1, static_cast<int>((g.grid.w() + kGap) / (kCardW + kGap)));
    const float cw = (g.grid.w() + kGap) / static_cast<float>(g.columns) - kGap;
    g.rows = std::max(1, static_cast<int>((g.grid.h() + kGap) / (cw * 0.6f + kTitle + kGap)));
    const float ch = (g.grid.h() + kGap) / static_cast<float>(g.rows) - kGap;   // the rows fill the height
    g.total = (n + g.columns - 1) / g.columns;
    g.top = std::clamp(s.gallery.top, 0, std::max(0, g.total - g.rows));
    for (int k = 0; k < g.rows * g.columns && g.first() + k < n; ++k) {
        const float cx = g.grid.x0 + (cw + kGap) * static_cast<float>(k % g.columns), cy = g.grid.y0 + (ch + kGap) * static_cast<float>(k / g.columns);
        g.cards.push_back({ cx, cy, cx + cw, cy + ch });
    }
    if (g.total > g.rows) g.bar = { x + w - 18, g.grid.y0, x + w - 6, g.grid.y1 };
    return g;
}

}  // namespace ohm
