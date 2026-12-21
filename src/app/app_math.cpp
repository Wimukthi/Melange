// src/app/app_math.cpp - the scope's math channel with the mouse: the Math menu in pages (what it computes; the first
// and the second signal; the FFT's window), from a right click on the math channel's box and each
// channel's menu (a click opens the settings on the right, page.h).  The setting is the document's, saved with it like the measurements; scope_math.h computes it.
#include "app_internal.h"

#include "render_internal.h"
#include "scope_math.h"
#include "viewer.h"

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

}  // namespace

void App::mathMenu(float x, float y, const std::string& page) {
    const ScopeMath& m = ui.math;
    const std::vector<std::string> ids = ed.probeIds();
    ui.menu = ContextMenu{};
    ui.menu.x = x;
    ui.menu.y = y;
    std::vector<MenuItem>& it = ui.menu.items;
    // The signals the menu names: the chosen ones, else the first and the second probe.
    ScopeMath shown = m;
    if (std::find(ids.begin(), ids.end(), shown.a) == ids.end()) shown.a = ids.empty() ? "" : ids[0];
    if (std::find(ids.begin(), ids.end(), shown.b) == ids.end() || (shown.b == shown.a && ids.size() > 1))
        shown.b = ids.size() > 1 ? (ids[0] == shown.a ? ids[1] : ids[0]) : shown.a;
    if (page == "a" || page == "b") {
        it.push_back(item("\xE2\x80\xB9 Back", "math:page|"));
        it.push_back(MenuItem{});
        for (const std::string& id : ids)
            it.push_back(item((page == "a" ? "First signal: " : "Second signal: ") + id, "math:" + page + "|" + id, id == (page == "a" ? shown.a : shown.b)));
    } else if (page == "win") {
        it.push_back(item("\xE2\x80\xB9 Back", "math:page|"));
        it.push_back(MenuItem{});
        static const char* why[] = {" (sharpest peaks, most leakage)", " (for most signals)", "", "", " (lowest leakage)", " (truest amplitudes)"};
        for (int w = 0; w < 6; ++w) it.push_back(item(std::string(windowName(w)) + why[w], "math:win|" + std::to_string(w), m.window == w));
    } else {
        const bool two = ids.size() > 1, any = !ids.empty();
        ScopeMath o = shown;
        for (const auto op : {ScopeMath::Op::Add, ScopeMath::Op::Sub, ScopeMath::Op::Mul, ScopeMath::Op::Div}) {
            o.op = op;
            it.push_back(item(mathLabel(o, ids), std::string("math:op|") + mathOpKey(op), m.op == op, two));
        }
        o.op = ScopeMath::Op::FFT;
        it.push_back(item(mathLabel(o, ids) + " (its spectrum)", "math:op|fft", m.op == ScopeMath::Op::FFT, any));
        it.push_back(MenuItem{});
        it.push_back(item("First signal: " + shown.a + "\xE2\x80\xA6", "math:page|a", false, two));
        it.push_back(item("Second signal: " + shown.b + "\xE2\x80\xA6", "math:page|b", false, two));
        it.push_back(MenuItem{});
        it.push_back(item(std::string("FFT window: ") + windowName(m.window) + "\xE2\x80\xA6", "math:page|win"));
        it.push_back(item("FFT frequencies in decades", "math:log", m.logFreq));
        it.push_back(MenuItem{});
        it.push_back(item("Math off", "math:op|off", false, m.op != ScopeMath::Op::Off));
    }
    ui.menu.open = true;
    ui.menu.hot = -1;
    dirtyPicture_ = true;
}

void App::mathCommand(const std::string& cmd) {
    const size_t bar = cmd.find('|');
    const std::string key = cmd.substr(5, bar == std::string::npos ? std::string::npos : bar - 5);
    const std::string val = bar == std::string::npos ? std::string() : cmd.substr(bar + 1);
    ScopeMath& m = ui.math;
    const float mx = ui.menu.x, my = ui.menu.y;
    if (key == "page") {
        mathMenu(mx, my, val);
        return;
    }
    if (key == "op") {
        m.op = ScopeMath::Op::Off;
        for (const auto op : {ScopeMath::Op::Add, ScopeMath::Op::Sub, ScopeMath::Op::Mul, ScopeMath::Op::Div, ScopeMath::Op::FFT})
            if (val == mathOpKey(op)) m.op = op;
    } else if (key == "a" || key == "b") {
        (key == "a" ? m.a : m.b) = val;
    } else if (key == "win") {
        m.window = std::clamp(std::atoi(val.c_str()), 0, 5);
    } else if (key == "log") {
        m.logFreq = !m.logFreq;
    }
    dirtyPicture_ = true;
}

