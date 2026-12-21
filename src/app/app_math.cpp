// src/app/app_math.cpp - the scope's math traces with the mouse: the menu of a right click on one's box (what it
// computes; its traces; a spectrum's window), making one, a formula typed (the settings of a click are page_math.cpp);
// XY mode's menu; and what the bottom panel's small buttons do.  The maths are the document's, saved with it like the
// measurements; scope_math.h computes them.
#include "app_internal.h"

#include "formula.h"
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

void App::mathMenu(float x, float y, const std::string& page) {   // "M1", or a page of it: "M1|a", "M1|b", "M1|win"
    const size_t bar = page.find('|');
    const std::string name = page.substr(0, bar), sub = bar == std::string::npos ? std::string() : page.substr(bar + 1);
    const ScopeMath* at = mathNamed(ui, name);
    if (at == nullptr) return;
    const ScopeMath& m = *at;
    const std::vector<std::string> ids = mathSources(ui, ed.probeIds(), name);
    const std::string own = "|" + name;
    ui.menu = ContextMenu{};
    ui.menu.x = x;
    ui.menu.y = y;
    std::vector<MenuItem>& it = ui.menu.items;
    using Op = ScopeMath::Op;
    const auto has = [&](const std::string& id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); };
    const std::string a = has(m.a) ? m.a : ids.empty() ? "" : ids[0];
    const std::string b = has(m.b) ? m.b : ids.size() > 1 ? (ids[0] == a ? ids[1] : ids[0]) : a;
    if (sub == "a" || sub == "b") {
        it.push_back(item("\xE2\x80\xB9 Back", "math:page" + own));
        it.push_back(MenuItem{});
        for (const std::string& id : ids)
            it.push_back(item((m.op == Op::FFT ? "Of " : sub == "a" ? "First trace: " : "Second trace: ") + id, "math:" + sub + own + "|" + id, id == (sub == "a" ? a : b)));
    } else if (sub == "win") {
        it.push_back(item("\xE2\x80\xB9 Back", "math:page" + own));
        it.push_back(MenuItem{});
        static const char* why[] = {" (sharpest, smears between bins)", " (for most signals)", "", "", " (small tones beside big ones)", " (truest amplitudes)"};
        for (int w = 0; w < 6; ++w) it.push_back(item(std::string(windowName(w)) + why[w], "math:win" + own + "|" + std::to_string(w), m.window == w));
    } else if (m.op == Op::FFT) {
        it.push_back(item("Of the trace: " + a + "\xE2\x80\xA6", "math:page" + own + "|a", false, ids.size() > 1));
        it.push_back(item(std::string("FFT window: ") + windowName(m.window) + "\xE2\x80\xA6", "math:page" + own + "|win"));
        it.push_back(item("FFT frequencies in decades", "math:log" + own, m.logFreq));
    } else {
        ScopeMath o = m;
        o.a = a, o.b = b;
        for (const auto op : {Op::Add, Op::Sub, Op::Mul, Op::Div}) {
            o.op = op;
            it.push_back(item(mathLabel(o, ids), "math:op" + own + "|" + mathOpKey(op), m.op == op, ids.size() > 1));
        }
        it.push_back(item("A formula", "math:op" + own + "|formula", m.op == Op::Formula));
        if (m.op != Op::Formula) {
            it.push_back(MenuItem{});
            it.push_back(item("First trace: " + a + "\xE2\x80\xA6", "math:page" + own + "|a", false, ids.size() > 1));
            it.push_back(item("Second trace: " + b + "\xE2\x80\xA6", "math:page" + own + "|b", false, ids.size() > 1));
        }
    }
    if (sub.empty()) {
        it.push_back(MenuItem{});
        it.push_back(item("Show it", "math:show" + own, m.shown));
        it.push_back(item("Remove it", "math:remove" + own));
    }
    ui.menu.open = true;
    ui.menu.hot = -1;
    dirtyPicture_ = true;
}

