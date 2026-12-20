// src/app/app_math.cpp - the scope's math channel with the mouse: the Math menu in pages (what it computes; the first
// and the second signal; the FFT's window), from the header's Math button, the math channel's box and each channel's
// menu.  The setting is the document's, saved with it like the measurements; scope_math.h computes it.
#include "app_internal.h"

#include "scope_math.h"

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

void App::mathPress(const Button& b) {
    if (b.act == Act::Cursors) {
        cursorMenu(b.r.x0, b.r.y1 + 2);
        return;
    }
    if (b.key == "off") {
        ui.math.op = ScopeMath::Op::Off;
            dirtyPicture_ = true;
        return;
    }
    mathMenu(b.r.x0, b.key == "box" ? b.r.y0 - 2 : b.r.y1 + 2, "");
}

}  // namespace ohm
