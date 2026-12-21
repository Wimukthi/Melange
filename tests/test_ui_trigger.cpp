// tests/test_ui_trigger.cpp - the scope's trigger: its line in the file, where the engine puts the edge for each source,
// slope, level and position, and the modes, menu and marker drags as a person uses them.
#include "../src/app/app.h"
#include "../src/core/sch_file.h"
#include "check.h"
#include <cmath>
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
    Person() { a.resize(1600, 1000); }
    void click(float x, float y, MouseButton b = MouseButton::Left) { a.mouseMove(x, y, {}); a.mouseDown(b, x, y, {}); a.mouseUp(b, x, y, {}); }
    const Button* button(Act act) {
        static UiLayout l; l = a.layout();
        for (const Button& b : l.buttons) if (b.act == act) return &b;
        return nullptr;
    }
    bool menu(const std::string& label) {
        const MenuGeom g = menuGeom(a.ui);
        for (size_t i = 0; i < a.ui.menu.items.size() && i < g.rows.size(); ++i)
            if (a.ui.menu.items[i].label == label) { const Rc r = g.rows[i]; click((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2); return true; }
        return false;
    }
    void drag(float x0, float y0, float x1, float y1) {
        a.mouseMove(x0, y0, {}); a.mouseDown(MouseButton::Left, x0, y0, {});
        a.mouseMove((x0 + x1) / 2, (y0 + y1) / 2, {}); a.mouseMove(x1, y1, {}); a.mouseUp(MouseButton::Left, x1, y1, {});
    }
};
double mid(const Curve::Point& p) { return (p.lo + p.hi) / 2; }
/// The value of the curve at x divisions, from the nearest point.
const Curve::Point& at(const Curve& c, double x) {
    size_t best = 0;
    for (size_t i = 0; i < c.points.size(); ++i) if (std::abs(c.points[i].x - x) < std::abs(c.points[best].x - x)) best = i;
    return c.points[best];
}
}  // namespace

TEST(trigger_file) {   // only what differs from the default is written; nonsense is refused with its line
    ScopeTrigger t;
    EQ(formatTrigger(t), "");
    t.source = "P2"; t.slope = ScopeTrigger::Slope::Falling; t.autoLevel = false; t.level = -2.5; t.mode = ScopeTrigger::Mode::Normal; t.pos = 0.5;
    EQ(formatTrigger(t), "source=P2 slope=1 level=-2.5 mode=1 pos=0.5");
    const std::string head = "Melange 2\ntitle t\ndt 1e-05\ndiv 0.001\n";
    const Schematic s = loadSchematic(head + "trigger " + formatTrigger(t) + "\nend\n");
    CHECK(s.trigger == t);
    CHECK(loadSchematic(saveSchematic(s)).trigger == t);
    CHECK(saveSchematic(Schematic{}).find("trigger") == std::string::npos);
    for (const char* bad : { "slope=3", "mode=-1", "pos=2", "level=x", "source=", "colour=1", "pos" }) {
        bool threw = false;
        try { (void)loadSchematic(head + "trigger " + bad + "\nend\n"); } catch (const CircuitError&) { threw = true; }
        CHECK_MSG(threw, bad);
    }
}

TEST(trigger_engine) {   // the edge sits where the trigger says: rising or falling, at its level, at its position
    Person p;
    p.a.openExample("inverting-amp");
    Engine& g = p.a.eng;
    g.simulate(g.secondsPerDiv() * 25);
    ScopeState st;
    std::vector<Curve> c = g.scope(&st);
    CHECK(st.triggered && !c.empty());
    if (c.empty() || c[0].points.size() < 100) return;
    EQ(st.source, c[0].probe);
    const double lo = c[0].m.min, hi = c[0].m.max, span = hi - lo, m = (lo + hi) / 2;
    NEAR(st.level, m, span * 0.05);
    NEAR(mid(c[0].points.front()), m, span * 0.06);
    CHECK(mid(at(c[0], 0.3)) > m);                         // rising
    ScopeTrigger t;
    t.slope = ScopeTrigger::Slope::Falling;
    g.setTrigger(t);
    c = g.scope(&st);
    CHECK(st.triggered);
    NEAR(mid(c[0].points.front()), m, span * 0.06);
    CHECK(mid(at(c[0], 0.3)) < m);                         // falling
    t.slope = ScopeTrigger::Slope::Rising;
    t.autoLevel = false;
    t.level = m + span / 4;
    t.pos = 0.5;
    g.setTrigger(t);
    c = g.scope(&st);
    CHECK(st.triggered);
    NEAR(st.level, t.level, 0);
    NEAR(mid(at(c[0], 5)), t.level, span * 0.06);         // at the middle of the screen
    CHECK(mid(at(c[0], 5.3)) > t.level && mid(at(c[0], 4.7)) < t.level);
    t.level = hi + span;                                   // a level the signal never reaches
    g.setTrigger(t);
    c = g.scope(&st);
    CHECK(!st.triggered && !c.empty());                    // the newest data, untriggered
    if (c.size() > 1) {   // another probe as the source
        t = ScopeTrigger{};
        t.source = c[1].probe;
        g.setTrigger(t);
        (void)g.scope(&st);
        EQ(st.source, c[1].probe);
    }
}

