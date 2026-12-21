// tests/test_ui_cursors.cpp - the scope's cursors: what they read on a known curve, where time zero is (the trigger
// point, Roll's right edge, a paused scope's window), and the menu, the drags and the mouse's shape as a person uses them.
#include "../src/app/app.h"
#include "../src/app/scope_cursors.h"
#include "../src/app/scope_math.h"
#include "../src/app/values.h"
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
    bool press(Act act) {
        const Button* b = button(act);
        if (b == nullptr) return false;
        const Rc r = b->r;
        click((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2);
        return true;
    }
    bool rpress(Act act) {   // a right click: its menu
        const Button* b = button(act);
        if (b == nullptr) return false;
        const Rc r = b->r;
        click((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, MouseButton::Right);
        return true;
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
}  // namespace

TEST(cursor_readings) {   // a ramp of 1 V per division: the X lines read their times and values, the Y lines their volts
    Curve ramp, flat;
    ramp.probe = "P1";
    flat.probe = "P2";
    for (int i = 0; i <= 100; ++i) {
        const double x = i / 10.0;
        ramp.points.push_back({x, x - 0.01, x + 0.01});
        flat.points.push_back({x, 2.5, 2.5});
    }
    NEAR(valueAtDiv(ramp, 3.25), 3.25, 1e-9);
    NEAR(valueAtDiv(ramp, 0), 0, 1e-9);
    NEAR(valueAtDiv(ramp, 12), 10, 1e-9);          // past the end: the last value
    CHECK(std::isnan(valueAtDiv(Curve{}, 1)));
    std::vector<Curve> curves{ramp, flat};
    std::vector<Channel> chans(2);
    std::vector<TraceView> views(2);
    views[0].vpd = 0.5; views[0].automatic = false;
    views[1].vpd = 1;
    ScopeCursors c;
    c.time = c.volts = true;
    c.x1 = 2; c.x2 = 7; c.y1 = 2; c.y2 = -1;
    CursorReading r = cursorReading(c, curves, chans, views, 1e-3, 5);   // 1 ms/div, the trigger in the middle
    NEAR(r.t1, -3e-3, 1e-15);
    NEAR(r.t2, 2e-3, 1e-15);
    CHECK((r.rows.size()) == (size_t(2)));
    if (r.rows.size() == 2) {
        NEAR(r.rows[0].v1, 2, 1e-9); NEAR(r.rows[0].v2, 7, 1e-9);
        NEAR(r.rows[1].v1, 2.5, 1e-9);
        CHECK((r.rows[1].index) == (1));
    }
    CHECK((r.source) == (0));                               // no source chosen: the first shown
    NEAR(r.y1, 1, 1e-12);                          // 2 divisions at 0.5 V/div
    NEAR(r.y2, -0.5, 1e-12);
    // The Y lines on P2; a hidden channel has no row and cannot be the source.
    c.source = "P2";
    r = cursorReading(c, curves, chans, views, 1e-3, 5);
    CHECK((r.source) == (1));
    NEAR(r.y1, 2, 1e-12);
    chans[1].shown = false;
    r = cursorReading(c, curves, chans, views, 1e-3, 5);
    CHECK((r.source) == (0));
    CHECK((r.rows.size()) == (size_t(1)));
}

TEST(cursor_rows) {   // the readings in the table of values, and their rows without any curve (the layout's)
    Curve ramp, flat;
    ramp.probe = "P1"; flat.probe = "P2";
    flat.m.min = flat.m.max = flat.m.mean = 2.5;
    for (int i = 0; i <= 100; ++i) {
        const double x = i / 10.0;
        ramp.points.push_back({x, x - 0.01, x + 0.01});
        flat.points.push_back({x, 2.5, 2.5});
    }
    ScopeTraces t;
    t.curves = {ramp, flat};
    t.chans.resize(2);
    t.views.resize(2);
    t.views[0].vpd = 0.5; t.views[0].automatic = false;
    t.views[1].vpd = 1;
    UiState s;
    s.cursors.time = s.cursors.volts = true;
    s.cursors.x1 = 2; s.cursors.x2 = 7; s.cursors.y1 = 2; s.cursors.y2 = -1;
    ValueSource src;
    src.t = &t; src.perDiv = 1e-3; src.zeroDiv = 5;
    const Schematic doc;
    std::vector<ValueBlock> b = valueBlocks(s, doc, {"P1", "P2"}, &src);
    CHECK(b.size() == 2);                          // the traces' numbers, the cursors'
    if (b.size() != 2) return;
    const std::vector<ValueRow>& q = b[1].rows;
    CHECK(b[1].kind == ValueBlock::Kind::Cursors && q.size() == 4);   // the times, a row for each trace, the levels
    if (q.size() != 4) return;
    CHECK((q[0].cells == std::vector<std::string>{"-3 ms", "2 ms", "5 ms", "200 Hz"}));
    CHECK((q[1].cells == std::vector<std::string>{"2 V", "7 V", "5 V"}));
    CHECK((q[3].cells == std::vector<std::string>{"1 V", "-500 mV", "-1.5 V"}) && q[3].name.find("P1") != std::string::npos);
    const std::vector<ValueBlock> bare = valueBlocks(s, doc, {"P1", "P2"}, nullptr);
    CHECK(bare.size() == 2 && bare[1].rows.size() == 4 && bare[0].rows.size() == b[0].rows.size());   // as many rows as are drawn
    // The usual numbers: the ramp's from its lowest to its highest; a flat trace has no frequency.
    CHECK(b[0].rows.size() == 2 && b[0].rows[1].cells.size() == 5);
    if (b[0].rows.size() == 2 && b[0].rows[1].cells.size() == 5) { EQ(b[0].rows[1].cells[3], "2.5 V"); EQ(b[0].rows[1].cells[4], "--"); }
    // A current probe reads amps; the X lines on top of each other: no frequency.
    t.chans[0].of = "R1";
    s.cursors.x2 = s.cursors.x1;
    b = valueBlocks(s, doc, {"P1", "P2"}, &src);
    EQ(b[1].rows[0].cells[3], "--");
    EQ(b[1].rows[1].cells[0], "2 A");
    s.cursors.time = s.cursors.volts = false;
    CHECK(valueBlocks(s, doc, {"P1", "P2"}, &src).size() == 1);
}

TEST(cursor_time_zero) {   // X times count from the trigger point; Roll from the newest; paused from the window's trigger
    Person p;
    p.a.openExample("inverting-amp");
    Engine& g = p.a.eng;
    double perDiv = 0, zero = 0;
    cursorTimeBase(p.a.ui, g, perDiv, zero);
    NEAR(perDiv, g.secondsPerDiv(), 0);
    NEAR(zero, 0, 0);                              // the trigger at the left edge
    ScopeTrigger t;
    t.pos = 0.3;
    p.a.setTrigger(t);
    cursorTimeBase(p.a.ui, g, perDiv, zero);
    NEAR(zero, 3, 1e-12);
    t.mode = ScopeTrigger::Mode::Roll;
    p.a.setTrigger(t);
    cursorTimeBase(p.a.ui, g, perDiv, zero);
    NEAR(zero, 10, 0);
    // Paused and zoomed out to twice the screen: half the divisions, the trigger point where it was in time.
    t = ScopeTrigger{};
    t.pos = 0.5;
    p.a.setTrigger(t);
    p.a.ui.scopePaused = true;
    p.a.ui.memory.t0 = 1.0; p.a.ui.memory.span = 0.01;
    p.a.ui.viewT0 = 0.995; p.a.ui.viewSpan = 0.02;
    cursorTimeBase(p.a.ui, g, perDiv, zero);
    NEAR(perDiv, 0.002, 1e-15);
    NEAR(zero, 5, 1e-9);                           // the trigger at 1.005 s, 10 ms into the 20 ms window
}

TEST(cursor_mouse) {   // the Cursors button's menu turns them on; the lines drag; the mouse shows which way they go
    Person p;
    p.a.openExample("inverting-amp");
    p.a.eng.setRunning(true);
    for (int i = 0; i < 40; ++i) p.a.tick(0.03);
    CHECK(p.rpress(Act::Cursors));
    CHECK(p.a.ui.menu.open && p.menu("Time cursors (X1, X2)"));
    CHECK(p.a.ui.cursors.time && !p.a.ui.cursors.volts);
    const Button* cb = p.button(Act::Cursors);
    CHECK(cb != nullptr && cb->on);
    const UiLayout l = p.a.layout();
    const float divW = l.plot.w() / 10, mid = l.plot.y0 + l.plot.h() / 2;
    const float x2 = l.plot.x0 + 7 * divW;
    CHECK((p.a.cursorAt(x2 + 3, mid + 20)) == (2));
    CHECK((p.a.cursorAt(x2 + 9, mid + 20)) == (0));
    p.a.mouseMove(x2 + 2, mid + 20, {});
    CHECK(p.a.cursor() == Cursor::SizeWE);
    // X1 from 3 divisions to 1.5; it stays where it is let go.
    p.drag(l.plot.x0 + 3 * divW, mid + 30, l.plot.x0 + 1.5f * divW, mid + 60);
    NEAR(p.a.ui.cursors.x1, 1.5, 0.021);
    CHECK((p.a.ui.cursors.drag) == (0));
    // Dragged past the edge: held at it.
    p.drag(x2, mid, l.plot.x1 + 80, mid);
    NEAR(p.a.ui.cursors.x2, 10, 0);
    // The voltage lines, from a channel's menu.
    const std::string id = p.a.ed.probeIds().front();
    CHECK(p.rpress(Act::Channel));                  // the first channel's box: its menu
    CHECK(p.menu("Voltage cursors on " + id));
    CHECK(p.a.ui.cursors.volts && p.a.ui.cursors.source == id);
    const UiLayout l2 = p.a.layout();              // the table of values has a row more, the plot a little less
    const float divH2 = l2.plot.h() / 8, mid2 = l2.plot.y0 + l2.plot.h() / 2;
    const float y1 = mid2 - 2 * divH2;
    CHECK((p.a.cursorAt(l2.plot.x0 + 5.3f * divW, y1 + 2)) == (3));
    p.a.mouseMove(l2.plot.x0 + 5.3f * divW, y1 + 2, {});
    CHECK(p.a.cursor() == Cursor::SizeNS);
    p.drag(l2.plot.x0 + 5.3f * divW, y1, l2.plot.x0 + 5.3f * divW, mid2 - 0.5f * divH2);
    NEAR(p.a.ui.cursors.y1, 0.5, 0.021);
    // The readings follow: the gap between the X lines in the time base's seconds.
    double perDiv = 0, zero = 0;
    cursorTimeBase(p.a.ui, p.a.eng, perDiv, zero);
    const std::vector<Curve>& curves = p.a.scopeCurves();
    std::vector<Channel> chans;
    std::vector<TraceView> views;
    for (const Curve& c : curves) { chans.push_back(channelFor(p.a.ed.whole(), c.probe)); views.push_back(traceView(c, chans.back())); }
    const CursorReading r = cursorReading(p.a.ui.cursors, curves, chans, views, perDiv, zero);
    NEAR(r.t2 - r.t1, (p.a.ui.cursors.x2 - p.a.ui.cursors.x1) * p.a.eng.secondsPerDiv(), 1e-12);
    CHECK(!r.rows.empty() && r.source >= 0);
    // Put back, then hidden; hidden lines are not caught by the mouse.
    CHECK(p.rpress(Act::Cursors) && p.menu("Put the cursors back"));
    NEAR(p.a.ui.cursors.x1, 3, 0); NEAR(p.a.ui.cursors.y1, 2, 0);
    CHECK(p.rpress(Act::Cursors) && p.menu("Hide the cursors"));
    CHECK(!p.a.ui.cursors.time && !p.a.ui.cursors.volts);
    CHECK((p.a.cursorAt(l.plot.x0 + 3 * divW, mid)) == (0));
    // A paused scope's drag over empty plot still pans; over a line it moves the line.
    p.a.ui.cursors.time = true;
    p.press(Act::Pause);
    if (p.a.ui.scopePaused) {
        const double t0 = p.a.ui.viewT0;
        p.drag(l.plot.x0 + 3 * divW, mid, l.plot.x0 + 4 * divW, mid);
        NEAR(p.a.ui.viewT0, t0, 0);
        NEAR(p.a.ui.cursors.x1, 4, 0.021);
    }
}
