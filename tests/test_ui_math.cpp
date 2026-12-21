// tests/test_ui_math.cpp - the scope's math channel: its line in the file, the arithmetic of two curves with their units,
// the FFT of a known sine (frequency and level), and the Math menu, the math box and the FFT pane as a person uses them.
#include "../src/app/app.h"
#include "../src/app/formula.h"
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
    bool rpress(Act act, const std::string& key = "") {   // a right click: its menu
        const Button* b = button(act, key);
        if (b == nullptr) return false;
        const Rc r = b->r;
        click((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, MouseButton::Right);
        return true;
    }
    bool add(const std::string& label) { return press(Act::Math, "add") && menu(label); }   // + Add under the plot, then the item
    bool menu(const std::string& label) {
        const MenuGeom g = menuGeom(a.ui);
        for (size_t i = 0; i < a.ui.menu.items.size() && i < g.rows.size(); ++i)
            if (a.ui.menu.items[i].label == label) { const Rc r = g.rows[i]; click((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2); return true; }
        return false;
    }
};
void FrameAdd(Person& p) { p.a.ui.topic = "math"; p.a.ed.clearSelection(); p.press(Act::Page, "math:new|mul"); }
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
    CHECK(s.maths.size() == 1 && s.maths[0].name == "M1");   // a file from before the maths had names
    m.name = "M1";
    CHECK(s.maths[0] == m);
    CHECK(loadSchematic(saveSchematic(s)).maths == s.maths);
    // Several, a formula with blanks, scales and all; the names stay.
    ScopeMath f; f.op = ScopeMath::Op::Formula; f.name = "M4"; f.expr = "2 * P1 - abs(M1)"; f.vdiv = 0.5; f.pos = -1.5; f.shown = false;
    ScopeMath sp; sp.op = ScopeMath::Op::FFT; sp.name = "F1"; sp.a = "M4";
    Schematic many; many.maths = { m, f, sp };
    CHECK(loadSchematic(saveSchematic(many)).maths == many.maths);
    EQ(freeMathName(many.maths, ScopeMath::Op::Add), "M2"); EQ(freeMathName(many.maths, ScopeMath::Op::FFT), "F2"); EQ(freeMathName(many.maths, ScopeMath::Op::Add, { "M2" }), "M3");
    CHECK(saveSchematic(Schematic{}).find("math") == std::string::npos);
    for (const char* bad : { "op=pow", "a=P1", "op=add a=", "op=fft window=6", "op=fft window=1.5", "op=fft log=2", "op=add colour=1", "op", "op=formula", "op=add name=a|b", "op=add vdiv=-1", "op=add name=M1\nmath op=sub name=M1" }) {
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
    m.op = ScopeMath::Op::Sub; m.name = "M1";
    CHECK(mathCurve(m, curves, chans, 1e-3, out, ch));
    CHECK(out.probe == "M1" && ch.math && out.points.size() == a.points.size());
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

TEST(math_formula) {   // names by themselves, units, the problems in words, and a math trace that reads another
    const std::vector<std::string> ids{"P1", "P2", "X1.P3"};
    EQ(formulaText("2*P1 - p2", ids), "2*v(P1) - v(p2)");
    EQ(formulaText("abs(v(P1)) + i(R1)*X1.P3 + 2e3 + P9", ids), "abs(v(P1)) + i(R1)*v(X1.P3) + 2e3 + P9");
    EQ(formulaText("max(P1,P2)", ids), "max(v(P1),v(P2))");
    const auto unit = [](const char* text, const std::vector<std::string>& u) {
        return formulaUnit(sim::Expression(text), u, { { 1, 2 }, { 0.5, -3 }, { -4, 0.25 }, { 0, 1 } });
    };
    EQ(unit("v(a) - v(b)", {"V", "V"}), "V"); EQ(unit("v(a) * v(b)", {"V", "A"}), "W"); EQ(unit("v(a) / v(b)", {"V", "A"}), "\xCE\xA9");
    EQ(unit("v(a) / v(b)", {"V", "V"}), ""); EQ(unit("2 * v(a) + v(b) + 1", {"V", "V"}), "V"); EQ(unit("v(a) + v(b)", {"V", "A"}), "");
    EQ(unit("abs(v(a)) + v(b)*0", {"W", "W"}), "W"); EQ(unit("sin(v(a)) + v(b)", {"V", "V"}), ""); EQ(unit("v(a) * v(b)", {"V", "V"}), "V\xC2\xB2");
    const Curve a = curveOf("P1", [](double x) { return x; });
    const Curve b = curveOf("P2", [](double) { return 2.0; });
    ScopeMath m; m.op = ScopeMath::Op::Formula; m.name = "M1"; m.expr = "P1 - P2";
    Curve out; Channel ch;
    CHECK(mathCurve(m, {a, b}, std::vector<Channel>(2), 1e-3, out, ch) && out.probe == "M1");
    NEAR(out.points[1000].lo, 5 - 0.01 - 2.01, 1e-9); NEAR(out.points[1000].hi, 5 + 0.01 - 1.99, 1e-9); EQ(unitOf(ch), "V");   // as the difference
    m.expr = "P1 * P2 + time"; CHECK(mathCurve(m, {a, b}, std::vector<Channel>(2), 1e-3, out, ch));
    NEAR(out.points[1000].lo, 10 + 5e-3, 1e-9);
    m.expr = "1 / P1"; CHECK(mathCurve(m, {a}, std::vector<Channel>(1), 1e-3, out, ch) && out.points.size() == a.points.size() - 1);
    m.expr = "P1 - P7"; CHECK(!mathCurve(m, {a, b}, std::vector<Channel>(2), 1e-3, out, ch) && !ch.problem.empty());
    m.expr = "P1 - "; CHECK(!mathCurve(m, {a, b}, std::vector<Channel>(2), 1e-3, out, ch) && !ch.problem.empty());
    CHECK(formulaProblem("P1 + P2", ids).empty() && formulaProblem("v(p1) / 2", ids).empty() && !formulaProblem("P1 + Q", ids).empty() && !formulaProblem("P5", ids).empty());
    // Each reads the ones before it; one that cannot be worked out keeps its place, so the colours stay.
    UiState s;
    ScopeMath m1, m2, m3; m1.op = ScopeMath::Op::Add; m1.name = "M1"; m1.a = "P1"; m1.b = "P2";
    m2.op = ScopeMath::Op::Formula; m2.name = "M2"; m2.expr = "nothing"; m3 = m2; m3.name = "M3"; m3.expr = "M1 * 2"; m3.pos = 2;
    s.maths = { m1, m2, m3 };
    const ScopeTraces t = scopeTraces(s, Schematic{}, {a, b}, 1e-3);
    CHECK(t.curves.size() == 5 && t.chans.size() == 5 && t.views.size() == 5 && t.curves[3].points.empty() && t.curves[4].probe == "M3");
    NEAR(0.5 * (t.curves[4].points[1000].lo + t.curves[4].points[1000].hi), 14, 1e-9); NEAR(t.views[4].pos, 2, 0); EQ(unitOf(t.chans[4]), "V");
    CHECK(mathSources(s, {"P1", "P2"}, "M2") == (std::vector<std::string>{"P1", "P2", "M1"}) && mathSources(s, {"P1", "P2"}, "").size() == 5);
    m1.op = ScopeMath::Op::Mul; EQ(mathText(m1, {"P1", "P2"}), "P1 * P2"); m1.op = ScopeMath::Op::Sub; EQ(mathText(m1, {"P1", "P2"}), "P1 - P2");
}

TEST(math_mouse) {   // several at once: made from the page, each with its box, menu and page; spectra over each other; saved
    Person p;
    p.a.openExample("crossover");
    p.a.eng.setRunning(true);
    for (int i = 0; i < 30; ++i) p.a.tick(0.03);
    using Op = ScopeMath::Op;
    std::vector<ScopeMath>& maths = p.a.ui.maths;
    const Rc plot0 = p.a.layout().plot;
    CHECK(p.add("Math\xE2\x80\xA6") && p.a.ui.topic == "math" && p.press(Act::Page, "math:b||P3") && p.press(Act::Page, "math:new|add"));
    CHECK(maths.size() == 1 && maths[0].op == Op::Add && maths[0].name == "M1" && maths[0].a == "P1" && maths[0].b == "P3" && p.a.ui.topic == "math:M1");
    CHECK(p.button(Act::Math, "mathbox|M1") != nullptr && p.button(Act::Math, "mathdot|M1") != nullptr);
    CHECK(p.press(Act::Page, "math:b|M1|P2") && maths[0].b == "P2" && p.press(Act::Page, "math:op|M1|sub") && maths[0].op == Op::Sub);
    // The right click's menu.
    CHECK(p.rpress(Act::Math, "mathbox|M1") && p.menu("Second trace: P2\xE2\x80\xA6"));
    CHECK(p.a.ui.menu.open && p.menu("Second trace: P3") && maths[0].b == "P3");
    // Written out as a formula, then changed; a mistake keeps the box open with the reason.
    CHECK(p.press(Act::Page, "math:op|M1|formula") && maths[0].op == Op::Formula);
    EQ(maths[0].expr, "P1 - P3");
    CHECK(p.press(Act::Page, "page:edit|formula") && p.a.ui.editPart == kMathEdit && !p.a.ui.edit.examples.empty() && p.a.ui.edit.names.size() >= 3);
    p.a.editDone("P1 - Q9", true); CHECK(p.a.ui.editPart == kMathEdit && !p.a.ui.edit.error.empty());
    p.a.editDone("2 * P1", true); CHECK(p.a.ui.editPart < 0 && maths[0].expr == "2 * P1");
    // A second one from a typed formula that reads the first; every example of the card works.
    CHECK(p.add("Math\xE2\x80\xA6") && p.press(Act::Page, "page:edit|newformula"));
    const std::vector<EditHelp::Example> examples = p.a.ui.edit.examples;
    for (const auto& e : examples) CHECK_MSG(formulaProblem(e.text, p.a.ui.edit.names).empty(), e.text);
    p.a.editDone("M1 / 2"); CHECK(maths.size() == 2 && maths[1].name == "M2" && p.a.ui.topic == "math:M2");
    const std::vector<Curve> curves = p.a.scopeCurves();
    CHECK(curves.size() >= 4 && curves.back().probe == "M2" && !curves.back().points.empty());
    if (curves.size() >= 4 && !curves.back().points.empty()) NEAR(curves.back().points[50].hi, curves[0].points[50].hi, 1e-6);
    // Its own scale and place: the wheel over its box, the page's buttons, the marker's double click; measured and copied like any trace.
    { const Rc r = p.button(Act::Math, "mathbox|M2")->r; p.a.wheel(r.x1 - 5, r.y0 + 5, 1, {}); const double was = maths[1].vdiv; p.a.wheel(r.x1 - 5, r.y0 + 5, 1, {}); CHECK(was > 0 && maths[1].vdiv > 0 && maths[1].vdiv < was); }
    CHECK(p.press(Act::Page, "ch:M2|pos|0.5") && maths[1].pos == 0.5);
    CHECK(p.press(Act::Page, "ch:M2|vdiv|auto") && maths[1].vdiv == 0);
    p.a.ui.topic = "math:M2"; p.a.ui.pageScroll = 200;
    CHECK(p.press(Act::Page, "page:src|M2") && p.a.ui.topic == "meas" && p.press(Act::Page, "meas:add|rms"));
    CHECK(p.a.ui.measures.size() == 1 && p.a.ui.measures[0].probe == "M2");
    p.a.saveRef("M2"); CHECK(p.a.ui.refs.size() == 1 && std::string(unitOf(p.a.ui.refs[0].chan)) == "V");
    for (int i = 0; i < 20; ++i) p.a.tick(0.03);
    CHECK(!p.a.ui.measureStats.empty() && p.a.ui.measureStats[0].n > 0 && p.a.ui.measureStats[0].mean > 0);
    // Spectra: of the first trace, then of another, in one pane; the window and the frequencies.
    CHECK(p.add("Spectrum (FFT)") && maths.size() == 3 && maths[2].name == "F1" && maths[2].a == "P1" && p.a.ui.topic == "math:F1");
    const UiLayout l = p.a.layout();
    CHECK(l.fft.h() > 60 && l.fft.y0 == plot0.y0 && l.plot.y0 > l.fft.y1);
    CHECK(p.rpress(Act::Math, "mathbox|F1") && p.menu("FFT window: Hann\xE2\x80\xA6"));
    CHECK(p.menu("Flat top (truest amplitudes)") && maths[2].window == 5);
    CHECK(p.add("Spectrum (FFT)") && maths.size() == 4 && maths[3].a == "P2");
    CHECK(p.rpress(Act::Math, "mathbox|F2") && p.menu("FFT frequencies in decades") && !maths[2].logFreq && !maths[3].logFreq);   // one pane, one axis
    // Saved with the circuit, and read back with it.
    Schematic s = p.a.ed.whole();
    s.maths = maths;
    CHECK(loadSchematic(saveSchematic(s)).maths == maths);
    // The dot hides; the pane goes with the last one shown; removing says who used it.
    CHECK(p.press(Act::Math, "mathdot|F1") && !maths[2].shown && p.a.layout().fft.h() > 0 && p.press(Act::Math, "mathdot|F2") && p.a.layout().fft.h() == 0);
    CHECK(p.rpress(Act::Math, "mathbox|F2") && p.menu("Remove it") && maths.size() == 3);
    CHECK(p.rpress(Act::Math, "mathbox|M1") && p.menu("Remove it") && maths.size() == 2);   // M2's formula names it: the box says so
    { const ScopeTraces t = scopeTraces(p.a.ui, p.a.ed.whole(), p.a.eng.scope(), 1e-3); CHECK(!t.chans.back().problem.empty()); }
    // A channel's menu leads there too, with that trace first.
    CHECK(p.rpress(Act::Channel, "P2") && p.menu("Math\xE2\x80\xA6") && p.a.ui.topic == "math" && p.a.ui.mathDraft.a == "P2");
    CHECK(p.rpress(Act::Channel, "P3") && p.menu("Spectrum (FFT)") && maths.back().a == "P3");
    for (int k = 0; k < 9; ++k) FrameAdd(p);
    CHECK(maths.size() == kMaxMaths);
    // A document brings its own.
    p.a.openExample("rc-charge");
    CHECK(maths.empty());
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
    CHECK(p.rpress(Act::XY));
    CHECK(p.a.ui.menu.open && p.menu("XY: P1 across, P2 up"));
    CHECK(p.a.ui.xy.on && p.button(Act::XY) != nullptr && p.button(Act::XY)->on);
    CHECK(p.rpress(Act::XY) && p.menu("Up: P2\xE2\x80\xA6"));
    CHECK(p.menu("Up: P4"));
    EQ(p.a.ui.xy.y, "P4");
    CHECK(p.rpress(Act::XY) && p.menu("Swap across and up"));
    CHECK(p.a.ui.xy.x == "P4" && p.a.ui.xy.y == "P1");
    // No cursor, trigger or channel marker to catch in XY mode.
    const UiLayout l = p.a.layout();
    CHECK(p.a.cursorAt(l.plot.x0 + 3 * l.plot.w() / 10, l.plot.y0 + 50) == 0);
    float ly = 0, px = 0;
    CHECK(!p.a.triggerMarks(ly, px));
    // From a channel's menu too; back to time.
    CHECK(p.rpress(Act::Channel, "P1") && p.menu("XY mode\xE2\x80\xA6"));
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
        if (p.rpress(Act::Math, "glow")) return true;
        p.a.glowMenu(100, 100);                        // it does not fit: its menu all the same
        return p.a.ui.menu.open;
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
    CHECK(p.rpress(Act::Channel, "P1") && p.menu("Save as a reference trace"));
    CHECK(refs.size() == 2);
    EQ(refs[1].name, "Ref B");
    CHECK(p.press(Act::Math, "refdot|Ref A"));
    CHECK(!refs[0].shown);
    CHECK(p.rpress(Act::Math, "refbox|Ref B") && p.menu("Show Ref A (P1)"));
    CHECK(refs[0].shown);
    CHECK(p.rpress(Act::Math, "refbox|Ref B") && p.menu("Clear Ref A"));
    CHECK(refs.size() == 1);
    EQ(refs[0].name, "Ref B");
    CHECK(p.a.saveRef("P1"));
    EQ(refs[0].name, "Ref A");                         // the free name, kept in order
    CHECK(p.a.saveRef("P1") && p.a.saveRef("P1"));
    CHECK(refs.size() == 4 && !p.a.saveRef("P1"));
    // Kept across circuits, until cleared.
    p.a.openExample("rlc-ringing");
    CHECK(refs.size() == 4);
    CHECK(p.rpress(Act::Math, "refbox|Ref A") && p.menu("Clear all references"));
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
    CHECK(p.rpress(Act::Math, "refbox|Ref A") && p.menu("Voltage cursors on Ref A"));
    EQ(p.a.ui.cursors.source, "Ref A");
    chans.back().shown = false;
    CHECK(cursorSource(p.a.ui.cursors, curves, chans) == 0);
}

namespace ohm { std::vector<Button> scopeTools(const UiState& s, const Editor& e); }   // layout_scope.cpp

TEST(scope_header_tools) {   // the tools in order of use; those that do not fit are in More's menu; + Add holds the rest
    Person p;
    p.a.openExample("crossover");
    const auto keys = [&]() {
        std::string out;
        for (const Button& b : p.a.layout().buttons) {
            if (b.act == Act::Measure) out += "M ";
            if (b.act == Act::Cursors) out += "C ";
            if (b.act == Act::XY) out += "X ";
            if (b.act == Act::Math && b.key == "glow") out += "g ";
        }
        return out;
    };
    EQ(keys(), "C M X g ");
    // Narrower: each tool still in the row or in More's menu, everything inside the panel, nothing on top of another.
    const size_t all = scopeTools(p.a.ui, p.a.ed).size();
    std::string more;
    for (const float w : {1500.0f, 1300.0f, 1200.0f, 1150.0f, 1100.0f, 1050.0f, 1000.0f, 900.0f, 760.0f}) {
        p.a.resize(w, 1000);
        const UiLayout l = p.a.layout();
        const size_t shown = keys().size() / 2;
        std::string here;
        std::vector<Rc> head;
        for (const Button& b : l.buttons) {
            if (b.act == Act::Math && b.key.rfind("more:", 0) == 0) here = b.key;
            if (b.act == Act::PanelGrip || b.act == Act::Splitter || !l.scope.has(b.r.x0, b.r.y0) || b.r.y0 >= l.scope.y0 + l.scopeHead) continue;
            CHECK(b.r.x1 <= l.scope.x1);
            for (const Rc& o : head) CHECK(o.x1 <= b.r.x0 + 0.01f || o.x0 >= b.r.x1 - 0.01f || o.y1 <= b.r.y0 || o.y0 >= b.r.y1);
            head.push_back(b.r);
        }
        CHECK(here.empty() ? shown == all : static_cast<size_t>(std::atoi(here.c_str() + 5)) == shown);
        if (!here.empty() && more.empty()) {
            more = here;
            CHECK(p.press(Act::Math, more) && p.a.ui.menu.items.size() == all - shown);
            CHECK(p.menu("Afterglow\xE2\x80\xA6") && p.a.ui.topic == "screen");   // the tool does what its button does
        }
    }
    CHECK(!more.empty());
    // The spectrum: one click in + Add shows the first channel's; a click on its box, then Remove it, closes it.
    p.a.resize(1600, 1000);
    CHECK(p.add("Spectrum (FFT)"));
    CHECK(p.a.ui.maths.size() == 1 && p.a.ui.maths[0].a == "P1" && p.a.layout().fft.h() > 0);
    CHECK(p.press(Act::Page, "math:remove|F1") && p.a.ui.maths.empty() && p.a.ui.topic == "math:F1" && p.a.layout().fft.h() == 0);
}
