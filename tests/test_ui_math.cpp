// tests/test_ui_math.cpp - the scope's math channel: its line in the file, the arithmetic of two curves with their units,
// the FFT of a known sine (frequency and level), and the Math menu, the math box and the FFT pane as a person uses them.
#include "../src/app/app.h"
#include "../src/app/scope_cursors.h"
#include "../src/app/scope_math.h"
#include "../src/core/sch_file.h"
#include "check.h"
#include <algorithm>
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
    const Button* button(Act act, const std::string& key = "") {
        static UiLayout l; l = a.layout();
        for (const Button& b : l.buttons) if (b.act == act && b.key == key) return &b;
        return nullptr;
    }
    bool press(Act act, const std::string& key = "") {
        const Button* b = button(act, key);
        if (b == nullptr) return false;
        const Rc r = b->r;
        click((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2);
        return true;
    }
    bool menu(const std::string& label) {
        const MenuGeom g = menuGeom(a.ui);
        for (size_t i = 0; i < a.ui.menu.items.size() && i < g.rows.size(); ++i)
            if (a.ui.menu.items[i].label == label) { const Rc r = g.rows[i]; click((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2); return true; }
        return false;
    }
};
Curve curveOf(const std::string& probe, double (*f)(double), int n = 2001) {   // x in divisions 0 .. 10
    Curve c;
    c.probe = probe;
    for (int i = 0; i < n; ++i) {
        const double x = 10.0 * i / (n - 1), v = f(x);
        c.points.push_back({x, v - 0.01, v + 0.01});
    }
    return c;
}
}  // namespace

TEST(math_file) {   // only when on; the op always, the rest when not the default; nonsense refused with its line
    ScopeMath m;
    EQ(formatMath(m), "");
    m.op = ScopeMath::Op::FFT; m.a = "P2"; m.window = 5; m.logFreq = false;
    EQ(formatMath(m), "op=fft a=P2 window=5 log=0");
    m = ScopeMath{}; m.op = ScopeMath::Op::Sub; m.a = "P1"; m.b = "P3";
    EQ(formatMath(m), "op=sub a=P1 b=P3");
    const std::string head = "Melange 2\ntitle t\ndt 1e-05\ndiv 0.001\n";
    const Schematic s = loadSchematic(head + "math " + formatMath(m) + "\nend\n");
    CHECK(s.math == m);
    CHECK(loadSchematic(saveSchematic(s)).math == m);
    CHECK(saveSchematic(Schematic{}).find("math") == std::string::npos);
    for (const char* bad : { "op=pow", "a=P1", "op=add a=", "op=fft window=6", "op=fft window=1.5", "op=fft log=2", "op=add colour=1", "op" }) {
        bool threw = false;
        try { (void)loadSchematic(head + "math " + bad + "\nend\n"); } catch (const CircuitError&) { threw = true; }
        CHECK_MSG(threw, bad);
    }
}

