// src/app/render_gallery.cpp - draws the examples browser.  A card's picture is the window's own drawing of the circuit,
// made once and kept as a bitmap in the StyleCache until the colours, the card's size or the render target change.
#include "gallery.h"

#include "help_text.h"
#include "render_internal.h"

#include <algorithm>

namespace ohm {

namespace {

D2D1_ROUNDED_RECT rounded(const Rc& r, float radius) { return D2D1::RoundedRect(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), radius, radius); }

/// The whole drawing, as large as it fits, in a target or a part of it of that size at (x, y).
void drawSmall(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Schematic& all, float x, float y, float w, float h, float most = 1) {
    double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
    const auto add = [&](double ax, double ay, double bx, double by) { x0 = std::min(x0, ax), y0 = std::min(y0, ay), x1 = std::max(x1, bx), y1 = std::max(y1, by); };
    for (const Part& p : all.parts) {
        const Box b = partBox(p);
        add(b.x0 - 1.5, b.y0 - 1, b.x1 + 3.5, b.y1 + 0.5);   // and its name beside it
    }
    for (const Wire& k : all.wires) add(std::min(k.a.x, k.b.x), std::min(k.a.y, k.b.y), std::max(k.a.x, k.b.x), std::max(k.a.y, k.b.y));
    if (x1 <= x0 || y1 <= y0) return;
    UiState u;
    u.prefs = s.prefs;
    u.prefs.grid = 3;
    u.prefs.dots = 0;
    u.zoom = 14;
    const float scale = std::min({ (w - 12) / static_cast<float>((x1 - x0) * u.zoom), (h - 12) / static_cast<float>((y1 - y0) * u.zoom), most });
    u.originX = -(x0 + x1) / 2 * u.zoom;
    u.originY = -(y0 + y1) / 2 * u.zoom;
    u.prefs.wireWidth = std::min(3.0, std::max(static_cast<double>(symbolStrokeWidth(u.zoom)), 0.9 / scale));   // lines one can see
    UiLayout l;
    l.canvas = { -w / 2 / scale, -h / 2 / scale, w / 2 / scale, h / 2 / scale };
    Editor ed;
    ed.load(all);
    static const Engine idle;
    D2D1_MATRIX_3X2_F was;
    rt.GetTransform(&was);
    rt.SetTransform(D2D1::Matrix3x2F::Scale(scale, scale) * D2D1::Matrix3x2F::Translation(x + w / 2, y + h / 2) * *D2D1::Matrix3x2F::ReinterpretBaseType(&was));
    drawCanvas(rt, sc, u, l, ed, idle);
    rt.SetTransform(was);
}

/// Kept as a bitmap under its key.
void drawThumb(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const std::string& key, const Schematic& all, const Rc& at, float most = 1) {
    const uint32_t look = theme::kCanvas ^ (theme::kPart * 3u) ^ (theme::kWireIdle * 5u) ^ (theme::kText * 7u);
    if (sc.pictureLook != look || sc.pictureW != at.w() || sc.pictureH != at.h()) {
        sc.pictures.clear();
        sc.pictureLook = look, sc.pictureW = at.w(), sc.pictureH = at.h();
    }
    Microsoft::WRL::ComPtr<ID2D1Bitmap>& kept = sc.pictures[key];
    if (kept == nullptr) {
        Microsoft::WRL::ComPtr<ID2D1BitmapRenderTarget> to;
        if (SUCCEEDED(rt.CreateCompatibleRenderTarget(D2D1::SizeF(at.w(), at.h()), &to)) && to != nullptr) {
            to->BeginDraw();
            to->Clear(colorF(theme::kCanvas));
            drawSmall(*to.Get(), sc, s, all, 0, 0, at.w(), at.h(), most);
            if (FAILED(to->EndDraw()) || FAILED(to->GetBitmap(&kept))) kept = nullptr;
        }
    }
    if (kept != nullptr) rt.DrawBitmap(kept.Get(), D2D1::RectF(at.x0, at.y0, at.x1, at.y1));
    else drawSmall(rt, sc, s, all, at.x0, at.y0, at.w(), at.h(), most);
}

void drawAreas(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const GalleryGeom& g) {
    const Gallery& v = s.gallery;
    for (size_t k = 0; k < g.areas.size(); ++k) {
        const Rc& r = g.areas[k];
        const GalleryArea& a = v.areas[k];
        const bool on = a.group == v.group, hover = r.has(s.mouseX, s.mouseY);
        if (on || hover) rt.FillRoundedRectangle(rounded({ r.x0, r.y0 + 1, r.x1, r.y1 - 1 }, 4), sc.brush(rt, theme::mix(theme::kPanel, on ? theme::kAccent : theme::kText, on ? 0.3 : 0.1)));
        const uint32_t ink = a.count == 0 ? theme::kDim : on ? theme::bright() : theme::kText;
        const std::wstring n = std::to_wstring(a.count);
        float w = 0, h = 0;
        textSize(sc, n, theme::kFontSmall, DWRITE_FONT_WEIGHT_NORMAL, w, h);
        drawText(rt, sc, n, r.x1 - 10 - w, (r.y0 + r.y1 - h) / 2, theme::kDim, theme::kFontSmall, w + 2);
        const float room = r.w() - 30 - w;
        textSize(sc, L"X", theme::kFont, DWRITE_FONT_WEIGHT_NORMAL, w, h);
        drawText(rt, sc, wide(a.name), r.x0 + 10, (r.y0 + r.y1 - h) / 2, ink, theme::kFont, room, on ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL);
    }
}

void drawFoot(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const GalleryGeom& g) {
    const Gallery& v = s.gallery;
    rt.DrawLine({ g.foot.x0 + 1, g.foot.y0 }, { g.foot.x1 - 1, g.foot.y0 }, sc.brush(rt, theme::kLine), 1);
    drawText(rt, sc, L"Enter or a click opens it", g.open.x0 - 26, g.foot.y1 - 38, theme::kDim, theme::kFontSmall, 140);
    drawText(rt, sc, L"Tab: next area   Esc: close", g.open.x0 - 26, g.foot.y1 - 22, theme::kDim, theme::kFontSmall, 148);
    if (v.hot < 0 || v.hot >= static_cast<int>(v.found.size())) return;
    const Example& e = examples()[static_cast<size_t>(v.found[static_cast<size_t>(v.hot)])];
    const float x = g.foot.x0 + 18, w = g.open.x0 - 46 - x;
    drawText(rt, sc, wide(e.name), x, g.foot.y0 + 9, theme::kText, 13, w, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    std::vector<std::string> lines = wrapLines(e.description, static_cast<size_t>(std::max(30.0f, w / 5.9f)));
    if (lines.size() > 4) {
        lines.resize(4);
        lines[3] += " …";
    }
    for (size_t k = 0; k < lines.size(); ++k)
        drawText(rt, sc, wide(lines[k]), x, g.foot.y0 + 27 + 15 * static_cast<float>(k), theme::mix(theme::kDim, theme::kText, 0.5), theme::kFontSmall, w);
    const bool hover = g.open.has(s.mouseX, s.mouseY);
    rt.FillRoundedRectangle(rounded(g.open, 4), sc.brush(rt, theme::mix(theme::kPanel, theme::kAccent, hover ? 0.45 : 0.3)));
    rt.DrawRoundedRectangle(rounded(g.open, 4), sc.brush(rt, theme::kAccent), 1);
    drawCentered(rt, sc, L"Open", g.open, theme::kText, theme::kFont);
}

}  // namespace

void drawSearchBox(ID2D1RenderTarget& rt, StyleCache& sc, const std::string& text, const wchar_t* hint, const Rc& r) {
    rt.FillRoundedRectangle(rounded(r, 4), sc.brush(rt, boxColour()));
    rt.DrawRoundedRectangle(rounded(r, 4), sc.brush(rt, theme::kAccent), 1.2f);
    float w = 0, h = 0;
    textSize(sc, wide(text.empty() ? "X" : text), 14, DWRITE_FONT_WEIGHT_NORMAL, w, h);
    const float x = r.x0 + 10, y = (r.y0 + r.y1 - h) / 2, room = r.w() - 20;
    if (text.empty()) drawText(rt, sc, hint, x + 3, y, theme::kDim, 14, room);
    else drawText(rt, sc, wide(text), x, y, theme::kText, 14, room);
    float caret = text.empty() ? x : x + std::min(w, room) + 1;
    for (size_t k = text.size(); k > 0 && text[k - 1] == ' '; --k) caret += 4;   // trailing blanks have no measured width
    caret = std::min(caret, r.x1 - 6);
    rt.DrawLine({ caret, r.y0 + 7 }, { caret, r.y1 - 7 }, sc.brush(rt, theme::kAccent), 1.4f);
}

void drawPart(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Library& lib, const FinderRow& r, const Rc& at) {
    const std::string key = std::to_string(static_cast<int>(r.what)) + " " + r.type + " " + r.model;
    Schematic one;
    if (sc.pictures.count(key) == 0) {
        Editor ed;
        ed.setLibrary(lib);
        (void)ed.place(r.what, r.type, { 0, 0 }, 0, r.model);
        one = ed.doc();
    }
    drawThumb(rt, sc, s, key, one, at, 2);
    rt.DrawRoundedRectangle(rounded(at, 4), sc.brush(rt, theme::kLine), 1);
}

void drawGallery(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s) {
    const Gallery& v = s.gallery;
    const GalleryGeom g = galleryGeom(s);
    drawSearchBox(rt, sc, v.text, L"Type to search: amplifier, LED, 555, filter…", g.input);
    drawAreas(rt, sc, s, g);

    for (size_t k = 0; k < g.cards.size(); ++k) {
        const Rc& r = g.cards[k];
        const int i = g.first() + static_cast<int>(k);
        const Example& e = examples()[static_cast<size_t>(v.found[static_cast<size_t>(i)])];
        const bool hot = i == v.hot;
        rt.FillRoundedRectangle(rounded(r, 6), sc.brush(rt, theme::mix(theme::kPanel, hot ? theme::kAccent : theme::kText, hot ? 0.25 : 0.05)));
        drawThumb(rt, sc, s, e.key, e.schematic, { r.x0 + 4, r.y0 + 4, r.x1 - 4, r.y1 - 28 });
        rt.DrawRoundedRectangle(rounded(r, 6), sc.brush(rt, hot ? theme::kAccent : theme::kLine), hot ? 2.0f : 1.0f);
        drawText(rt, sc, wide(e.name), r.x0 + 9, r.y1 - 23, hot ? theme::bright() : theme::kText, theme::kFont, r.w() - 18);
    }
    if (v.found.empty())
        drawCentered(rt, sc, v.group.empty() ? L"No example has all of these words" : L"Nothing in this area; choose All examples", { g.grid.x0, g.grid.y0, g.grid.x1, g.grid.y0 + 120 }, theme::kDim, 14);
    if (g.bar.w() > 0) {
        const float n = static_cast<float>(g.total), a = g.bar.y0 + g.bar.h() * static_cast<float>(g.top) / n;
        const bool lit = v.drag || g.bar.has(s.mouseX, s.mouseY);
        rt.FillRoundedRectangle(rounded({ g.bar.x0 + 3, a, g.bar.x1 - 3, a + g.bar.h() * static_cast<float>(g.rows) / n }, 3), sc.brush(rt, theme::mix(theme::kLine, theme::kText, lit ? 0.5 : 0.25)));
    }
    drawFoot(rt, sc, s, g);
}

}  // namespace ohm