TEST(trigger_modes_and_mouse) {   // the menu sets it, the markers drag, Normal holds the last screen, Single stops
    Person p;
    p.a.openExample("inverting-amp");
    p.a.eng.setRunning(true);
    for (int i = 0; i < 40; ++i) p.a.tick(0.03);
    const Button* tb = p.button(Act::Trigger);
    CHECK(tb != nullptr && p.button(Act::Single) != nullptr);
    if (tb == nullptr) return;
    const Rc r = tb->r;
    p.click((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, MouseButton::Right);
    CHECK(p.a.ui.menu.open && p.menu("Falling edge"));
    CHECK(p.a.eng.trigger().slope == ScopeTrigger::Slope::Falling);
    p.click((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, MouseButton::Right);
    CHECK(p.menu("Trigger in the middle"));
    NEAR(p.a.eng.trigger().pos, 0.5, 0);
    // The position marker, dragged to 2 divisions.
    const UiLayout l = p.a.layout();
    float ly = 0, px = 0;
    CHECK(p.a.triggerMarks(ly, px));
    NEAR(px, l.plot.x0 + l.plot.w() / 2, 0.5);
    p.drag(px, l.plot.y0 + 3, l.plot.x0 + l.plot.w() * 0.2f, l.plot.y0 + 3);
    NEAR(p.a.eng.trigger().pos, 0.2, 1e-9);
    // The level marker, dragged a division up: a fixed level; a double click makes it automatic again.
    CHECK(p.a.triggerMarks(ly, px));
    p.drag(l.plot.x1 - 4, ly, l.plot.x1 - 4, ly - l.plot.h() / 8);
    CHECK(!p.a.eng.trigger().autoLevel);
    ScopeState st;
    (void)p.a.eng.scope(&st);
    float ly2 = 0;
    CHECK(p.a.triggerMarks(ly2, px));
    NEAR(ly2, ly - l.plot.h() / 8, 2.0);
    p.a.doubleClick(l.plot.x1 - 4, ly2, {});
    CHECK(p.a.eng.trigger().autoLevel);
    // Normal: when the edges stop, the last triggered screen stays.
    p.click((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, MouseButton::Right);
    CHECK(p.menu("Normal: waits for an edge"));
    p.a.eng.simulate(p.a.eng.secondsPerDiv() * 25);   // live, the scope sweeps only a few divisions a second
    p.a.tick(0.03);
    CHECK(!p.a.ui.held.empty());
    ScopeTrigger t = p.a.eng.trigger();
    t.autoLevel = false; t.level = 1e6;
    p.a.setTrigger(t);
    p.a.tick(0.03);
    CHECK(!p.a.ui.held.empty());
    CHECK(p.a.scopeCurves().data() == p.a.ui.held.data());
    // Single: armed, then the screen of the next edge stays and the scope pauses.
    t.autoLevel = true;
    p.a.setTrigger(t);
    const Rc sr = p.button(Act::Single)->r;
    p.click((sr.x0 + sr.x1) / 2, (sr.y0 + sr.y1) / 2);
    CHECK(p.a.ui.singleArmed && p.a.eng.trigger().mode == ScopeTrigger::Mode::Single);
    for (int i = 0; i < 600 && p.a.ui.singleArmed; ++i) p.a.tick(0.03);
    CHECK(!p.a.ui.singleArmed && p.a.ui.scopePaused && !p.a.ui.frozen.empty());
    ScopeState st2;
    (void)p.a.eng.scope(&st2);
    CHECK(st2.edge > p.a.ui.armedAt);   // an edge after it was armed, not one already in the history
    // Saved with the file.
    CHECK(p.a.ed.whole().trigger.mode == ScopeTrigger::Mode::Auto);   // the editor's copy is not the trigger
}

TEST(scope_memory) {   // twenty screens are kept; a paused scope zooms and pans through them; Roll puts the newest at the right
    Person p;
    p.a.openExample("inverting-amp");
    Engine& g = p.a.eng;
    const double screen = 10 * g.secondsPerDiv();
    g.simulate(screen * 25);
    const ScopeCapture m = g.capture();
    CHECK(!m.probes.empty());
    NEAR(m.end - m.first, 20 * screen, screen * 0.01);
    NEAR(m.end, g.time(), screen * 0.01);
    const std::vector<Curve> a = g.scope(), b = curvesOf(m, m.t0, m.span);   // the screen shown is the capture's
    CHECK(a.size() == b.size() && !a.empty());
    if (!a.empty() && !b.empty()) { CHECK(a[0].points.size() == b[0].points.size()); NEAR(a[0].m.max, b[0].m.max, 0); }
    // Paused: the wheel zooms out about the mouse, a drag pans, a double click returns.
    p.a.tick(0.0);
    const Button* pause = nullptr;
    const UiLayout l = p.a.layout();
    for (const Button& bt : l.buttons) if (bt.act == Act::Pause) pause = &bt;
    CHECK(pause != nullptr);
    if (pause == nullptr) return;
    p.click((pause->r.x0 + pause->r.x1) / 2, (pause->r.y0 + pause->r.y1) / 2);
    CHECK(p.a.ui.scopePaused && !p.a.ui.memory.probes.empty());
    NEAR(p.a.ui.viewSpan, screen, screen * 1e-9);
    const float cx = (l.plot.x0 + l.plot.x1) / 2, cy = (l.plot.y0 + l.plot.y1) / 2;
    const double centre = p.a.ui.viewT0 + p.a.ui.viewSpan / 2;
    p.a.wheel(cx, cy, 1, {});
    NEAR(p.a.ui.viewSpan, screen / 2, screen * 1e-9);          // 1 ms/div to 500 us/div, about the time under the mouse
    NEAR(p.a.ui.viewT0 + p.a.ui.viewSpan / 2, centre, screen * 1e-6);
    p.a.wheel(cx, cy, -2, {});
    NEAR(p.a.ui.viewSpan, 2 * screen, screen * 1e-9);          // 2 ms/div, kept inside the memory
    CHECK(p.a.ui.viewT0 + p.a.ui.viewSpan <= p.a.ui.memory.end + 1e-12);
    CHECK(!p.a.ui.frozen.empty() && p.a.ui.frozen[0].m.hasFreq);
    if (!p.a.ui.frozen.empty()) NEAR(p.a.ui.frozen[0].m.freq, 1000, 10);   // measured over the zoomed window
    for (int i = 0; i < 8; ++i) p.a.wheel(cx, cy, -1, {});
    NEAR(p.a.ui.viewSpan, 20 * screen, screen * 1e-9);         // no further out than the whole memory
    NEAR(p.a.ui.viewT0, p.a.ui.memory.first, screen * 1e-9);
    for (int i = 0; i < 4; ++i) p.a.wheel(cx, cy, 1, {});
    const double t0 = p.a.ui.viewT0, span = p.a.ui.viewSpan;
    p.drag(cx, cy, cx - l.plot.w() / 10, cy);                   // one division to the left: later
    NEAR(p.a.ui.viewT0, t0 + span / 10, span * 1e-6);
    p.a.doubleClick(cx, cy, {});
    NEAR(p.a.ui.viewT0, p.a.ui.memory.t0, 0); NEAR(p.a.ui.viewSpan, screen, 0);
    p.click((pause->r.x0 + pause->r.x1) / 2, (pause->r.y0 + pause->r.y1) / 2);
    CHECK(!p.a.ui.scopePaused && p.a.ui.memory.probes.empty());
    // Roll: before a screen has passed the trace grows in from the right edge.
    ScopeTrigger t;
    t.mode = ScopeTrigger::Mode::Roll;
    p.a.setTrigger(t);
    p.a.command(Act::Restart);
    g.simulate(screen * 0.4);
    const std::vector<Curve> r = g.scope();
    CHECK(!r.empty() && !r[0].points.empty());
    if (!r.empty() && !r[0].points.empty()) { CHECK(r[0].points.front().x > 5.5); NEAR(r[0].points.back().x, 10, 0.05); }
    EQ(formatTrigger(t), "mode=3");
}