TEST(math_arithmetic) {   // point by point, b where a is; + and - keep the extremes; units follow the op
    const Curve a = curveOf("P1", [](double x) { return x; });
    const Curve b = curveOf("P2", [](double) { return 2.0; });
    const std::vector<Curve> curves{a, b};
    std::vector<Channel> chans(2);
    int ia = 0, ib = 0;
    ScopeMath m;
    mathInputs(m, curves, ia, ib);
    CHECK(ia == 0 && ib == 1);                       // none chosen: the first two
    m.a = "P2"; m.b = "nope";
    mathInputs(m, curves, ia, ib);
    CHECK(ia == 1 && ib == 0);
    mathInputs(m, {a}, ia, ib);
    CHECK(ia == 0 && ib == 0);                       // one curve: with itself
    m = ScopeMath{};
    Curve out;
    Channel ch;
    CHECK(!mathCurve(m, curves, chans, 1e-3, out, ch));   // off
    m.op = ScopeMath::Op::Sub;
    CHECK(mathCurve(m, curves, chans, 1e-3, out, ch));
    CHECK(out.probe == "M" && ch.math && out.points.size() == a.points.size());
    NEAR(out.points[1000].lo, 5 - 0.01 - 2.01, 1e-9);   // a.lo - b.hi
    NEAR(out.points[1000].hi, 5 + 0.01 - 1.99, 1e-9);
    NEAR(out.m.max, 10.01 - 1.99, 1e-9);
    EQ(unitOf(ch), "V");
    m.op = ScopeMath::Op::Add;
    CHECK(mathCurve(m, curves, chans, 1e-3, out, ch));
    NEAR(out.points[0].lo, -0.01 + 1.99, 1e-9);
    m.op = ScopeMath::Op::Mul;
    CHECK(mathCurve(m, curves, chans, 1e-3, out, ch));
    NEAR(out.points[1000].lo, 10, 1e-9);
    EQ(unitOf(ch), "V\xC2\xB2");
    chans[1].of = "R1";                               // a current: volts times amps are watts, volts over amps ohms
    CHECK(mathCurve(m, curves, chans, 1e-3, out, ch));
    EQ(unitOf(ch), "W");
    m.op = ScopeMath::Op::Div;
    CHECK(mathCurve(m, curves, chans, 1e-3, out, ch));
    EQ(unitOf(ch), "\xCE\xA9");
    NEAR(out.points[1000].lo, 2.5, 1e-9);
    m.a = "P2"; m.b = "P1";                           // 2 / x: the points where x is 0 are left out
    CHECK(mathCurve(m, curves, chans, 1e-3, out, ch));
    CHECK(out.points.size() == a.points.size() - 1);
    EQ(mathUnit(ScopeMath::Op::Div, "V", "V"), "");
    EQ(mathUnit(ScopeMath::Op::Add, "V", "A"), "");
    // b on other x positions: interpolated at a's.
    const Curve c = curveOf("P3", [](double x) { return 3 * x; }, 501);
    m = ScopeMath{}; m.op = ScopeMath::Op::Sub; m.a = "P1"; m.b = "P3";
    CHECK(mathCurve(m, {a, c}, {Channel{}, Channel{}}, 1e-3, out, ch));
    NEAR(0.5 * (out.points[333].lo + out.points[333].hi), -2 * a.points[333].x, 1e-6);
    // The names the menu and the box give it.
    const std::vector<std::string> ids{"P1", "P2"};
    m = ScopeMath{}; m.op = ScopeMath::Op::Sub;
    EQ(mathLabel(m, ids), "P1 \xE2\x88\x92 P2");
    m.a = "P2";
    EQ(mathLabel(m, ids), "P2 \xE2\x88\x92 P1");
    m.op = ScopeMath::Op::FFT;
    EQ(mathLabel(m, ids), "FFT of P2");
    m.op = ScopeMath::Op::Off;
    EQ(mathLabel(m, ids), "");
}

TEST(math_spectrum) {   // a 1 V sine at 1 kHz on 1 ms/div plus 0.5 V DC: its bin, -3.01 dBV, and the DC bin
    const Curve s = curveOf("P1", [](double x) { return 0.5 + std::sin(2 * 3.14159265358979 * x); });   // a cycle a division
    ScopeMath m;
    m.op = ScopeMath::Op::FFT;
    m.window = 5;                                     // flat top: the true amplitude between bins
    ScopeSpectrum sp;
    CHECK(scopeSpectrum(m, {s}, 1e-3, sp));
    CHECK(sp.source == 0 && sp.peak > 0);
    if (sp.peak <= 0) return;
    NEAR(sp.s.freq[static_cast<size_t>(sp.peak)], 1000, sp.s.binWidth);
    NEAR(sp.db[static_cast<size_t>(sp.peak)], 20 * std::log10(1 / std::sqrt(2.0)), 0.1);
    NEAR(sp.db[0], 20 * std::log10(0.5), 0.5);
    NEAR(sp.top, 0, 0);                               // -3 dB rounds up to the 0 dB line
    NEAR(sp.s.binWidth, 100, 1);                      // a screen of 10 ms
    m.window = 1;                                     // Hann: the same peak
    CHECK(scopeSpectrum(m, {s}, 1e-3, sp));
    NEAR(sp.s.freq[static_cast<size_t>(sp.peak)], 1000, sp.s.binWidth);
    m.op = ScopeMath::Op::Add;
    CHECK(!scopeSpectrum(m, {s}, 1e-3, sp));          // only for FFT
    m.op = ScopeMath::Op::FFT;
    CHECK(!scopeSpectrum(m, {}, 1e-3, sp));
    EQ(windowName(4), "Blackman-Harris");
}

