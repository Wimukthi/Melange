// src/app/app_glow.cpp - the scope's afterglow (ui_parts.h ScopeGlow): after each advance the screen the scope shows is
// kept when it is a new one, thinned to 500 slices, at most one each sixtieth of the persistence; screens older than the
// persistence go.  The glow's clock stops while the scope is paused, so a paused picture keeps its glow.  A new time
// base, a restart or a new document starts it again.  Its menu: the header's Afterglow button.
#include "app_internal.h"

#include <algorithm>

namespace ohm {

namespace {

MenuItem item(const std::string& label, const std::string& cmd, bool checked = false, bool enabled = true) {
    MenuItem it;
    it.label = label;
    it.cmd = cmd;
    it.checked = checked;
    it.enabled = enabled;
    return it;
}

/// At most 500 points: each the extremes of its group.
Curve thinned(const Curve& c) {
    Curve out;
    out.probe = c.probe;
    const size_t n = c.points.size(), stride = n > 500 ? (n + 499) / 500 : 1;
    out.points.reserve(n / stride + 1);
    for (size_t j = 0; j < n; j += stride) {
        Curve::Point p = c.points[j];
        for (size_t q = j + 1; q < std::min(n, j + stride); ++q) p.lo = std::min(p.lo, c.points[q].lo), p.hi = std::max(p.hi, c.points[q].hi);
        out.points.push_back(p);
    }
    return out;
}

}  // namespace

void glowTick(App& a) {
    ScopeGlow& g = a.ui.glow;
    const double persist = afterglowSeconds(a.ui.prefs);
    const double anim = a.ui.animation, time = a.eng.time(), perDiv = a.eng.secondsPerDiv();
    const double dt = g.lastAnim < 0 ? 0 : std::max(0.0, anim - g.lastAnim);
    const bool restarted = time < g.lastTime || perDiv != g.perDiv;
    g.lastAnim = anim;
    g.lastTime = time;
    g.perDiv = perDiv;
    if (persist <= 0 || restarted) {
        g.screens.clear();
        if (persist <= 0) return;
    }
    if (a.ui.scopePaused) return;
    g.clock += dt;
    while (!g.screens.empty() && g.clock - g.screens.front().at > persist) g.screens.erase(g.screens.begin());
    if (dt <= 0) return;   // the circuit did not move: the same screen
    if (!g.screens.empty() && g.clock - g.screens.back().at < persist / 60) return;
    const std::vector<Curve>& shown = a.scopeCurves();
    if (shown.empty()) return;
    ScopeGlow::Screen sc;
    sc.at = g.clock;
    for (const Curve& c : shown) sc.curves.push_back(thinned(c));
    g.screens.push_back(std::move(sc));
}

void App::glowMenu(float x, float y) {
    ui.menu = ContextMenu{};
    ui.menu.x = x;
    ui.menu.y = y;
    static const char* names[] = {"No afterglow", "Short afterglow (0.3 s)", "Medium afterglow (1 s)", "Long afterglow (3 s)", "Very long afterglow (10 s)"};
    for (int i = 0; i < 5; ++i) ui.menu.items.push_back(item(names[i], "glow:set|" + std::to_string(i), static_cast<int>(ui.prefs.afterglow) == i));
    ui.menu.items.push_back(MenuItem{});
    ui.menu.items.push_back(item("Clear the afterglow", "glow:clear", false, !ui.glow.screens.empty()));
    ui.menu.open = true;
    ui.menu.hot = -1;
    dirtyPicture_ = true;
}

void App::glowCommand(const std::string& cmd) {
    if (cmd.rfind("glow:set|", 0) == 0) {
        ui.prefs.afterglow = std::clamp(std::atoi(cmd.c_str() + 9), 0, 4);
        settingsApplied(true);   // a setting: written into Melange.ini
    }
    ui.glow.screens.clear();
    dirtyPicture_ = true;
}

}  // namespace ohm