void App::mathCommand(const std::string& cmd) {   // "math:KEY|NAME|VALUE"; no NAME: the one being made (UiState::mathDraft)
    std::vector<std::string> w;
    for (size_t from = 5; from <= cmd.size();) {
        const size_t bar = std::min(cmd.find('|', from), cmd.size());
        w.push_back(cmd.substr(from, bar - from));
        from = bar + 1;
    }
    w.resize(3);
    const std::string key = w[0], name = w[1], val = w[2];
    using Op = ScopeMath::Op;
    dirtyPicture_ = true;
    if (key == "page") return mathMenu(ui.menu.x, ui.menu.y, name + (val.empty() ? "" : "|" + val));
    if (key == "new") {   // here name is what it computes
        ScopeMath m = ui.mathDraft;
        m.op = mathOpOf(name);
        const std::vector<std::string> ids = traceIds(ui, ed.probeIds());
        const auto has = [&](const std::string& id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); };
        if (!has(m.a)) m.a = ids.empty() ? "" : ids[0];   // as its page showed them: they stay when another probe comes
        if (!has(m.b)) m.b = ids.size() > 1 ? (ids[0] == m.a ? ids[1] : ids[0]) : m.a;
        FrameDesk::addMath(*this, m);
        return;
    }
    if (key == "remove") {
        std::string users;   // the others that read it
        for (const ScopeMath& o : ui.maths)
            if (o.name != name && o.op != Op::Formula && (o.a == name || (o.op != Op::FFT && o.b == name))) users += (users.empty() ? "" : ", ") + o.name;
        ui.maths.erase(std::remove_if(ui.maths.begin(), ui.maths.end(), [&](const ScopeMath& m) { return m.name == name; }), ui.maths.end());
        if (!users.empty()) say(users + " used " + name + ": click its box to choose another trace for it", false);
        return;
    }
    ScopeMath* at = name.empty() ? &ui.mathDraft : nullptr;
    for (ScopeMath& m : ui.maths)
        if (m.name == name) at = &m;
    if (at == nullptr) return;
    ScopeMath& m = *at;
    if (key == "op") {
        const Op op = mathOpOf(val);
        if (op == Op::Off || op == Op::FFT || m.op == Op::FFT) return;
        if (op == Op::Formula && m.op != Op::Formula) m.expr = mathText(m, mathSources(ui, ed.probeIds(), name));   // written out, to go on from
        if (op != m.op) m.vdiv = 0;   // watts do not fit the scale of volts
        m.op = op;
    } else if (key == "a" || key == "b") {
        (key == "a" ? m.a : m.b) = val;
    } else if (key == "win") {
        m.window = std::clamp(std::atoi(val.c_str()), 0, 5);
    } else if (key == "show") {
        m.shown = !m.shown;
    } else if (key == "log") {   // the spectra share their pane's frequencies
        const bool on = !m.logFreq;
        for (ScopeMath& o : ui.maths) o.logFreq = on;
    }
}

bool FrameDesk::addMath(App& a, ScopeMath m) {
    if (m.op == ScopeMath::Op::Off) return false;
    if (a.ui.maths.size() >= kMaxMaths) {
        a.say("There are " + std::to_string(kMaxMaths) + " math traces, which is the most: remove one first", true);
        return false;
    }
    m.name = freeMathName(a.ui.maths, m.op, a.ed.probeIds());
    for (const ScopeMath& o : a.ui.maths)
        if (o.op == ScopeMath::Op::FFT) m.logFreq = o.logFreq;
    a.ui.maths.push_back(m);
    a.ui.mathDraft = ScopeMath{};
    open(a, "math:" + m.name);
    return true;
}

/// Of a trace, or of the first that has none; one that is there already opens its settings.
void FrameDesk::addSpectrum(App& a, const std::string& of) {
    std::vector<std::string> ids = traceIds(a.ui, a.ed.probeIds());
    if (ids.empty()) return a.say("Add a trace first: + Add under the screen", false);
    const std::string first = ids.front();
    if (!of.empty()) ids = { of };
    std::string there;
    for (const std::string& id : ids) {
        const auto m = std::find_if(a.ui.maths.begin(), a.ui.maths.end(), [&](const ScopeMath& o) { return o.op == ScopeMath::Op::FFT && (o.a.empty() ? first : o.a) == id; });
        if (m == a.ui.maths.end()) {
            ScopeMath n;
            n.op = ScopeMath::Op::FFT;
            n.a = id;
            addMath(a, n);
            return;
        }
        m->shown = true;
        if (there.empty()) there = m->name;
    }
    open(a, "math:" + there);
}

bool FrameDesk::formula(App& a, const std::string& name, const std::string& text) {   // typed; false: it cannot be, a message says why
    const std::string wrong = formulaProblem(text, mathSources(a.ui, a.ed.probeIds(), name));
    if (!wrong.empty()) {
        a.say(wrong, true);
        return false;
    }
    ScopeMath m;
    m.op = ScopeMath::Op::Formula;
    m.expr = text;
    if (name.empty()) return addMath(a, m);
    for (ScopeMath& o : a.ui.maths)
        if (o.name == name) o.op = m.op, o.expr = text, o.vdiv = 0;
    a.dirtyPicture_ = true;
    return true;
}

void App::xyMenu(float x, float y, const std::string& page) {
    const ScopeXY& xy = ui.xy;
    const std::vector<std::string> ids = traceIds(ui, ed.probeIds());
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
    if (b.key == "fft") return FrameDesk::addSpectrum(*this, "");
    if (b.key.rfind("mathdot|", 0) == 0) return mathCommand("math:show|" + b.key.substr(8));
    if (b.key.rfind("mathbox|", 0) == 0) return FrameDesk::open(*this, "math:" + b.key.substr(8));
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
    FrameDesk::open(*this, "math");
}

}  // namespace ohm