TEST(math_mouse) {   // the Math button's menu; the math box; the FFT pane above the plot; saved with the file
    Person p;
    p.a.openExample("crossover");
    p.a.eng.setRunning(true);
    for (int i = 0; i < 30; ++i) p.a.tick(0.03);
    const Rc plot0 = p.a.layout().plot;
    CHECK(p.press(Act::Math));
    CHECK(p.a.ui.menu.open && p.menu("P1 + P2"));
    CHECK(p.a.ui.math.op == ScopeMath::Op::Add);
    CHECK(p.button(Act::Math) != nullptr && p.button(Act::Math)->on);
    CHECK(p.button(Act::Math, "box") != nullptr && p.button(Act::Math, "off") != nullptr);
    // The second signal from its page.
    CHECK(p.press(Act::Math) && p.menu("Second signal: P2\xE2\x80\xA6"));
    CHECK(p.a.ui.menu.open && p.menu("Second signal: P3"));
    EQ(p.a.ui.math.b, "P3");
    // The box opens the same menu: the spectrum of P1 instead.
    CHECK(p.press(Act::Math, "box"));
    CHECK(p.menu("FFT of P1 (its spectrum)"));
    CHECK(p.a.ui.math.op == ScopeMath::Op::FFT);
    const UiLayout l = p.a.layout();
    CHECK(l.fft.h() > 100 && l.fft.y0 == plot0.y0 && l.plot.y0 > l.fft.y1 && l.plot.y1 == plot0.y1);
    CHECK(p.press(Act::Math) && p.menu("FFT window: Hann\xE2\x80\xA6"));
    CHECK(p.menu("Flat top (truest amplitudes)"));
    CHECK(p.a.ui.math.window == 5);
    CHECK(p.press(Act::Math) && p.menu("FFT frequencies in decades"));
    CHECK(!p.a.ui.math.logFreq);
    // Saved with the circuit, and read back with it.
    Schematic s = p.a.ed.whole();
    s.math = p.a.ui.math;
    CHECK(loadSchematic(saveSchematic(s)).math == p.a.ui.math);
    // The dot turns it off; the pane goes.
    CHECK(p.press(Act::Math, "off"));
    CHECK(p.a.ui.math.op == ScopeMath::Op::Off);
    CHECK(p.a.layout().fft.h() == 0);
    // A channel's menu leads there too.
    CHECK(p.press(Act::Channel, "P1"));
    CHECK(p.menu("Math and FFT\xE2\x80\xA6"));
    CHECK(p.a.ui.menu.open && p.menu("P1 \xC3\x97 P3"));
    CHECK(p.a.ui.math.op == ScopeMath::Op::Mul);
    // A document brings its own.
    p.a.openExample("rc-charge");
    CHECK(p.a.ui.math.op == ScopeMath::Op::Off);
}

TEST(xy_file_and_points) {   // the xy line; the points pair each slice of x with y at the same time
    ScopeXY xy;
    EQ(formatXY(xy), "");
    xy.on = true;
    EQ(formatXY(xy), "on");
    xy.x = "P2"; xy.y = "P1";
    EQ(formatXY(xy), "on x=P2 y=P1");
    const std::string head = "Melange 2\ntitle t\ndt 1e-05\ndiv 0.001\n";
    const Schematic s = loadSchematic(head + "xy " + formatXY(xy) + "\nend\n");
    CHECK(s.xy == xy);
    CHECK(loadSchematic(saveSchematic(s)).xy == xy);
    CHECK(saveSchematic(Schematic{}).find("\nxy ") == std::string::npos);
    for (const char* bad : { "off", "x=P1", "on x=", "on z=P1", "on x" }) {
        bool threw = false;
        try { (void)loadSchematic(head + "xy " + bad + "\nend\n"); } catch (const CircuitError&) { threw = true; }
        CHECK_MSG(threw, bad);
    }
    // A sine against a cosine: every point on the unit circle.
    const Curve sn = curveOf("P1", [](double x) { return std::sin(2 * 3.14159265358979 * x / 10); });
    const Curve cs = curveOf("P2", [](double x) { return std::cos(2 * 3.14159265358979 * x / 10); });
    const auto pts = xyPoints(sn, cs);
    CHECK(pts.size() == sn.points.size());
    double worst = 0;
    for (const auto& [x, y] : pts) worst = std::max(worst, std::abs(std::hypot(x, y) - 1));
    NEAR(worst, 0, 1e-9);
    const Curve coarse = curveOf("P3", [](double x) { return std::cos(2 * 3.14159265358979 * x / 10); }, 401);
    NEAR(xyPoints(sn, coarse)[777].second, std::cos(2 * 3.14159265358979 * sn.points[777].x / 10), 1e-3);   // interpolated
    int ix = 0, iy = 0;
    xyInputs(xy, {sn, cs}, ix, iy);
    CHECK(ix == 1 && iy == 0);
    xyInputs(ScopeXY{}, {sn, cs}, ix, iy);
    CHECK(ix == 0 && iy == 1);
}

