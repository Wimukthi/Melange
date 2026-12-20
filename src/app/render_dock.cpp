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
    const float cy = b.r.y0 + b.r.h() / 2;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 2; ++j)
            rt.FillEllipse(D2D1::Ellipse({b.r.x0 + 3.0f + 3.5f * static_cast<float>(j), cy + 4.0f * static_cast<float>(i - 1)}, 1.1f, 1.1f), ink);
}

void drawDockMarkers(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s) {
    if (s.dockDrag == Surface::Main) return;
    const uint32_t accent = theme::kAccent;
    const uint32_t veil = (accent & 0x00FFFFFFu) | 0x40000000u;
    for (const DockMarker& m : dockMarkers(s, s.dockDrag))   // where it would go, once
        if (m.side == s.dockTarget) {
            rt.FillRectangle(D2D1::RectF(m.preview.x0, m.preview.y0, m.preview.x1, m.preview.y1), sc.brush(rt, veil));
            rt.DrawRectangle(D2D1::RectF(m.preview.x0 + 1, m.preview.y0 + 1, m.preview.x1 - 1, m.preview.y1 - 1), sc.brush(rt, accent), 2.0f);
            break;
        }
    for (const DockMarker& m : dockMarkers(s, s.dockDrag)) {
        const bool hot = m.side == s.dockTarget;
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
        rt.FillRectangle(D2D1::RectF(band.x0, band.y0, band.x1, band.y1), sc.brush(rt, hot ? theme::kText : accent));
        rt.DrawRectangle(D2D1::RectF(w.x0, w.y0, w.x1, w.y1), sc.brush(rt, theme::kText), 1.0f);
    }
}

}  // namespace ohm
