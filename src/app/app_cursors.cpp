// src/app/app_cursors.cpp - the scope's cursors with the mouse: the Cursors menu (the header's button, also in each
// channel's menu), and dragging a line.  A line is caught within 5 pixels anywhere along it; X lines move in fiftieths
// of a division across the 10, Y lines up and down the 8.  The readings are scope_cursors.h's.
#include "app_internal.h"
#include "scope_math.h"

#include <algorithm>
#include <cmath>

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

}  // namespace

int App::cursorAt(float x, float y) const {
    const ScopeCursors& c = ui.cursors;
    if (ui.tab != Tab::Scope || ui.xy.on || (!c.time && !c.volts)) return 0;
    const UiLayout l = layoutUi(ui, ed, eng);
    if (!l.plot.has(x, y)) return 0;
    int best = 0;
    float bestD = 5.01f;
    const auto near = [&](int k, float d) {
        if (d < bestD) bestD = d, best = k;
    };
    if (c.time) {
        near(1, std::abs(x - (l.plot.x0 + static_cast<float>(c.x1) * l.plot.w() / 10)));
        near(2, std::abs(x - (l.plot.x0 + static_cast<float>(c.x2) * l.plot.w() / 10)));
    }
    if (c.volts) {
        const float mid = l.plot.y0 + l.plot.h() / 2, divH = l.plot.h() / 8;
        near(3, std::abs(y - (mid - static_cast<float>(c.y1) * divH)));
        near(4, std::abs(y - (mid - static_cast<float>(c.y2) * divH)));
    }
    return best;
}

bool App::cursorDown(MouseButton b, float x, float y) {
    if (b != MouseButton::Left) return false;
    const int k = cursorAt(x, y);
    if (k == 0) return false;
    ui.cursors.drag = k;
    drag_ = DragKind::ScopeCursor;
    dirtyPicture_ = true;
    return true;
}

void App::cursorMove(float x, float y) {
    const UiLayout l = layoutUi(ui, ed, eng);
    ScopeCursors& c = ui.cursors;
    const double xd = std::clamp(std::round(static_cast<double>(x - l.plot.x0) / (l.plot.w() / 10.0) * 50) / 50, 0.0, 10.0);
    const double yd = std::clamp(std::round(static_cast<double>(l.plot.y0 + l.plot.h() / 2 - y) / (l.plot.h() / 8.0) * 50) / 50, -4.0, 4.0);
    switch (c.drag) {
        case 1: c.x1 = xd; break;
        case 2: c.x2 = xd; break;
        case 3: c.y1 = yd; break;
        case 4: c.y2 = yd; break;
        default: return;
    }
    dirtyPicture_ = true;
}

void App::cursorMenu(float x, float y) {
    const ScopeCursors& c = ui.cursors;
    ui.menu = ContextMenu{};
    ui.menu.x = x;
    ui.menu.y = y;
    ui.menu.items = { item("Time cursors (X1, X2)", "cur:time", c.time),
                      item("Voltage cursors (Y1, Y2)", "cur:volts", c.volts),
                      MenuItem{} };
    const std::vector<std::string> ids = traceIds(ui, ed.probeIds());
    const bool onRef = std::any_of(ui.refs.begin(), ui.refs.end(), [&](const ScopeRef& r) { return r.name == c.source; });
    const std::string src = onRef || std::find(ids.begin(), ids.end(), c.source) != ids.end() ? c.source : ids.empty() ? std::string() : ids.front();
    for (const std::string& id : ids) ui.menu.items.push_back(item("Voltage cursors on " + id, "cur:src|" + id, c.volts && id == src));
    for (const ScopeRef& r : ui.refs)   // the references too, read on their own scale
        ui.menu.items.push_back(item("Voltage cursors on " + r.name + " (" + r.probe + ")", "cur:src|" + r.name, c.volts && c.source == r.name, r.shown));
    if (!ids.empty() || !ui.refs.empty()) ui.menu.items.push_back(MenuItem{});
    ui.menu.items.push_back(item("Put the cursors back", "cur:home", false, c.time || c.volts));
    ui.menu.items.push_back(item("Hide the cursors", "cur:off", false, c.time || c.volts));
    ui.menu.open = true;
    ui.menu.hot = -1;
    dirtyPicture_ = true;
}

void App::cursorCommand(const std::string& cmd) {
    ScopeCursors& c = ui.cursors;
    if (cmd == "cur:time") c.time = !c.time;
    else if (cmd == "cur:volts") c.volts = !c.volts;
    else if (cmd.rfind("cur:src|", 0) == 0) c.source = cmd.substr(8), c.volts = true;
    else if (cmd == "cur:off") c.time = c.volts = false;
    else if (cmd == "cur:home") {
        const ScopeCursors home;
        c.x1 = home.x1, c.x2 = home.x2, c.y1 = home.y1, c.y2 = home.y2;
    }
    dirtyPicture_ = true;
}

}  // namespace ohm