void App::xyMenu(float x, float y, const std::string& page) {
    const ScopeXY& xy = ui.xy;
    const std::vector<std::string> ids = ed.probeIds();
    ui.menu = ContextMenu{};
    ui.menu.x = x;
    ui.menu.y = y;
    std::vector<MenuItem>& it = ui.menu.items;
    const auto has = [&](const std::string& id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); };
    const std::string across = has(xy.x) ? xy.x : ids.empty() ? "" : ids[0];
    const std::string up = has(xy.y) && (xy.y != across || ids.size() < 2) ? xy.y : ids.size() > 1 ? (ids[0] == across ? ids[1] : ids[0]) : across;
    if (page == "x" || page == "y") {
        it.push_back(item("\xE2\x80\xB9 Back", "xy:page|"));
        it.push_back(MenuItem{});
        for (const std::string& id : ids)
            it.push_back(item((page == "x" ? "Across: " : "Up: ") + id, "xy:" + page + "|" + id, id == (page == "x" ? across : up)));
    } else {
        it.push_back(item("Time across (normal)", "xy:off", !xy.on));
        it.push_back(item("XY: " + across + " across, " + up + " up", "xy:on", xy.on, !ids.empty()));
        it.push_back(MenuItem{});
        it.push_back(item("Across: " + across + "\xE2\x80\xA6", "xy:page|x", false, ids.size() > 1));
        it.push_back(item("Up: " + up + "\xE2\x80\xA6", "xy:page|y", false, ids.size() > 1));
        it.push_back(item("Swap across and up", "xy:swap|" + across + "|" + up, false, ids.size() > 1));
    }
    ui.menu.open = true;
    ui.menu.hot = -1;
    dirtyPicture_ = true;
}

void App::xyCommand(const std::string& cmd) {
    const size_t bar = cmd.find('|');
    const std::string key = cmd.substr(3, bar == std::string::npos ? std::string::npos : bar - 3);
    const std::string val = bar == std::string::npos ? std::string() : cmd.substr(bar + 1);
    ScopeXY& xy = ui.xy;
    if (key == "page") {
        xyMenu(ui.menu.x, ui.menu.y, val);
        return;
    }
    if (key == "on" || key == "off") xy.on = key == "on";
    else if (key == "x") xy.x = val, xy.on = true;
    else if (key == "y") xy.y = val, xy.on = true;
    else if (key == "swap") {
        const size_t b2 = val.find('|');
        if (b2 != std::string::npos) xy.y = val.substr(0, b2), xy.x = val.substr(b2 + 1);
    }
    dirtyPicture_ = true;
}

void App::mathPress(const Button& b) {
    if (FrameDesk::press(*this, b)) return;
    if (b.act == Act::Cursors || b.act == Act::XY) {
        if (b.act == Act::Cursors && !ui.cursors.time && !ui.cursors.volts) ui.cursors.time = true;   // something to drag at once
        FrameDesk::open(*this, b.act == Act::XY ? "screen" : "cursors");
        return;
    }
    if (b.key.rfind("refdot|", 0) == 0) {
        refCommand("ref:show|" + b.key.substr(7));
        return;
    }
    if (b.key == "ref" || b.key.rfind("refbox|", 0) == 0) {   // the header's Ref button, a reference's box
        FrameDesk::open(*this, "refs");
        return;
    }
    if (b.key.rfind("split|", 0) == 0) {   // a tab's icon: beside the scope, or back from the second panel
        const Tab t = static_cast<Tab>(std::atoi(b.key.c_str() + 6));
        if (ui.docks.moved == 0) ui.docks.tabs.side = Dock::Beside;   // a new second panel: beside the scope
        moveTab(t, !ui.docks.swapped);
        return;
    }
    if (b.key == "analyze") {   // the toolbar's Analyze button
        analyzeMenu(b.r.x0, b.r.y1 + 2);
        return;
    }
    if (b.key == "fft") {   // one click: the spectrum of the math's channel, or of the first shown; again: closed
        if (ui.math.op == ScopeMath::Op::FFT) {
            ui.math.op = ScopeMath::Op::Off;
        } else {
            FrameDesk::open(*this, "math");
            ui.math.op = ScopeMath::Op::FFT;
            const std::vector<std::string> ids = ed.probeIds();
            if (std::find(ids.begin(), ids.end(), ui.math.a) == ids.end()) ui.math.a = ids.empty() ? "" : ids.front();
        }
        dirtyPicture_ = true;
        return;
    }
    if (b.key.rfind("more:", 0) == 0 || b.key.rfind("vmore:", 0) == 0) {   // the tools that did not fit: the scope's, the viewer's
        const bool viewer = b.key[0] == 'v';
        ui.menu = ContextMenu{};
        ui.menu.x = b.r.x0;
        ui.menu.y = b.r.y1 + 2;
        const std::vector<Button> tools = viewer ? viewerTools(ui) : scopeTools(ui, ed);
        for (size_t k = static_cast<size_t>(std::atoi(b.key.c_str() + (viewer ? 6 : 5))); k < tools.size(); ++k) {
            MenuItem it;
            it.label = tools[k].label + (viewer ? "" : "\xE2\x80\xA6");
            it.cmd = (viewer ? "vtool:" : "tool:") + std::to_string(k);
            it.checked = tools[k].on;
            it.enabled = tools[k].enabled;
            ui.menu.items.push_back(it);
        }
        ui.menu.open = true;
        ui.menu.hot = -1;
        dirtyPicture_ = true;
        return;
    }
    if (b.key == "glow") {   // the header's Afterglow button
        FrameDesk::open(*this, "screen");
        return;
    }
    if (b.key == "off") {
        ui.math.op = ScopeMath::Op::Off;
        dirtyPicture_ = true;
        return;
    }
    FrameDesk::open(*this, "math");
}

}  // namespace ohm