TEST(xy_mouse) {   // the XY button's menu turns it on; across and up from their pages; swap; the time-only markers rest
    Person p;
    p.a.openExample("crossover");
    p.a.eng.setRunning(true);
    for (int i = 0; i < 30; ++i) p.a.tick(0.03);
    p.a.ui.cursors.time = true;
    CHECK(p.press(Act::XY));
    CHECK(p.a.ui.menu.open && p.menu("XY: P1 across, P2 up"));
    CHECK(p.a.ui.xy.on && p.button(Act::XY) != nullptr && p.button(Act::XY)->on);
    CHECK(p.press(Act::XY) && p.menu("Up: P2\xE2\x80\xA6"));
    CHECK(p.menu("Up: P4"));
    EQ(p.a.ui.xy.y, "P4");
    CHECK(p.press(Act::XY) && p.menu("Swap across and up"));
    CHECK(p.a.ui.xy.x == "P4" && p.a.ui.xy.y == "P1");
    // No cursor, trigger or channel marker to catch in XY mode.
    const UiLayout l = p.a.layout();
    CHECK(p.a.cursorAt(l.plot.x0 + 3 * l.plot.w() / 10, l.plot.y0 + 50) == 0);
    float ly = 0, px = 0;
    CHECK(!p.a.triggerMarks(ly, px));
    // From a channel's menu too; back to time.
    CHECK(p.press(Act::Channel, "P1") && p.menu("XY mode\xE2\x80\xA6"));
    CHECK(p.a.ui.menu.open && p.menu("Time across (normal)"));
    CHECK(!p.a.ui.xy.on);
    CHECK(p.a.triggerMarks(ly, px));
    p.a.ui.xy.on = true;
    p.a.openExample("rc-charge");
    CHECK(!p.a.ui.xy.on);
}

TEST(afterglow) {   // screens kept while new and within the persistence; paused it holds; a new time base starts again
    Person p;
    p.a.openExample("rc-charge");
    Engine& g = p.a.eng;
    g.setRunning(true);
    const auto screens = [&](int n) {
        for (int i = 0; i < n; ++i) { g.simulate(g.secondsPerDiv() * 10.7); p.a.tick(0.05); }
    };
    screens(10);
    CHECK(p.a.ui.glow.screens.empty());               // off by default
    p.a.ui.prefs.afterglow = 2;                        // 1 s
    NEAR(afterglowSeconds(p.a.ui.prefs), 1, 0);
    screens(40);
    const ScopeGlow& gl = p.a.ui.glow;
    CHECK(gl.screens.size() >= 15 && gl.screens.size() <= 22);   // a screen each 0.05 s, the last second of them
    if (!gl.screens.empty()) {
        CHECK(gl.clock - gl.screens.front().at <= 1.0 + 1e-9);
        CHECK(!gl.screens.back().curves.empty() && gl.screens.back().curves[0].points.size() <= 500);
    }
    // Paused: the glow's clock stops, nothing is added or dropped.
    p.a.ui.scopePaused = true;
    const size_t n = gl.screens.size();
    const double clock = gl.clock;
    screens(10);
    CHECK(gl.screens.size() == n);
    NEAR(gl.clock, clock, 0);
    p.a.ui.scopePaused = false;
    // A new time base starts it again.
    g.setSecondsPerDiv(g.secondsPerDiv() * 2);
    p.a.tick(0.05);
    CHECK(gl.screens.size() <= 1);
    // The header's Afterglow button (or More's menu where it does not fit): its menu sets the setting; Clear empties it.
    screens(10);
    const auto glowMenu = [&]() {
        if (p.press(Act::Math, "glow")) return true;
        for (const Button& m : p.a.layout().buttons)
            if (m.act == Act::Math && m.key.rfind("more:", 0) == 0) return p.press(Act::Math, m.key) && p.menu("Afterglow\xE2\x80\xA6");
        return false;
    };
    CHECK(glowMenu() && p.menu("Long afterglow (3 s)"));
    NEAR(p.a.ui.prefs.afterglow, 3, 0);
    screens(5);
    CHECK(!gl.screens.empty());
    CHECK(glowMenu() && p.menu("Clear the afterglow"));
    CHECK(gl.screens.empty());
    CHECK(glowMenu() && p.menu("No afterglow"));
    screens(5);
    CHECK(gl.screens.empty() && p.a.ui.prefs.afterglow == 0);
    bool listed = false;
    for (const SettingDef& d : settingDefs()) listed = listed || std::string(d.key) == "afterglow";
    CHECK(listed);                                     // in the Settings dialog and Melange.ini
}

