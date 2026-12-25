// src/app/app_frame.cpp - what the frame of the bottom panel does (layout_frame.cpp): the + Add menu, the menus of a
// tab and of a trace's box, the tabs that did not fit, and Auto set, which finds the signal on the live scope.
#include "app_internal.h"
#include "render_internal.h"

#include "engine_channels.h"
#include "viewer.h"
#include "../core/sch_analysis.h"

#include <algorithm>

namespace ohm {

namespace {

constexpr size_t kPage = 14;   ///< names on one page of a menu

MenuItem item(const std::string& label, const std::string& cmd, const std::string& what = "", bool enabled = true, bool checked = false) {
    MenuItem it;
    it.label = label;
    it.cmd = cmd;
    it.shortcut = what;
    it.enabled = enabled;
    it.checked = checked;
    return it;
}

void showMenu(App& a, float x, float y, std::vector<MenuItem> items) {
    a.ui.menu = ContextMenu{};
    a.ui.menu.x = x;
    a.ui.menu.y = y;
    a.ui.menu.items = std::move(items);
    a.ui.menu.open = !a.ui.menu.items.empty();
    a.ui.menu.hot = -1;
}

/// What a signal's name says: "I(R1)" the current through R1, "V(P1)" the voltage at P1.
std::string meaning(const std::string& n) {
    if (n.size() < 4 || n[1] != '(' || n.back() != ')') return n.rfind("Zin(", 0) == 0 ? "input resistance over frequency" : n.rfind("Zout(", 0) == 0 ? "output resistance over frequency" : "";
    const std::string of = n.substr(2, n.size() - 3);
    return n[0] == 'I' ? "current through " + of : n[0] == 'V' && of.find(',') == std::string::npos ? "voltage at " + of : "";
}

/// The names from `from` on, one page, with a way to the next and back to the first menu.
void page(std::vector<MenuItem>& m, const std::vector<std::string>& names, size_t from, const std::string& cmd, const std::string& next) {
    for (size_t k = from; k < names.size() && k < from + kPage; ++k) m.push_back(item(names[k], cmd + names[k], cmd == "trace:" ? meaning(names[k]) : ""));
    if (from + kPage < names.size()) m.push_back(item("More\xE2\x80\xA6", next + std::to_string(from + kPage), std::to_string(names.size() - from - kPage) + " more"));
}

/// A time base that shows about three periods: the 1-2-5 step at or above a third of the period.
double baseFor(double period) {
    double v = 1e-7;
    while (v < period * 0.3 && v < 1) {
        const double n = stepTimeBase(v, 1);
        if (!(n > v)) break;
        v = n;
    }
    return v;
}

}  // namespace

std::vector<MenuItem> addItems(const UiState& ui, const Editor& ed, const SimRun* run, const std::string& what, size_t from) {
    std::vector<MenuItem> m;
    if (what == "current") {   // the parts of the drawing whose current a probe can show
        std::vector<std::string> ids;
        for (const Part& p : ed.doc().parts)
            if (p.type == Part::Type::Component && !isBlock(p) && p.comp.type != "X") ids.push_back(p.comp.id);
        m.push_back(item("\xE2\x80\xB9 Back", "add:"));
        m.push_back(MenuItem{});
        page(m, ids, from, "add:probe|", "add:current|");
    } else if (ui.tab == Tab::Results) {
        const Viewer& v = ui.view;
        if (run == nullptr || !viewerShown(v)) return m;
        const Pane& p = v.panes[static_cast<size_t>(std::clamp(v.active, 0, static_cast<int>(v.panes.size()) - 1))];
        std::vector<std::string> names;
        const auto offer = [&](const std::string& n) {
            for (const std::vector<std::string>* in : {&p.signals, static_cast<const std::vector<std::string>*>(&names)})
                if (std::find(in->begin(), in->end(), n) != in->end()) return;
            if (std::find(v.names.begin(), v.names.end(), n) != v.names.end()) names.push_back(n);
        };
        for (const Part& q : ed.whole().parts)   // what the probes read first, then the computed ones, then all the rest
            if (const std::string n = probeSignal(q); !n.empty()) offer(n);
        for (const MathTrace& t : v.maths) offer(t.name);
        for (const std::string& n : v.names) offer(n);
        if (what == "signals") {
            m.push_back(item("\xE2\x80\xB9 Back", "add:"));
            m.push_back(MenuItem{});
        } else {
            m.push_back(item("Pick it in the circuit", "add:probe", "then click a wire for its voltage, a part for its current", true, v.probing));
            m.push_back(item("Math\xE2\x80\xA6", "add:formula", "a formula of traces, such as v(P1)/v(P2)"));
            if (run->type == Analysis::Type::Tran && !ui.facts.spectrum) m.push_back(item("Spectrum (FFT)", "an:spectrum", "the frequencies in this run"));
            m.push_back(item("A plot below this one", "add:pane", "with a scale of its own", v.panes.size() < 6));
            m.push_back(MenuItem{});
        }
        page(m, names, from, "trace:", "add:signals|");
    } else {
        const auto there = [&](bool fft) { return std::any_of(ui.maths.begin(), ui.maths.end(), [&](const ScopeMath& o) { return (o.op == ScopeMath::Op::FFT) == fft; }); };
        const bool any = !ed.probeIds().empty();
        m.push_back(item("A voltage", "add:voltage", "then click a wire in the circuit"));
        m.push_back(item("A current\xE2\x80\xA6", "add:current|0", "of a part you choose"));
        m.push_back(MenuItem{});
        m.push_back(item("Math\xE2\x80\xA6", "page:open|math", "two traces combined, or any formula of them", any, there(false)));
        m.push_back(item("Spectrum (FFT)", "add:fft", "which frequencies are in a trace", any, there(true)));
        m.push_back(item("Reference\xE2\x80\xA6", "page:open|refs", "keep a trace to compare later ones with", any, !ui.refs.empty()));
        m.push_back(item("A value to measure\xE2\x80\xA6", "page:open|meas", "frequency, RMS, rise time and more", any));
    }
    return m;
}

void FrameDesk::addMenu(App& a, float x, float y, const std::string& what, size_t from) {
    if (a.ui.tab == Tab::Results) a.syncView();
    showMenu(a, x, y, addItems(a.ui, a.ed, shownRun(a.ui, a.runs), what, from));
    a.dirtyPicture_ = true;
}

bool FrameDesk::press(App& a, const Button& b) {
    if (b.act != Act::Math) return false;
    UiState& ui = a.ui;
    if (b.key == "add") {
        addMenu(a, b.r.x0, b.r.y0 - 2, "", 0);
    } else if (b.key == "addtab") {
        a.analyzeMenu(b.r.x0, b.r.y1);
    } else if (b.key == "auto") {
        autoSet(a);
    } else if (b.key == "tabs") {   // every analysis, the shown one ticked
        std::vector<MenuItem> m;
        const std::vector<std::string> names = analysisTabs(a.ed.doc());
        for (size_t k = 0; k < names.size(); ++k) m.push_back(item(names[k], "add:tab|" + std::to_string(k), "", true, static_cast<int>(k) == ui.analysis));
        showMenu(a, b.r.x0, b.r.y1, std::move(m));
    } else if (b.key.rfind("tracedot|", 0) == 0) {   // hidden, it keeps its place and its colour
        const std::string n = b.key.substr(9);
        std::vector<std::string>& h = ui.view.hidden;
        if (hiddenTrace(ui.view, n)) h.erase(std::remove(h.begin(), h.end(), n), h.end());
        else h.push_back(n);
    } else if (b.key.rfind("trace|", 0) == 0) {
        open(a, "trace:" + b.key.substr(6));
    } else {
        return false;
    }
    a.dirtyPicture_ = true;
    return true;
}

void FrameDesk::traceMenu(App& a, const std::string& n, float x, float y) {
    const Viewer& v = a.ui.view;
    if (!viewerShown(v)) return;
    showMenu(a, x, y, { item(hiddenTrace(v, n) ? "Show " + n : "Hide " + n, "add:hide|" + n), item("Remove it from the plot", "add:drop|" + n), MenuItem{},
                    item("Show in a new pane", "newpane:" + n, "", v.panes.size() < 6) });
}

bool FrameDesk::menuOf(App& a, const Button& b, float x, float y) {
    if (b.act == Act::Math && (b.key.rfind("trace|", 0) == 0 || b.key.rfind("tracedot|", 0) == 0)) {
        traceMenu(a, b.key.substr(b.key.find('|') + 1), x, y);
    } else if (b.act == Act::Trigger) {
        a.triggerMenu(x, y);
    } else if (b.act == Act::Cursors) {
        a.cursorMenu(x, y);
    } else if (b.act == Act::XY) {
        a.xyMenu(x, y, "");
    } else if (b.act == Act::Measure) {
        measureMenu(a, x, y, "");
    } else if (b.act == Act::Math && b.key == "glow") {
        a.glowMenu(x, y);
    } else if (b.act == Act::Math && (b.key.rfind("mathbox|", 0) == 0 || b.key.rfind("mathdot|", 0) == 0)) {
        a.mathMenu(x, y, b.key.substr(8));
    } else if (b.act == Act::Math && b.key.rfind("refbox|", 0) == 0) {
        a.refMenu(x, y);
    } else if (b.act == Act::TabMessages) {
        a.tabMenu(Tab::Messages, x, y);
    } else if (b.act == Act::PickMessage && b.kind != "info" && aiThere(a.ui)) {
        showMenu(a, x, y, { item("Fix it with the AI\xE2\x80\xA6", "ai:fix|row|" + b.key) });
    } else if (b.act == Act::PickAnalysis) {
        a.press(b, x, y);
        a.tabMenu(Tab::Results, x, y);
        std::vector<MenuItem>& m = a.ui.menu.items;
        m.insert(m.begin(), { item("Run it", "an:again", "F5"), item("Remove this analysis", "add:remove"), MenuItem{} });
    } else {
        return false;
    }
    a.dirtyPicture_ = true;
    return true;
}

bool FrameDesk::command(App& a, const std::string& c) {
    if (pageCommand(a, c) || listCommand(a, c) || repeat(a, c) || aiCommand(a, c) || assistCommand(a, c)) return true;
    if (c == "component") {
        if (a.ed.selectedParts().size() == 1) editComponent(a, a.ed.selectedParts()[0]);
        return true;
    }
    if (c == "componentof") return componentOfSelection(a), true;
    if (c.rfind("aiset:", 0) == 0) return aiProvider(a, c.substr(6)), true;
    if (c.rfind("form:", 0) == 0) return formDo(a, c.substr(5)), true;
    UiState& ui = a.ui;
    if (c.rfind("tool:", 0) == 0 || c.rfind("vtool:", 0) == 0) {   // a tool from a More menu: as its button
        const bool viewer = c[0] == 'v';
        const std::vector<Button> tools = viewer ? viewerTools(ui) : scopeTools(ui, a.ed);
        const size_t k = static_cast<size_t>(std::atoi(c.c_str() + (viewer ? 6 : 5)));
        const float x = ui.menu.x, y = ui.menu.y;
        if (k < tools.size()) {
            Button b = tools[k];
            b.r = {x, y - 20, x + 60, y - 2};
            a.press(b, x, y);
        }
        return true;
    }
    if (c.rfind("add:", 0) != 0) return false;
    const size_t bar = c.find('|');
    const std::string key = c.substr(4, bar == std::string::npos ? bar : bar - 4), val = bar == std::string::npos ? std::string() : c.substr(bar + 1);
    if (key.empty()) addMenu(a, ui.menu.x, ui.menu.y, "", 0);
    else if (key == "current" || key == "signals") addMenu(a, ui.menu.x, ui.menu.y, key, static_cast<size_t>(std::atoi(val.c_str())));
    else if (key == "voltage") a.command(Act::PlaceProbe), a.say("Click a wire in the circuit: its voltage appears here as a new trace", false);
    else if (key == "probe" && bar == std::string::npos) a.viewCommand(Act::ViewProbe, "");
    else if (key == "probe") probeCurrent(a, val);
    else if (key == "formula") a.viewCommand(Act::AddMath, "");
    else if (key == "pane") a.viewCommand(Act::AddPane, "");
    else if (key == "fft") {
        Button b;
        b.act = Act::Math;
        b.key = "fft";
        a.press(b, ui.menu.x, ui.menu.y);
    } else if (key == "tab") {
        Button b;
        b.act = Act::PickAnalysis;
        b.key = val;
        a.press(b, ui.menu.x, ui.menu.y);
    } else if (key == "remove") a.analysisCommand(Act::RemoveAnalysis);
    else if (key == "hide") {
        Button b;
        b.act = Act::Math;
        b.key = "tracedot|" + val;
        press(a, b);
    } else if (key == "drop") {
        for (Pane& p : ui.view.panes) p.signals.erase(std::remove(p.signals.begin(), p.signals.end(), val), p.signals.end());
        ui.view.hidden.erase(std::remove(ui.view.hidden.begin(), ui.view.hidden.end(), val), ui.view.hidden.end());
    }
    a.dirtyPicture_ = true;
    return true;
}

void FrameDesk::probeCurrent(App& a, const std::string& id) {
    for (const Part& q : a.ed.doc().parts) {
        if (q.type != Part::Type::Component || q.comp.id != id) continue;
        a.ed.place(Part::Type::Probe, "", {q.pos.x + 2, q.pos.y - 3}, 0, id);   // a probe beside the part, measuring its current
        a.sync();
        a.say("The new probe shows the current of " + id + " on the live scope", false);
        return;
    }
}

void FrameDesk::autoSet(App& a) {
    if (a.ui.scopePaused) togglePause(a);
    const std::vector<std::string> ids = a.ed.probeIds();
    if (ids.empty()) return;
    // The slowest repeating signal of the whole memory: the trigger's own when it repeats.
    const ScopeCapture m = a.eng.capture();
    ScopeTrigger t = a.eng.trigger();
    double freq = 0;
    std::string of;
    if (m.end > m.first)
        for (const Curve& c : curvesOf(m, m.first, m.end - m.first)) {
            if (!c.m.hasFreq || !(c.m.freq > 0) || (of == t.source && !of.empty())) continue;
            if (c.probe == t.source || freq == 0 || c.m.freq < freq) freq = c.m.freq, of = c.probe;
        }
    for (const std::string& id : ids) {
        const Channel ch = channelFor(a.ed.whole(), id);
        if (ch.vdiv > 0) a.setChannel(id, "vdiv", "auto");
        if (ch.pos != 0) a.setChannel(id, "pos", "0");
    }
    for (ScopeMath& o : a.ui.maths) o.vdiv = o.pos = 0;
    t.mode = ScopeTrigger::Mode::Auto;
    t.autoLevel = true;
    if (!of.empty()) t.source = of;
    a.setTrigger(t);
    if (freq > 0) a.eng.setSecondsPerDiv(baseFor(1 / freq));
    a.say(freq > 0 ? "Auto set: about three periods of " + of + " (" + formatValue(freq, "Hz") + "), every trace on a scale that fits it"
          : a.eng.running() ? std::string("Auto set: nothing repeats yet, so the time stays as it is; every trace is on a scale that fits it")
                            : std::string("Auto set: the circuit is stopped; press Run, then Auto set again"), false);
}

}  // namespace ohm
