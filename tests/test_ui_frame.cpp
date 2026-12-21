// tests/test_ui_frame.cpp - the frame every view of the bottom panel shares, as a person uses it: the tabs, + Analysis,
// one control row, + Add, the trace boxes that hide and show, Auto set, and that nothing overlaps at any width.
#include "../src/app/app.h"
#include "check.h"
using namespace ohm;
namespace {
struct Quiet : Host {
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc&, const std::string&) override {}
    void hideEdit() override {}
};
struct Person {
    Quiet h; App a{h};
    explicit Person(const char* example) { a.resize(1600, 1000); a.openExample(example); }
    void click(float x, float y, MouseButton b = MouseButton::Left) { a.mouseMove(x, y, {}); a.mouseDown(b, x, y, {}); a.mouseUp(b, x, y, {}); }
    const Button* button(Act act, const std::string& key = "") {
        static UiLayout l; l = a.layout();
        for (const Button& b : l.buttons) if (b.act == act && b.key == key) return &b;
        return nullptr;
    }
    bool press(Act act, const std::string& key = "", MouseButton mb = MouseButton::Left) {
        const Button* b = button(act, key);
        if (b == nullptr) return false;
        const Rc r = b->r;
        click((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, mb);
        return true;
    }
    bool menu(const std::string& label) {
        const MenuGeom g = menuGeom(a.ui);
        for (size_t i = 0; i < a.ui.menu.items.size() && i < g.rows.size(); ++i)
            if (a.ui.menu.items[i].label == label) { const Rc r = g.rows[i]; click((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2); return true; }
        return false;
    }
    bool says(const std::string& text) { for (const Caption& c : a.layout().captions) if (c.text == text) return true; return false; }
    void settle() { for (int i = 0; i < 4; ++i) a.waitForJobs(), a.tick(0.01); }
    void live(int n) { a.eng.setRunning(true); for (int i = 0; i < n; ++i) a.tick(0.03); }
};
}  // namespace

TEST(frame_tabs_and_states) {   // + Analysis adds a tab and runs; the row says what state it is in; x removes it
    Person p("rc-charge");
    const size_t n0 = p.a.ed.doc().analyses.size();
    CHECK(p.press(Act::Math, "addtab") && p.menu("Operating point"));
    p.settle();
    const std::string k = std::to_string(p.a.ui.analysis);
    CHECK(p.a.ed.doc().analyses.size() == n0 + 1 && p.button(Act::PickAnalysis, k) != nullptr && p.button(Act::PickAnalysis, k)->on);
    CHECK(p.button(Act::PickAnalysis, k)->label == "Operating point" && p.says("Up to date"));
    CHECK(p.button(Act::Math, "add") == nullptr);   // a table: nothing to add a trace to
    std::string error;
    for (size_t i = 0; i < p.a.ed.doc().parts.size(); ++i)
        if (p.a.ed.doc().parts[i].comp.id == "R1") p.a.ed.selectPart(static_cast<int>(i)), p.a.ed.setField(static_cast<int>(i), "value", "2k", error);
    p.a.key('R', {true, false, false}, false);   // any command brings the engine and the circuit's count in step
    p.a.tick(0.01);
    CHECK(p.says("Circuit changed") && p.button(Act::RunAnalysis)->on && p.button(Act::RunAnalysis)->label == "Run again");
    CHECK(p.press(Act::RunAnalysis));
    p.settle();
    CHECK(p.says("Up to date"));
    CHECK(p.press(Act::TabScope) && p.a.ui.tab == Tab::Scope && p.button(Act::TabScope)->on && p.button(Act::RemoveAnalysis) == nullptr);
    CHECK(p.press(Act::PickAnalysis, k) && p.a.ui.tab == Tab::Results);
    CHECK(p.press(Act::RemoveAnalysis) && p.a.ed.doc().analyses.size() == n0);
    // The right click's menu runs and removes too.
    CHECK(p.press(Act::Math, "addtab") && p.menu("Transient"));
    p.settle();
    const std::string t = std::to_string(p.a.ui.analysis);
    const size_t runs = p.a.runs.size();
    CHECK(p.press(Act::PickAnalysis, t, MouseButton::Right) && p.menu("Run it") && p.a.runs.size() == runs + 1);
    p.settle();
}

TEST(frame_many_analyses) {   // the shown one always has its tab; the rest that do not fit are one click away
    Person p("rc-charge");
    Analysis a;
    a.type = Analysis::Type::Tran;
    for (int i = 0; i < 14; ++i) a.tstop = 1e-3, a.tstep = 1e-6, p.a.ed.addAnalysis(a);
    const int n = static_cast<int>(p.a.ed.doc().analyses.size());
    p.a.command(Act::TabResults);
    for (const int k : {0, n - 1, 5}) {
        p.a.ui.analysis = k;
        CHECK(p.button(Act::PickAnalysis, std::to_string(k)) != nullptr && p.button(Act::Math, "addtab") != nullptr && p.button(Act::TabMessages) != nullptr);
        CHECK(p.press(Act::Math, "tabs") && static_cast<int>(p.a.ui.menu.items.size()) == n);
        p.a.ui.menu.open = false;
    }
    CHECK(p.press(Act::Math, "tabs") && p.menu("Transient 1 ms (3)") && p.a.ui.analysis != 5);
}

TEST(frame_trace_boxes) {   // the dot hides a trace in every pane and keeps its colour; the box's menu; + Add
    Person p("crossover");
    CHECK(p.press(Act::Math, "addtab") && p.menu("AC sweep (Bode plot)"));
    p.settle();
    Viewer& v = p.a.ui.view;
    CHECK(v.panes.size() == 2 && v.panes[0].signals.size() >= 2);
    const std::string first = v.panes[0].signals[0], next = v.panes[0].signals[1];
    const SimRun* run = shownRun(p.a.ui, p.a.runs);
    CHECK(run != nullptr);
    CHECK(p.press(Act::Math, "tracedot|" + first));
    CHECK(v.hidden == std::vector<std::string>{first} && v.panes[0].signals[0] == first && !p.button(Act::Math, "trace|" + first)->on && p.button(Act::Math, "trace|" + next)->on);
    CHECK(p.press(Act::Math, "tracedot|" + first) && v.hidden.empty());
    CHECK(p.press(Act::Math, "trace|" + first) && p.a.ui.topic == "trace:" + first && p.press(Act::Page, "add:hide|" + first) && v.hidden.size() == 1);
    CHECK(p.press(Act::Page, "add:drop|" + first));
    CHECK(v.hidden.empty() && v.panes[0].signals[0] == next && v.panes[1].signals[0] == next && p.button(Act::Math, "trace|" + first) == nullptr);
    CHECK(p.press(Act::Math, "add") && p.menu(first) && v.panes[static_cast<size_t>(v.active)].signals.back() == first);
    // + Add stays inside the panel however many there are.
    for (const float w : {1600.0f, 1000.0f, 700.0f}) {
        p.a.resize(w, 1000);
        const UiLayout l = p.a.layout();
        const Button* add = p.button(Act::Math, "add");
        CHECK(add != nullptr && add->r.x1 <= l.scope.x1 && add->r.y1 <= l.scope.y1);
    }
}

TEST(frame_add_live) {   // + Add on the live scope: a voltage by a click on a wire, a part's current, math, a value
    Person p("rc-charge");
    CHECK(p.press(Act::Math, "add") && p.menu("A voltage"));
    CHECK(p.a.ui.mode == Mode::Place && p.a.ui.placeType == Part::Type::Probe);
    p.a.key(App::kEscape, {}, false);
    const size_t n = p.a.ed.probeIds().size();
    CHECK(p.press(Act::Math, "add") && p.menu("A current\xE2\x80\xA6") && p.a.ui.menu.open && p.menu("R1"));
    CHECK(p.a.ed.probeIds().size() == n + 1);
    CHECK(p.press(Act::Math, "add") && p.menu("A current\xE2\x80\xA6") && p.menu("\xE2\x80\xB9 Back") && p.menu("A value to measure\xE2\x80\xA6") && p.a.ui.topic == "meas");
}

TEST(frame_auto_set) {   // lost: a wrong time base, a fixed level, a scale and an offset of its own; one click shows it
    Person p("inverting-amp");
    p.live(40);
    const double good = p.a.eng.secondsPerDiv();
    double freq = 0;
    for (const Curve& c : p.a.scopeCurves()) if (c.m.hasFreq && freq == 0) freq = c.m.freq;
    CHECK(freq > 0);
    p.a.eng.setSecondsPerDiv(good * 8);
    ScopeTrigger t = p.a.eng.trigger();
    t.autoLevel = false, t.level = 1e6, t.mode = ScopeTrigger::Mode::Normal;
    p.a.setTrigger(t);
    p.live(60);
    CHECK(p.press(Act::Math, "auto"));
    const double shown = p.a.eng.secondsPerDiv() * 10 * freq;
    CHECK_MSG(shown >= 2.5 && shown <= 8, std::to_string(shown) + " periods");
    CHECK(p.a.eng.trigger().autoLevel && p.a.eng.trigger().mode == ScopeTrigger::Mode::Auto && !p.a.ui.messageIsError);
}

TEST(frame_nothing_overlaps) {   // tabs and controls inside the panel, none on another, in every view and place
    Person p("crossover");
    p.a.simulate(Analysis::Type::AC);
    p.settle();
    for (const Dock d : {Dock::Bottom, Dock::Left, Dock::Right})
        for (const float w : {1920.0f, 1600.0f, 1280.0f, 1000.0f, 800.0f})
            for (const Tab t : {Tab::Scope, Tab::Results, Tab::Messages}) {
                p.a.dock(Surface::Scope, d);
                p.a.resize(w, 1000);
                p.a.ui.tab = t;
                const UiLayout l = p.a.layout();
                std::vector<Rc> head;
                for (const Caption& c : l.captions) head.push_back(c.r);
                for (const Button& b : l.buttons)
                    if (b.act != Act::PanelGrip && b.act != Act::Splitter && l.scope.has(b.r.x0, b.r.y0) && b.r.y0 < l.scope.y0 + l.scopeHead) head.push_back(b.r);
                bool ok = head.size() >= 3;
                for (size_t i = 0; i < head.size(); ++i) {
                    ok = ok && head[i].x1 <= l.scope.x1 && head[i].x0 >= l.scope.x0 && head[i].y1 <= l.scope.y0 + l.scopeHead;
                    for (size_t k = 0; k < i; ++k)
                        ok = ok && (head[k].x1 <= head[i].x0 + 0.01f || head[k].x0 >= head[i].x1 - 0.01f || head[k].y1 <= head[i].y0 || head[k].y0 >= head[i].y1);
                }
                CHECK_MSG(ok, std::to_string(static_cast<int>(d)) + " " + std::to_string(static_cast<int>(w)) + " tab " + std::to_string(static_cast<int>(t)));
            }
}
