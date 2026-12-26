// src/app/render_dialog.cpp - render_dialog.h.
#include "render_dialog.h"

#include "explorer.h"
#include "gallery.h"

#include <algorithm>
#include <cmath>

namespace ohm {

namespace {

constexpr float kCaption = 32;

/// Where a picture shows a dialog's window, without its title bar.
Rc pictureOf(const UiState& s, Surface d) {
    const Rc b = dialogBox(s, d);
    const float x = std::round((s.w - b.w()) / 2), y = std::round((s.h - b.h() - kCaption) / 2) + kCaption;
    return { x, y, x + b.w(), y + b.h() };
}

}  // namespace

void drawDialog(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Editor& e, Surface d) {
    const Rc a = surfaceRect(s, d);
    rt.FillRectangle(D2D1::RectF(a.x0, a.y0, a.x1, a.y1), sc.brush(rt, theme::kPanel));
    if (!dialogOpen(s, e, d)) return;   // its window is about to close
    switch (d) {
        case Surface::Find: drawFinder(rt, sc, s); break;
        case Surface::Examples: drawGallery(rt, sc, s); break;
        case Surface::Component: drawComponentForm(rt, sc, s); break;
        case Surface::Settings: drawSettings(rt, sc, s); break;
        case Surface::About: drawAbout(rt, sc, s); break;
        case Surface::Source: drawSource(rt, sc, s, e); break;
        case Surface::Explorer: drawExplorer(rt, sc, s, e); break;
        default: break;
    }
    if (surfaceAt(s, s.edit.anchor.x0, s.edit.anchor.y0) == d) drawEditCard(rt, sc, s);
    if (s.menu.open && surfaceAt(s, s.menu.x, s.menu.y) == d) drawMenu(rt, sc, s);
}

void placeDialogs(UiState& s, const Editor& e) {
    const float mx = s.mouseX, my = s.mouseY;
    for (const Surface d : kDialogs) {
        if (!dialogOpen(s, e, d)) continue;
        DialogPlace& p = s.dialogs.of(d);
        p.w = std::min(p.w, s.w - 40);
        p.h = std::min(p.h, s.h - 40 - kCaption);
        if (const Rc at = pictureOf(s, d); at.has(mx, my)) s.mouseX = mx - at.x0 + dialogX(d), s.mouseY = my - at.y0;
    }
}

void drawDialogFrames(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Editor& e) {
    D2D1_MATRIX_3X2_F was;
    rt.GetTransform(&was);
    for (const Surface d : kDialogs) {
        if (!dialogOpen(s, e, d)) continue;
        const Rc at = pictureOf(s, d), a = dialogBox(s, d);
        for (int k = 5; k >= 1; --k) {
            const float o = static_cast<float>(k) * 3;
            rt.FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(at.x0 - o, at.y0 - kCaption - o / 2, at.x1 + o, at.y1 + o * 1.4f), 10, 10), sc.brush(rt, 0x18000000u));
        }
        rt.FillRectangle(D2D1::RectF(at.x0, at.y0 - kCaption, at.x1, at.y0), sc.brush(rt, theme::mix(theme::kPanel, theme::kBg, 0.6)));
        drawText(rt, sc, wide(dialogTitle(s, e, d)), at.x0 + 12, at.y0 - kCaption + 8, theme::kText, 12, at.w() - 60);
        const float cx = at.x1 - 23, cy = at.y0 - kCaption / 2;
        rt.DrawLine({ cx - 5, cy - 5 }, { cx + 5, cy + 5 }, sc.brush(rt, theme::kText), 1);
        rt.DrawLine({ cx - 5, cy + 5 }, { cx + 5, cy - 5 }, sc.brush(rt, theme::kText), 1);
        rt.SetTransform(D2D1::Matrix3x2F::Translation(at.x0 - a.x0, at.y0) * *D2D1::Matrix3x2F::ReinterpretBaseType(&was));
        rt.PushAxisAlignedClip(D2D1::RectF(a.x0, a.y0, a.x1, a.y1), D2D1_ANTIALIAS_MODE_ALIASED);
        drawDialog(rt, sc, s, e, d);
        rt.PopAxisAlignedClip();
        rt.SetTransform(was);
        rt.DrawRectangle(D2D1::RectF(at.x0 - 0.5f, at.y0 - kCaption - 0.5f, at.x1 + 0.5f, at.y1 + 0.5f), sc.brush(rt, theme::mix(theme::kLine, theme::kText, 0.2)), 1);
    }
}

}  // namespace ohm
