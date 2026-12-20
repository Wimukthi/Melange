// src/app/app_trigger.cpp - the scope's trigger with the mouse and its modes: the header's trigger menu and Single
// button, the level marker on the right edge and the position marker on the top edge, dragged; Normal mode keeping
// the last triggered screen and Single freezing on its edge.  The trigger is the engine's, saved with the file like
// the time base and not undone.
#include "app_internal.h"

#include "engine_channels.h"

#include <algorithm>
#include <cmath>

namespace ohm {

namespace {

MenuItem item(const std::string& label, const std::string& cmd, bool checked) {
    MenuItem it;
    it.label = label;
    it.cmd = cmd;
    it.checked = checked;
    return it;
}

}  // namespace

void App::setTrigger(const ScopeTrigger& t) {
    const ScopeTrigger old = eng.trigger();
    eng.setTrigger(t);
    if (t.mode != ScopeTrigger::Mode::Single) ui.singleArmed = false;
    if (t.source != old.source || t.mode != old.mode) ui.held.clear();
    dirtyPicture_ = true;
}

void App::scopeTick() {
    glowTick(*this);
    const ScopeTrigger& t = eng.trigger();
    if (t.mode == ScopeTrigger::Mode::Auto || t.mode == ScopeTrigger::Mode::Roll || ui.scopePaused) return;
    if (t.mode == ScopeTrigger::Mode::Single && !ui.singleArmed) return;
    ScopeState st;
    std::vector<Curve> c = eng.scope(&st);
    if (!st.triggered || (t.mode == ScopeTrigger::Mode::Single && st.edge <= ui.armedAt)) return;
    if (t.mode == ScopeTrigger::Mode::Normal) {
        ui.held = std::move(c);
    } else {   // Single: the screen of its edge stays, as a paused scope
        freezeScope(*this);
        ui.singleArmed = false;
        dirtyPicture_ = true;
    }
}

void App::armSingle() {
    ScopeTrigger t = eng.trigger();
    t.mode = ScopeTrigger::Mode::Single;
    setTrigger(t);
    ui.scopePaused = false;
    ui.frozen.clear();
    ui.memory = ScopeCapture{};
    ui.singleArmed = true;
    ui.armedAt = eng.time();
    if (!eng.running()) command(Act::Run);
    ui.message = "Single: waiting for the trigger's edge";
    ui.messageIsError = false;
}

void App::triggerMenu(float x, float y) {
    const ScopeTrigger t = eng.trigger();
    const std::vector<std::string> ids = ed.probeIds();
    ui.menu = ContextMenu{};
    ui.menu.x = x;
    ui.menu.y = y;
    for (size_t k = 0; k < ids.size(); ++k) {
        const bool on = t.source == ids[k] || (k == 0 && std::find(ids.begin(), ids.end(), t.source) == ids.end());
        ui.menu.items.push_back(item("Trigger on " + ids[k], "trig:source|" + ids[k], on));
    }
    using S = ScopeTrigger::Slope;
    using M = ScopeTrigger::Mode;
    ui.menu.items.push_back(MenuItem{});
    ui.menu.items.push_back(item("Rising edge", "trig:slope|0", t.slope == S::Rising));
    ui.menu.items.push_back(item("Falling edge", "trig:slope|1", t.slope == S::Falling));
    ui.menu.items.push_back(item("Either edge", "trig:slope|2", t.slope == S::Either));
    ui.menu.items.push_back(MenuItem{});
    ui.menu.items.push_back(item("Level in the middle (automatic)", "trig:level|auto", t.autoLevel));
    ui.menu.items.push_back(item("Level at 0 V", "trig:level|0", !t.autoLevel && t.level == 0));
    ui.menu.items.push_back(MenuItem{});
    ui.menu.items.push_back(item("Auto: runs on without an edge", "trig:mode|0", t.mode == M::Auto));
    ui.menu.items.push_back(item("Normal: waits for an edge", "trig:mode|1", t.mode == M::Normal));
    ui.menu.items.push_back(item("Single: one capture, then stop", "trig:mode|2", t.mode == M::Single));
    ui.menu.items.push_back(item("Roll: the newest at the right edge, no trigger", "trig:mode|3", t.mode == M::Roll));
    ui.menu.items.push_back(MenuItem{});
    ui.menu.items.push_back(item("Trigger at the left edge", "trig:pos|0", t.pos == 0));
    ui.menu.items.push_back(item("Trigger in the middle", "trig:pos|0.5", t.pos == 0.5));
    ui.menu.open = true;
    ui.menu.hot = -1;
    dirtyPicture_ = true;
}

void App::triggerCommand(const std::string& cmd) {
    const size_t bar = cmd.find('|');
    if (bar == std::string::npos) return;
    const std::string key = cmd.substr(5, bar - 5), val = cmd.substr(bar + 1);
    ScopeTrigger t = eng.trigger();
    if (key == "source") t.source = val;
    else if (key == "slope") t.slope = static_cast<ScopeTrigger::Slope>(std::clamp(std::atoi(val.c_str()), 0, 2));
    else if (key == "level") {
        t.autoLevel = val == "auto";
        if (!t.autoLevel) t.level = std::atof(val.c_str());
    } else if (key == "mode") {
        const auto m = static_cast<ScopeTrigger::Mode>(std::clamp(std::atoi(val.c_str()), 0, 3));
        if (m == ScopeTrigger::Mode::Single) {
            armSingle();
            return;
        }
        t.mode = m;
        if (ui.scopePaused && eng.trigger().mode == ScopeTrigger::Mode::Single) togglePause(*this);   // a capture ends
    } else if (key == "pos") t.pos = std::clamp(std::atof(val.c_str()), 0.0, 1.0);
    setTrigger(t);
}

bool App::triggerMarks(float& levelY, float& posX) {
    if (ui.tab != Tab::Scope || ui.xy.on || eng.trigger().mode == ScopeTrigger::Mode::Roll) return false;
    const UiLayout l = layoutUi(ui, ed, eng);
    ScopeState st;
    (void)eng.scope(&st);
    if (st.source.empty()) return false;
    posX = l.plot.x0 + static_cast<float>(eng.trigger().pos) * l.plot.w();
    for (const Curve& c : scopeCurves())
        if (c.probe == st.source) {
            const TraceView v = traceView(c, channelFor(ed.whole(), c.probe));
            levelY = std::clamp(l.plot.y0 + l.plot.h() / 2 - static_cast<float>(v.y(st.level) * (l.plot.h() / 8.0)), l.plot.y0, l.plot.y1);
            return true;
        }
    return false;
}

bool App::triggerDown(MouseButton b, float x, float y) {
    if (b != MouseButton::Left) return false;
    float ly = 0, px = 0;
    if (!triggerMarks(ly, px)) return false;
    const UiLayout l = layoutUi(ui, ed, eng);
    if (x >= l.plot.x1 - 14 && x <= l.plot.x1 + 4 && std::abs(y - ly) <= 8) ui.trigDrag = 1;
    else if (y >= l.plot.y0 - 4 && y <= l.plot.y0 + 12 && std::abs(x - px) <= 8) ui.trigDrag = 2;
    else return false;
    drag_ = ui.trigDrag == 1 ? DragKind::TrigLevel : DragKind::TrigPos;
    dirtyPicture_ = true;
    return true;
}

void App::triggerMove(float x, float y) {
    const UiLayout l = layoutUi(ui, ed, eng);
    ScopeTrigger t = eng.trigger();
    if (drag_ == DragKind::TrigPos) {
        t.pos = std::clamp(std::round(static_cast<double>(x - l.plot.x0) / l.plot.w() * 100) / 100, 0.0, 1.0);   // a tenth of a division
    } else {
        ScopeState st;
        (void)eng.scope(&st);
        for (const Curve& c : scopeCurves())
            if (c.probe == st.source) {
                const TraceView v = traceView(c, channelFor(ed.whole(), c.probe));
                const double yDiv = std::clamp((l.plot.y0 + l.plot.h() / 2 - y) / (l.plot.h() / 8.0), -4.0, 4.0);
                const double step = v.vpd / 50;   // a fiftieth of a division
                t.autoLevel = false;
                t.level = std::round(v.value(yDiv) / step) * step;
            }
    }
    setTrigger(t);
}

bool App::triggerDouble(float x, float y) {
    if (!triggerDown(MouseButton::Left, x, y)) return false;
    ScopeTrigger t = eng.trigger();
    if (ui.trigDrag == 1) t.autoLevel = true;
    else t.pos = 0;
    ui.trigDrag = 0;
    drag_ = DragKind::None;
    setTrigger(t);
    return true;
}

}  // namespace ohm
