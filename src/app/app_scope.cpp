// src/app/app_scope.cpp - the scope's channels with the mouse: the channel bar's dots and menus, the wheel over a channel
// (volts per division), and dragging a trace's marker up and down (its position).  A channel's settings are its probe's
// (engine_channels.h), so they are saved with the circuit and undone like any other change.
#include "app_internal.h"
#include "scope_math.h"

#include "engine_channels.h"
#include "render_internal.h"

#include <algorithm>
#include <cmath>

namespace ohm {

namespace {

MenuItem item(const std::string& label, const std::string& cmd, bool checked = false, bool enabled = true,
              const std::string& shortcut = "") {
    MenuItem it;
    it.label = label;
    it.cmd = cmd;
    it.checked = checked;
    it.enabled = enabled;
    it.shortcut = shortcut;
    return it;
}

std::string cmdOf(const std::string& id, const std::string& key, const std::string& text) {
    return "ch:" + id + "|" + key + "|" + text;
}

/// The blocks a probe's id goes through ("X1.X2.P1": X1, X2) and its own id.
std::vector<std::string> blocksOf(const std::string& id, std::string& own) {
    std::vector<std::string> out;
    size_t from = 0;
    for (size_t dot = id.find('.'); dot != std::string::npos; dot = id.find('.', from)) {
        out.push_back(id.substr(from, dot - from));
        from = dot + 1;
    }
    own = id.substr(from);
    return out;
}

}  // namespace

const std::vector<Curve>& App::scopeCurves() {
    if (ui.scopePaused) {
        if (ui.maths.empty()) return ui.frozen;
        curves_ = ui.frozen;
    } else {
        ScopeState st;
        curves_ = eng.scope(&st);
        // Normal mode without an edge: the last triggered screen, as drawn.
        if (eng.trigger().mode == ScopeTrigger::Mode::Normal && !st.triggered && !ui.held.empty()) {
            if (ui.maths.empty()) return ui.held;
            curves_ = ui.held;
        }
    }
    if (!ui.maths.empty()) curves_ = scopeTraces(ui, ed.whole(), curves_, shownPerDiv(ui, eng)).curves;
    return curves_;
}

double App::shownVdiv(const std::string& id) {
    for (const Curve& c : scopeCurves())
        if (c.probe == id) return traceView(c, scopeChannel(ui, ed.whole(), id)).vpd;
    return scopeChannel(ui, ed.whole(), id).vdiv;
}

bool App::setChannel(const std::string& id, const std::string& key, const std::string& text) {
    for (ScopeMath& m : ui.maths) {   // a math trace's scale and place
        if (m.name != id) continue;
        double v = 0;
        dirtyPicture_ = true;
        if (key == "show") m.shown = text == "yes";
        else if (key == "vdiv" && (text == "auto" || text == "Auto")) m.vdiv = 0;
        else if ((key != "vdiv" && key != "pos") || !parseValue(text, v) || !(std::abs(v) < 1e12) || (key == "vdiv" && !(v > 0))) {
            say(key == "pos" ? "The position is a number of squares, such as 2 or -1.5" : "One square is worth a number above 0, such as 2 or 500m, or auto", true);
            return false;
        } else if (key == "vdiv") m.vdiv = v;
        else m.pos = std::clamp(v, -8.0, 8.0);
        return true;
    }
    std::string own;
    const std::vector<std::string> blocks = blocksOf(id, own);
    const std::vector<std::string> back = ed.path();
    const bool away = blocks != back;
    if (away && !ed.show(blocks)) {
        ed.show(back);
        return false;
    }
    bool ok = false;
    std::string error;
    for (size_t k = 0; k < ed.doc().parts.size(); ++k) {
        const Part& p = ed.doc().parts[k];
        if (p.type == Part::Type::Probe && p.comp.id == own) {
            ok = ed.setField(static_cast<int>(k), key, text, error);
            break;
        }
    }
    if (away) ed.show(back);
    sync();
    if (!error.empty()) {   // after sync, which clears it
        ui.message = error;
        ui.messageIsError = true;
    }
    dirtyPicture_ = true;
    return ok;
}

void App::channelPress(const Button& b) {
    if (b.act == Act::ChannelShow) {
        setChannel(b.key, "show", channelFor(ed.whole(), b.key).shown ? "no" : "yes");
        return;
    }
    FrameDesk::open(*this, "ch:" + b.key);
}

void App::channelMenu(const std::string& id, float x, float y) {
    const Channel ch = channelFor(ed.whole(), id);
    ui.menu = ContextMenu{};
    ui.menu.x = x;
    ui.menu.y = y;
    ui.menu.items = { item("Show " + id, cmdOf(id, "show", ch.shown ? "no" : "yes"), ch.shown),
                      MenuItem{},
                      item("Automatic volts/div", cmdOf(id, "vdiv", ch.vdiv > 0 ? "auto" : formatValue(shownVdiv(id))), ch.vdiv <= 0),
                      item("More volts/div", cmdOf(id, "vstep", "1"), false, true, "Wheel down"),
                      item("Fewer volts/div", cmdOf(id, "vstep", "-1"), false, true, "Wheel up"),
                      MenuItem{},
                      item("DC coupling", cmdOf(id, "coupling", "DC"), ch.coupling == Coupling::DC),
                      item("AC coupling", cmdOf(id, "coupling", "AC"), ch.coupling == Coupling::AC),
                      item("Ground", cmdOf(id, "coupling", "Ground"), ch.coupling == Coupling::Ground),
                      MenuItem{},
                      item("Invert", cmdOf(id, "invert", ch.invert ? "no" : "yes"), ch.invert),
                      item("Reset position", cmdOf(id, "pos", "0"), false, ch.pos != 0, "Double-click marker"),
                      MenuItem{},
                      item("Measurements of " + id + "\xE2\x80\xA6", "meas:src|" + id),
                      item("Math\xE2\x80\xA6", "page:math|" + id),
                      item("Spectrum (FFT)", "page:fft|" + id),
                      item("XY mode\xE2\x80\xA6", "xy:page|"),
                      item("Save as a reference trace", "ref:save|" + id, false, ui.refs.size() < kMaxRefs),
                      item("Reference traces\xE2\x80\xA6", "ref:menu|"),
                      item("Voltage cursors on " + id, ui.cursors.volts && ui.cursors.source == id ? "cur:volts" : "cur:src|" + id, ui.cursors.volts && ui.cursors.source == id),
                      item("Select the probe", cmdOf(id, "select", "")) };
    ui.menu.open = true;
    ui.menu.hot = -1;
    dirtyPicture_ = true;
}

void App::channelCommand(const std::string& cmd) {
    const size_t a = cmd.find('|', 3), b = a == std::string::npos ? a : cmd.find('|', a + 1);
    if (b == std::string::npos) return;
    const std::string id = cmd.substr(3, a - 3), key = cmd.substr(a + 1, b - a - 1), text = cmd.substr(b + 1);
    if (key == "vstep") {
        setChannel(id, "vdiv", formatValue(stepVdiv(shownVdiv(id), std::atoi(text.c_str()))));
    } else if (key == "select") {
        std::string own;
        const std::vector<std::string> blocks = blocksOf(id, own);
        if (blocks != ed.path()) goSheet(blocks);
        for (size_t k = 0; k < ed.doc().parts.size(); ++k)
            if (ed.doc().parts[k].type == Part::Type::Probe && ed.doc().parts[k].comp.id == own) ed.selectPart(static_cast<int>(k));
        dirtyPicture_ = true;
    } else {
        setChannel(id, key, text);
    }
}

std::string App::markerAt(float x, float y, double& pos) {
    if (ui.tab != Tab::Scope || ui.xy.on) return "";
    const UiLayout l = layoutUi(ui, ed, eng);
    if (x < l.plot.x0 - 3 || x > l.plot.x0 + 16 || y < l.plot.y0 - 3 || y > l.plot.y1 + 3) return "";
    std::string best;
    float bestD = 9;
    for (const Curve& c : scopeCurves()) {
        const Channel ch = scopeChannel(ui, ed.whole(), c.probe);
        if (!ch.shown || c.points.empty()) continue;
        const TraceView v = traceView(c, ch);
        const float zy = std::clamp(l.plot.y0 + l.plot.h() / 2 - static_cast<float>(v.zeroY() * (l.plot.h() / 8.0)), l.plot.y0 + 5, l.plot.y1 - 5);
        if (std::abs(zy - y) < bestD) {
            bestD = std::abs(zy - y);
            best = c.probe;
            pos = ch.pos;
        }
    }
    return best;
}

bool App::scopeDown(MouseButton b, float x, float y) {
    if (b != MouseButton::Left) return false;
    double pos = 0;
    const std::string id = markerAt(x, y, pos);
    if (id.empty()) return false;
    ui.chanDrag = id;
    ui.chanDragPos = pos;
    chanFrom_ = pos;
    drag_ = DragKind::Channel;
    dirtyPicture_ = true;
    return true;
}

void App::scopeMove(float y) {
    const UiLayout l = layoutUi(ui, ed, eng);
    const double divs = (downY_ - y) / (l.plot.h() / 8.0);
    ui.chanDragPos = std::clamp(std::round((chanFrom_ + divs) * 10) / 10, -8.0, 8.0);   // a tenth of a division
    dirtyPicture_ = true;
}

void App::scopeUp() {
    const std::string id = ui.chanDrag;
    const double pos = ui.chanDragPos;
    ui.chanDrag.clear();
    if (pos != chanFrom_) setChannel(id, "pos", formatValue(pos));
    dirtyPicture_ = true;
}

bool App::scopeDouble(float x, float y) {
    double pos = 0;
    const std::string id = markerAt(x, y, pos);
    if (id.empty()) return false;
    setChannel(id, "pos", "0");
    drag_ = DragKind::None;
    return true;
}

bool App::scopeWheel(float x, float y, int steps) {
    if (FrameDesk::wheel(*this, x, y, steps)) return true;
    if (ui.tab != Tab::Scope) return false;
    for (const Button& b : layoutUi(ui, ed, eng).buttons)
        if (const bool math = b.act == Act::Math && b.key.rfind("math", 0) == 0; (math || b.act == Act::Channel || b.act == Act::ChannelShow) && b.r.has(x, y)) {
            const std::string id = math ? b.key.substr(8) : b.key;   // "mathbox|M1"
            // Away from the user: fewer volts per division, a bigger trace, as on a bench scope's knob.
            const double now = steps != 0 ? shownVdiv(id) : 0;
            if (now > 0) setChannel(id, "vdiv", formatValue(stepVdiv(now, -steps)));
            return true;
        }
    return false;
}

}  // namespace ohm
