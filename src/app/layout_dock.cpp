// src/app/layout_dock.cpp - where the docked panels go.  The panels docked left and right make full-height columns
// between the toolbar and the status bar; panels sharing a column share its height evenly, in their order.  Between
// the columns, the scope docked on top or below takes its share of the height (UiState::scopeShare), with the
// splitter that resizes it; the drawing has the rest.  Each column has a splitter on its inner edge too.  While a
// panel's window is dragged, markers show where it may go: a cross in the middle of the drawing and one at the middle
// of each edge of the window, each with the place the panel would then take.
#include "ui.h"

#include "theme.h"

#include <algorithm>
#include <cmath>

namespace ohm {

const char* panelName(Surface s) {
    return s == Surface::Palette ? "palette" : s == Surface::Scope ? "scope" : s == Surface::Props ? "props" : s == Surface::Tabs ? "tabs" : "main";
}

const char* dockName(Dock d) {
    switch (d) {
        case Dock::Left: return "left";
        case Dock::Right: return "right";
        case Dock::Top: return "top";
        case Dock::Bottom: return "bottom";
        case Dock::Beside: return "beside";
        default: return "float";
    }
}

bool dockOf(const std::string& name, Dock& d) {
    for (const Dock k : {Dock::Left, Dock::Right, Dock::Top, Dock::Bottom, Dock::Float, Dock::Beside})
        if (name == dockName(k)) {
            d = k;
            return true;
        }
    return false;
}

bool dockAllowed(Surface p, Dock d) {
    if (p == Surface::Main) return false;
    if (d == Dock::Beside) return p == Surface::Tabs;
    return p == Surface::Scope || d == Dock::Left || d == Dock::Right || d == Dock::Float;
}

float minWidth(Surface p) { return p == Surface::Palette ? 120.0f : p == Surface::Props ? 200.0f : 440.0f; }   // Tabs as Scope: swapping keeps the layout

Surface realPanel(const UiState& s, Surface p) {
    if (!s.docks.swapped) return p;
    return p == Surface::Scope ? Surface::Tabs : p == Surface::Tabs ? Surface::Scope : p;
}

void swapPanels(UiState& s) {
    Docks& d = s.docks;
    std::swap(s.tab, d.tab2);
    std::swap(d.scope, d.tabs);
    d.moved = ~d.moved & 0xFu;
    d.swapped = !d.swapped;
}

bool tabShown(const UiState& s, Tab t) { return s.tab == t || ((s.docks.moved & tabBit(t)) != 0 && s.docks.tab2 == t); }

namespace {

/// The layout with the panels as `docks` says (the rest of s as it is: no copy of the whole state for the markers).
DockGeom geomOf(const UiState& s, const Docks& docks) {
    DockGeom g;
    const float w = std::max(s.w, 480.0f), h = std::max(s.h, 360.0f);
    const float midY0 = theme::kToolbarH, midY1 = h - theme::kStatusH;
    // The columns: their panels in order, the widest one's width.
    float colW[2] = {0, 0};
    std::vector<Surface> col[2];
    // The panel beside the scope (Scope or Tabs: while swapped, the second panel plays the scope) and its partner.
    Surface bes = Surface::Main, partner = Surface::Main;
    for (const Surface p : {Surface::Scope, Surface::Tabs})
        if (docks.present(p) && docks.of(p).side == Dock::Beside) bes = p, partner = p == Surface::Scope ? Surface::Tabs : Surface::Scope;
    const auto sideOf = [&](Surface p) {   // beside a panel in a column: in that column; beside a floating one: right
        const Dock d = docks.of(p).side;
        if (p != bes) return d;
        const Dock ps = docks.of(partner).side;
        return ps == Dock::Left || ps == Dock::Right ? ps : ps == Dock::Float ? Dock::Right : Dock::Beside;
    };
    const auto orderOf = [&](Surface p) { return p == bes && sideOf(p) == docks.of(partner).side ? docks.of(partner).order : docks.of(p).order; };
    for (const Surface p : kPanels) {
        const PanelPlace& pl = docks.of(p);
        const Dock side = sideOf(p);
        if (!docks.present(p) || (side != Dock::Left && side != Dock::Right)) continue;
        const int c = side == Dock::Right;
        col[c].push_back(p);
        colW[c] = std::max(colW[c], std::max(pl.width, minWidth(p)));
    }
    for (auto& c : col)
        std::stable_sort(c.begin(), c.end(), [&](Surface a, Surface b) {   // ties: as unswapped, so swapping moves nothing
            const int oa = orderOf(a), ob = orderOf(b);
            return oa != ob ? oa < ob : static_cast<int>(realPanel(s, a)) < static_cast<int>(realPanel(s, b));
        });
    // The drawing keeps at least 200 pixels; the columns give way in proportion.
    const float room = w - 200;
    if (colW[0] + colW[1] > room) {
        const float k = room / (colW[0] + colW[1]);
        colW[0] *= k;
        colW[1] *= k;
    }
    const float mx0 = colW[0], mx1 = w - colW[1];
    for (int c = 0; c < 2; ++c) {
        const float x0 = c == 0 ? 0 : mx1, x1 = c == 0 ? mx0 : w;
        const float each = (midY1 - midY0) / static_cast<float>(std::max<size_t>(col[c].size(), 1));
        for (size_t k = 0; k < col[c].size(); ++k) {
            const Rc r{x0, midY0 + each * static_cast<float>(k), x1, midY0 + each * static_cast<float>(k + 1)};
            g.slot(col[c][k]) = r;
        }
        if (!col[c].empty())   // mostly over the drawing: the panel's own edge stays its own
            g.splits.push_back({c == 0 ? Dock::Left : Dock::Right, c == 0 ? Rc{mx0 - 2, midY0, mx0 + 4, midY1} : Rc{mx1 - 4, midY0, mx1 + 2, midY1}});
    }
    // The scope on top or below, between the columns.
    g.canvas = {mx0, midY0, mx1, midY1};
    Surface top = Surface::Main;   // the one panel on top or below: the scope (while swapped, Tabs)
    for (const Surface p : kPanels)
        if (docks.present(p) && (docks.of(p).side == Dock::Top || docks.of(p).side == Dock::Bottom)) top = p;
    const Dock ss = top == Surface::Main ? Dock::Left : docks.of(top).side;
    if (ss == Dock::Top || ss == Dock::Bottom) {
        const float share = std::clamp(s.scopeShare, 0.15f, 0.7f);
        const float scopeH = std::clamp(share * (midY1 - midY0), 70.0f, (midY1 - midY0) - 40.0f);
        if (ss == Dock::Bottom) {
            const float splitY = midY1 - scopeH;
            g.slot(top) = {mx0, splitY, mx1, midY1};
            g.canvas = {mx0, midY0, mx1, splitY - theme::kSplitterH / 2};
            if (g.canvas.h() < 40) g.canvas = {mx0, midY0, mx1, midY0 + 40};
            g.splits.insert(g.splits.begin(), {Dock::Bottom, {mx0, splitY - theme::kSplitterH / 2, mx1, splitY + theme::kSplitterH / 2}});
        } else {
            const float splitY = midY0 + scopeH;
            g.slot(top) = {mx0, midY0, mx1, splitY};
            g.canvas = {mx0, splitY + theme::kSplitterH / 2, mx1, midY1};
            if (g.canvas.h() < 40) g.canvas = {mx0, midY1 - 40, mx1, midY1};
            g.splits.insert(g.splits.begin(), {Dock::Top, {mx0, splitY - theme::kSplitterH / 2, mx1, splitY + theme::kSplitterH / 2}});
        }
    }
    if (bes != Surface::Main && sideOf(bes) == Dock::Beside && top == partner) {   // the scope's strip, shared
        const Rc r = g.slot(partner);
        const float sx = std::round(r.x1 - r.w() * std::clamp(docks.besideShare, 0.2f, 0.8f));
        g.slot(partner) = {r.x0, r.y0, sx - 3, r.y1};
        g.slot(bes) = {sx + 3, r.y0, r.x1, r.y1};
        g.splits.push_back({Dock::Beside, {sx - 3, r.y0, sx + 3, r.y1}});
    }
    for (const Surface p : kPanels)
        if (docks.floating(p)) g.slot(p) = surfaceRect(s, p);
    return g;
}

}  // namespace

DockGeom dockGeom(const UiState& s) { return geomOf(s, s.docks); }
DockGeom dockGeomWith(const UiState& s, const Docks& d) { return geomOf(s, d); }

std::vector<DockMarker> dockMarkers(const UiState& s, Surface p, const Docks* with) {
    std::vector<DockMarker> out;
    if (p == Surface::Main) return out;
    const Docks& base = with != nullptr ? *with : s.docks;
    const DockGeom g = geomOf(s, base);
    const float w = std::max(s.w, 480.0f), h = std::max(s.h, 360.0f);
    const float cx = (g.canvas.x0 + g.canvas.x1) / 2, cy = (g.canvas.y0 + g.canvas.y1) / 2;
    const float midY = (theme::kToolbarH + h - theme::kStatusH) / 2;
    constexpr float m = 36, gap = 6;   // a marker's size, and the gap around the cross's middle
    auto box = [&](float x, float y) { return Rc{x - m / 2, y - m / 2, x + m / 2, y + m / 2}; };
    for (const Dock d : {Dock::Left, Dock::Top, Dock::Right, Dock::Bottom}) {
        if (!dockAllowed(p, d)) continue;
        Docks t = base;   // where the panel would go: the layout with it there, after the panels already on that side
        PanelPlace& pl = t.of(p);
        pl.side = d;
        pl.order = 1000;
        const Rc preview = geomOf(s, t).of(p);
        const float dx = d == Dock::Left ? -1.0f : d == Dock::Right ? 1.0f : 0.0f, dy = d == Dock::Top ? -1.0f : d == Dock::Bottom ? 1.0f : 0.0f;
        out.push_back({d, box(cx + dx * (m + gap), cy + dy * (m + gap)), preview});
        const float ex = d == Dock::Left ? m / 2 + 12 : d == Dock::Right ? w - m / 2 - 12 : w / 2;
        const float ey = d == Dock::Top ? theme::kToolbarH + m / 2 + 12 : d == Dock::Bottom ? h - theme::kStatusH - m / 2 - 12 : midY;
        out.push_back({d, box(ex, ey), preview});
    }
    const Dock ss = base.of(Surface::Scope).side;   // the second panel: beside the scope, in the middle of its panel
    if (dockAllowed(p, Dock::Beside) && ss != Dock::Float && !base.swapped) {
        Docks t = base;
        t.of(p).side = Dock::Beside;
        const Rc preview = geomOf(s, t).of(p), sc = g.scope;
        out.push_back({Dock::Beside, box((sc.x0 + sc.x1) / 2, (sc.y0 + sc.y1) / 2), preview});
    }
    return out;
}

Dock dockTargetAt(const UiState& s, Surface p, float x, float y, const Docks* with) {
    for (const DockMarker& k : dockMarkers(s, p, with))
        if (Rc{k.r.x0 - 6, k.r.y0 - 6, k.r.x1 + 6, k.r.y1 + 6}.has(x, y)) return k.side;
    // Or near an edge of the window, below the toolbar and above the status bar: the strip along it docks there too.
    const float w = std::max(s.w, 480.0f), h = std::max(s.h, 360.0f), y0 = theme::kToolbarH, y1 = h - theme::kStatusH;
    constexpr float strip = 72;
    if (x < 0 || x >= w || y < y0 || y >= y1) return Dock::Float;
    if (x < strip) return Dock::Left;
    if (x >= w - strip) return Dock::Right;
    if (dockAllowed(p, Dock::Top) && y < y0 + strip) return Dock::Top;
    if (dockAllowed(p, Dock::Bottom) && y >= y1 - strip) return Dock::Bottom;
    return Dock::Float;
}

}  // namespace ohm