TEST(reference_traces) {   // saved as Ref A..D, at most four; drawn after the probes on the present time base; their menu
    Person p;
    p.a.openExample("rc-charge");
    Engine& g = p.a.eng;
    g.setRunning(true);
    for (int i = 0; i < 3; ++i) { g.simulate(g.secondsPerDiv() * 10.7); p.a.tick(0.05); }
    CHECK(p.a.saveRef("P1"));
    CHECK(!p.a.saveRef("P9"));                          // no such channel
    std::vector<ScopeRef>& refs = p.a.ui.refs;
    CHECK(refs.size() == 1);
    EQ(refs[0].name, "Ref A");
    EQ(refs[0].probe, "P1");
    CHECK(!refs[0].curve.points.empty());
    // As the scope draws it: after the probe's curve, marked, its x in the present time base's divisions.
    std::vector<Curve> curves = p.a.scopeCurves();
    const size_t probed = curves.size();
    std::vector<Channel> chans(probed);
    std::vector<TraceView> views(probed);
    for (size_t k = 0; k < probed; ++k) views[k] = traceView(curves[k], chans[k]);
    appendRefs(refs, refs[0].perDiv * 2, probed, curves, chans, views);
    CHECK(curves.size() == probed + 1 && chans.back().ref);
    EQ(curves.back().probe, "Ref A");
    NEAR(curves.back().points.back().x, refs[0].curve.points.back().x / 2, 1e-9);
    EQ(refLabel(refs, "Ref A"), "Ref A (P1)");
    // The channel menu saves; the box's dot hides; the box opens the menu; four at most; Clear all.
    CHECK(p.press(Act::Channel, "P1") && p.menu("Save as a reference trace"));
    CHECK(refs.size() == 2);
    EQ(refs[1].name, "Ref B");
    CHECK(p.press(Act::Math, "refdot|Ref A"));
    CHECK(!refs[0].shown);
    CHECK(p.press(Act::Math, "refbox|Ref B") && p.menu("Show Ref A (P1)"));
    CHECK(refs[0].shown);
    CHECK(p.press(Act::Math, "refbox|Ref B") && p.menu("Clear Ref A"));
    CHECK(refs.size() == 1);
    EQ(refs[0].name, "Ref B");
    CHECK(p.a.saveRef("P1"));
    EQ(refs[0].name, "Ref A");                         // the free name, kept in order
    CHECK(p.a.saveRef("P1") && p.a.saveRef("P1"));
    CHECK(refs.size() == 4 && !p.a.saveRef("P1"));
    // Kept across circuits, until cleared.
    p.a.openExample("rlc-ringing");
    CHECK(refs.size() == 4);
    CHECK(p.press(Act::Math, "refbox|Ref A") && p.menu("Clear all references"));
    CHECK(refs.empty());
}

