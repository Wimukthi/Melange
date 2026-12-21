// src/app/render_dock.cpp - the docked panels' backgrounds, the grips in their headers, the palette's header, and the
// drop markers while a panel's window is dragged over the main window (layout_dock.cpp says where).
#include "render_internal.h"

#include "theme.h"

namespace ohm {

void drawPanelBack(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Rc& r, Surface p) {
    rt.FillRectangle(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), sc.brush(rt, theme::kPanel));
    ID2D1SolidColorBrush* line = sc.brush(rt, theme::kLine);
    if (line == nullptr) return;
    // A line on the edge towards the drawing, and one above a panel below another in its column.
    const Dock d = s.docks.of(p).side;
    if (d == Dock::Left) rt.DrawLine({r.x1 - 0.5f, r.y0}, {r.x1 - 0.5f, r.y1}, line, 1.0f);
    if (d == Dock::Right) rt.DrawLine({r.x0 + 0.5f, r.y0}, {r.x0 + 0.5f, r.y1}, line, 1.0f);
    if (d == Dock::Top) rt.DrawLine({r.x0, r.y1 - 0.5f}, {r.x1, r.y1 - 0.5f}, line, 1.0f);
    if (d == Dock::Bottom || ((d == Dock::Left || d == Dock::Right) && r.y0 > theme::kToolbarH + 1))
        rt.DrawLine({r.x0, r.y0 + 0.5f}, {r.x1, r.y0 + 0.5f}, line, 1.0f);
}

void drawPaletteHead(ID2D1RenderTarget& rt, StyleCache& sc, const UiLayout& l) {
    const Rc& r = l.palette;
    drawText(rt, sc, L"Parts", r.x0 + 12, r.y0 + 6, theme::kDim, theme::kFontSmall, r.w() - 20, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    rt.DrawLine({r.x0 + 8, r.y0 + theme::kPanelHeadH - 0.5f}, {r.x1 - 8, r.y0 + theme::kPanelHeadH - 0.5f}, sc.brush(rt, theme::kLine), 1.0f);
}

/// Six dots in the header's left margin: this is where the panel is picked up.
void drawGrip(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover) {
    ID2D1SolidColorBrush* ink = sc.brush(rt, hover ? theme::kAccent : theme::mix(theme::kPanel, theme::kText, 0.35));
    const float cy = b.r.y0 + std::min(b.r.h(), 28.0f) / 2;   // on the first row
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 2; ++j)
            rt.FillEllipse(D2D1::Ellipse({b.r.x0 + 3.0f + 3.5f * static_cast<float>(j), cy + 4.0f * static_cast<float>(i - 1)}, 1.1f, 1.1f), ink);
}

namespace {

const wchar_t* tabTitle(Tab t) { return t == Tab::Results ? L"Analyses" : t == Tab::Messages ? L"Messages" : L"Scope"; }

void drawVeil(ID2D1RenderTarget& rt, StyleCache& sc, const Rc& r) {
    const uint32_t accent = theme::kAccent, veil = (accent & 0x00FFFFFFu) | 0x40000000u;
    rt.FillRectangle(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), sc.brush(rt, veil));
    rt.DrawRectangle(D2D1::RectF(r.x0 + 1, r.y0 + 1, r.x1 - 1, r.y1 - 1), sc.brush(rt, accent), 2.0f);
}

}  // namespace

std::wstring tabDragHint(const UiState& s) {
    const Docks::TabDrag& d = s.docks.drag;
    const std::wstring n = d.tab == Tab::Messages ? L"the messages" : L"the analyses";
    using To = Docks::TabDrag::To;
    switch (d.to) {
        case To::Back: return L"Let go to put " + n + L" back with the live scope";
        case To::Join: return L"Let go to add " + n + L" to the second panel";
        case To::Window: return L"Let go to show " + n + L" in a window of their own (or move onto a marker to dock it there)";
        case To::Side:
            return L"Let go to show " + n + (d.side == Dock::Beside ? L" beside the scope" : d.side == Dock::Left ? L" on the left" : L" on the right");
        default: return L"Move " + n + L" onto a marker, or back onto their panel to leave them there";
    }
}