TEST(cursors_on_a_reference) {   // the Cursors menu and the references' menu offer each reference; the reading follows it
    Person p;
    p.a.openExample("rc-charge");
    Engine& g = p.a.eng;
    g.setRunning(true);
    for (int i = 0; i < 3; ++i) { g.simulate(g.secondsPerDiv() * 10.7); p.a.tick(0.05); }
    CHECK(p.a.saveRef("P1"));
    p.a.cursorMenu(100, 100);
    bool listed = false;
    for (const MenuItem& it : p.a.ui.menu.items) listed = listed || it.label == "Voltage cursors on Ref A (P1)";
    CHECK(listed);
    CHECK(p.menu("Voltage cursors on Ref A (P1)"));
    EQ(p.a.ui.cursors.source, "Ref A");
    CHECK(p.a.ui.cursors.volts);
    std::vector<Curve> curves = p.a.scopeCurves();
    const size_t probed = curves.size();
    std::vector<Channel> chans(probed);
    std::vector<TraceView> views(probed);
    for (size_t k = 0; k < probed; ++k) views[k] = traceView(curves[k], chans[k]);
    appendRefs(p.a.ui.refs, g.secondsPerDiv(), probed, curves, chans, views);
    CHECK(cursorSource(p.a.ui.cursors, curves, chans) == static_cast<int>(probed));
    // From the reference's box too; hidden, the reading falls back to a shown channel.
    CHECK(p.press(Act::Math, "refbox|Ref A") && p.menu("Voltage cursors on Ref A"));
    EQ(p.a.ui.cursors.source, "Ref A");
    chans.back().shown = false;
    CHECK(cursorSource(p.a.ui.cursors, curves, chans) == 0);
}

namespace ohm { std::vector<Button> scopeTools(const UiState& s, const Editor& e); }   // layout_scope.cpp

TEST(scope_header_tools) {   // the tools in order of use; those that do not fit are in More's menu; FFT in one click
    Person p;
    p.a.openExample("crossover");
    const auto keys = [&]() {
        std::string out;
        for (const Button& b : p.a.layout().buttons)
            if (b.act == Act::Measure || b.act == Act::Cursors || b.act == Act::XY || (b.act == Act::Math && b.key.find('|') == std::string::npos && b.key != "off" && b.key != "box" && b.key != "analyze"))
                out += (b.act == Act::Measure ? "M" : b.act == Act::Cursors ? "C" : b.act == Act::XY ? "X" : b.key.empty() ? "m" : b.key.substr(0, 4)) + std::string(" ");
        return out;
    };
    const std::string wide = keys();
    CHECK(wide.rfind("M C fft m ", 0) == 0);           // the first four always first
    // Narrower: each tool still in the header or in More's menu.
    const size_t all = scopeTools(p.a.ui, p.a.ed).size();
    const Button* more = nullptr;
    static UiLayout keep;
    for (const float w : {1000.0f, 940.0f, 900.0f, 860.0f, 820.0f}) {
        p.a.resize(w, 1000);
        keep = p.a.layout();
        const std::string k = keys();
        size_t n = 0;
        for (const char c : k) n += c == ' ';
        more = nullptr;
        for (const Button& b : keep.buttons) if (b.act == Act::Math && b.key.rfind("more:", 0) == 0) more = &b;
        CHECK(more != nullptr ? static_cast<size_t>(std::atoi(more->key.c_str() + 5)) == n - 1 : n == all);
        if (more != nullptr) break;
    }
    CHECK(more != nullptr);
    if (more == nullptr) return;
    const size_t shown = static_cast<size_t>(std::atoi(more->key.c_str() + 5));
    CHECK(p.press(Act::Math, more->key) && p.a.ui.menu.items.size() == scopeTools(p.a.ui, p.a.ed).size() - shown);
    CHECK(p.menu("Ref\xE2\x80\xA6") && p.a.ui.menu.open && !p.a.ui.menu.items.empty());   // the tool's own menu opens
    p.a.ui.menu.open = false;
    // FFT: one click shows the first channel's spectrum; again, it closes.
    p.a.resize(1600, 1000);
    CHECK(p.press(Act::Math, "fft"));
    CHECK(p.a.ui.math.op == ScopeMath::Op::FFT && p.a.ui.math.a == "P1" && p.a.layout().fft.h() > 0);
    CHECK(p.press(Act::Math, "fft") && p.a.ui.math.op == ScopeMath::Op::Off);
}