void drawDockMarkers(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s) {
    const Docks::TabDrag& td = s.docks.drag;
    const bool tab = td.tab != Tab::Scope;
    if (s.dockDrag == Surface::Main && !tab) return;
    const uint32_t accent = theme::kAccent;
    Docks with = s.docks;   // a tab dragged out: the markers as if the second panel were there already
    with.moved |= tabBit(td.tab);
    const Surface p = tab ? Surface::Tabs : s.dockDrag;
    const Dock target = tab ? (td.to == Docks::TabDrag::To::Side ? td.side : Dock::Float) : s.dockTarget;
    const std::vector<DockMarker> marks = dockMarkers(s, p, tab ? &with : nullptr);
    if (tab && td.to != Docks::TabDrag::To::None && td.to != Docks::TabDrag::To::Side) drawVeil(rt, sc, td.preview);
    for (const DockMarker& m : marks)   // where it would go, once
        if (m.side == target) {
            drawVeil(rt, sc, m.preview);
            break;
        }
    for (const DockMarker& m : marks) {
        const bool hot = m.side == target;
        const Rc& r = m.r;
        rt.FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), 5, 5),
                                sc.brush(rt, hot ? theme::mix(theme::kPanel, accent, 0.45) : theme::mix(theme::kPanel, theme::kText, 0.08)));
        rt.DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(r.x0 + 0.5f, r.y0 + 0.5f, r.x1 - 0.5f, r.y1 - 0.5f), 5, 5),
                                sc.brush(rt, hot ? theme::kText : accent), 1.5f);
        // A small window with the band the panel would take filled.
        const Rc w{r.x0 + 8, r.y0 + 9, r.x1 - 8, r.y1 - 9};
        Rc band = w;
        if (m.side == Dock::Left) band.x1 = w.x0 + w.w() * 0.35f;
        if (m.side == Dock::Right) band.x0 = w.x1 - w.w() * 0.35f;
        if (m.side == Dock::Top) band.y1 = w.y0 + w.h() * 0.4f;
        if (m.side == Dock::Bottom) band.y0 = w.y1 - w.h() * 0.4f;
        if (m.side == Dock::Beside) band = {w.x0 + w.w() * 0.5f, w.y1 - w.h() * 0.4f, w.x1, w.y1};
        rt.FillRectangle(D2D1::RectF(band.x0, band.y0, band.x1, band.y1), sc.brush(rt, hot ? theme::kText : accent));
        rt.DrawRectangle(D2D1::RectF(w.x0, w.y0, w.x1, w.y1), sc.brush(rt, theme::kText), 1.0f);
        if (m.side == Dock::Beside) rt.DrawLine({w.x0, band.y0}, {w.x1, band.y0}, sc.brush(rt, theme::kText), 1.0f);
    }
    if (!tab) return;
    // The tab itself, under the mouse, and what letting go does.
    const std::wstring name = tabTitle(td.tab), hint = tabDragHint(s);
    float nw = 0, nh = 0, hw = 0, hh = 0;
    textSize(sc, name, theme::kFont, DWRITE_FONT_WEIGHT_SEMI_BOLD, nw, nh);
    textSize(sc, hint, theme::kFontSmall, DWRITE_FONT_WEIGHT_NORMAL, hw, hh);
    const Rc g{td.x + 10, td.y + 8, td.x + 10 + nw + 24, td.y + 8 + theme::kScopeHeaderH};
    rt.FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(g.x0, g.y0, g.x1, g.y1), 4, 4), sc.brush(rt, theme::mix(theme::kPanel, accent, 0.55)));
    rt.DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(g.x0 + 0.5f, g.y0 + 0.5f, g.x1 - 0.5f, g.y1 - 0.5f), 4, 4), sc.brush(rt, theme::kText), 1.0f);
    drawText(rt, sc, name, g.x0 + 12, g.y0 + (g.h() - nh) / 2, theme::kText, theme::kFont, nw + 4, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    const Rc t{g.x0, g.y1 + 4, g.x0 + hw + 16, g.y1 + 8 + hh};
    rt.FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(t.x0, t.y0, t.x1, t.y1), 3, 3), sc.brush(rt, theme::mix(theme::kPanel, theme::kText, 0.1)));
    drawText(rt, sc, hint, t.x0 + 8, t.y0 + 2, theme::kText, theme::kFontSmall, hw + 4);
}

/// The icon beside Undock (layout_frame.cpp, key split|N): two panes, the one it would go to filled.
void drawSplitIcons(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Rc* within) {
    for (const Button& b : l.buttons) {
        if (b.act != Act::Math || b.key.rfind("split|", 0) != 0 || (within != nullptr && !within->has(b.r.x0 + 1, b.r.y0 + 1))) continue;
        const bool hot = b.r.has(s.mouseX, s.mouseY);
        if (hot) rt.FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(b.r.x0, b.r.y0, b.r.x1, b.r.y1), 3, 3), sc.brush(rt, theme::mix(theme::kPanel, theme::kText, 0.12)));
        const float cx = (b.r.x0 + b.r.x1) / 2, cy = (b.r.y0 + b.r.y1) / 2;
        const Rc w{cx - 6, cy - 5, cx + 6, cy + 5};
        ID2D1SolidColorBrush* ink = sc.brush(rt, hot ? theme::kText : theme::mix(theme::kPanel, theme::kText, 0.6));
        const bool back = s.docks.swapped;   // in the second panel: the left pane, back to the scope
        rt.FillRectangle(back ? D2D1::RectF(w.x0, w.y0, cx, w.y1) : D2D1::RectF(cx, w.y0, w.x1, w.y1), ink);
        rt.DrawRectangle(D2D1::RectF(w.x0 + 0.5f, w.y0 + 0.5f, w.x1 - 0.5f, w.y1 - 0.5f), ink, 1.0f);
    }
}

}  // namespace ohm
