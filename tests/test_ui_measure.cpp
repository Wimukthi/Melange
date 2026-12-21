// tests/test_ui_measure.cpp - the scope's measurements: each against the exact value of a made-up signal, the file's
// measure lines, and the Measure menu, statistics and table as a person uses them.
#include "../src/app/app.h"
#include "../src/app/engine_measure.h"
#include "../src/app/theme.h"
#include "../src/core/sch_file.h"
#include "check.h"
#include <cmath>
#include <functional>
using namespace ohm;
namespace {
constexpr double kPi = 3.14159265358979323846;
/// A curve of 2000 points over 10 divisions of `perDiv` seconds, from f(t).
Curve made(const std::string& probe, double perDiv, const std::function<double(double)>& f) {
    Curve c;
    c.probe = probe;
    for (int i = 0; i < 2000; ++i) {
        const double x = i * 10.0 / 2000, v = f(x * perDiv);
        c.points.push_back({x, v, v});
    }
    return c;
}
/// A 1 kHz pulse from 0 to 5 V, high 30 % of the time, edges 10 us long, starting low.
double pulse(double t) {
    const double ph = std::fmod(t + 0.5e-3, 1e-3);   // the first rising edge at 0.5 ms
    if (ph < 10e-6) return 5 * ph / 10e-6;
    if (ph < 0.3e-3) return 5;
    if (ph < 0.3e-3 + 10e-6) return 5 * (1 - (ph - 0.3e-3) / 10e-6);
    return 0;
}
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
        for (const Button& b : l.buttons) if (b.act == act && (key.empty() || b.key == key)) return &b;
        return nullptr;
    }
    void press(const Button* b, MouseButton m = MouseButton::Left) { if (b != nullptr) click((b->r.x0 + b->r.x1) / 2, (b->r.y0 + b->r.y1) / 2, m); }
    bool menu(const std::string& label) {
        const MenuGeom g = menuGeom(a.ui);
        for (size_t i = 0; i < a.ui.menu.items.size() && i < g.rows.size(); ++i)
            if (a.ui.menu.items[i].label == label) { const Rc r = g.rows[i]; click((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2); return true; }
        return false;
    }
};
}  // namespace

TEST(measure_pulse) {   // a pulse: its levels, timing and edges, exactly
    const double perDiv = 0.5e-3;   // 5 ms on the screen: five pulses
    const Curve c = made("P1", perDiv, pulse);
    const auto m = [&](const char* k) { return measureValue(k, c, nullptr, perDiv); };
    NEAR(m("max"), 5, 1e-12); NEAR(m("min"), 0, 1e-12); NEAR(m("pkpk"), 5, 1e-12);
    NEAR(m("top"), 5, 1e-9); NEAR(m("base"), 0, 1e-9); NEAR(m("amp"), 5, 1e-9);
    NEAR(m("period"), 1e-3, 1e-8); NEAR(m("freq"), 1000, 0.01);
    NEAR(m("pwidth"), 0.3e-3, 1e-7);   // from the middle of the rising edge to the middle of the falling one
    NEAR(m("nwidth"), 0.7e-3, 1e-7);
    NEAR(m("duty"), 30, 0.02); NEAR(m("nduty"), 70, 0.02);
    NEAR(m("rise"), 8e-6, 0.3e-6); NEAR(m("fall"), 8e-6, 0.3e-6);   // 10 % to 90 % of a 10 us ramp, points 2.5 us apart
    NEAR(m("over"), 0, 1e-9); NEAR(m("pre"), 0, 1e-9);
    NEAR(m("edges"), 5, 0);
    NEAR(m("cmean"), 5 * (0.3e-3) / 1e-3, 0.03);   // 1.5 V over whole cycles
}

TEST(measure_sine) {   // a sine with an offset: the means and RMS values exactly; the phase of a shifted one
    const double perDiv = 0.5e-3;
    const Curve a = made("P1", perDiv, [](double t) { return 1 + 2 * std::sin(2 * kPi * 1000 * t); });
    const Curve b = made("P2", perDiv, [](double t) { return 2 * std::sin(2 * kPi * 1000 * t - kPi / 2); });   // 90 degrees later
    const auto m = [&](const char* k) { return measureValue(k, a, &b, perDiv); };
    NEAR(m("mean"), 1, 2e-3); NEAR(m("cmean"), 1, 2e-3);
    NEAR(m("crms"), std::sqrt(1 + 2.0), 2e-3);      // DC squared plus the sine's half amplitude squared
    NEAR(m("acrms"), std::sqrt(2.0), 2e-3);
    NEAR(m("rms"), std::sqrt(3.0), 2e-3);
    NEAR(m("top"), 3, 1e-3); NEAR(m("base"), -1, 1e-3);   // a sine has no flat top: max and min
    NEAR(m("freq"), 1000, 0.1);
    NEAR(m("delay"), 0.25e-3, 1e-6); NEAR(m("phase"), 90, 0.2);
    // An overshoot of 20 % on a pulse.
    const Curve o = made("P1", perDiv, [](double t) { const double v = pulse(t); const double ph = std::fmod(t + 0.5e-3, 1e-3); return ph > 10e-6 && ph < 20e-6 ? 6.0 : v; });
    NEAR(measureValue("over", o, nullptr, perDiv), 20, 1e-6);
    // Too little on the screen: no number.
    const Curve flat = made("P1", perDiv, [](double) { return 2.0; });
    CHECK(std::isnan(measureValue("freq", flat, nullptr, perDiv)) && std::isnan(measureValue("rise", flat, nullptr, perDiv)));
    NEAR(measureValue("mean", flat, nullptr, perDiv), 2, 1e-12);
    // The text.
    EQ(measureText(1.25e-6, MeasureUnit::Time, "V"), "1.25 \xC2\xB5s");
    EQ(measureText(0.5, MeasureUnit::Value, "A"), "500 mA");
    EQ(measureText(48.25, MeasureUnit::Percent, "V"), "48.2 %");
    EQ(measureText(std::nan(""), MeasureUnit::Freq, "V"), "--");
    ScopeStats s;
    for (double v : {1.0, 2.0, 3.0, 4.0}) s.add(v);
    NEAR(s.mean, 2.5, 1e-12); NEAR(s.min, 1, 0); NEAR(s.max, 4, 0); NEAR(s.sdev(), std::sqrt(5.0 / 3), 1e-12); CHECK(s.n == 4);
}

TEST(measure_file) {   // measure lines go into the file and back; nonsense is refused
    const std::string head = "Melange 2\ntitle t\ndt 1e-05\ndiv 0.001\n";
    const std::string text = head + "measure rise P1\nmeasure delay P1 P2\nend\n";
    const Schematic s = loadSchematic(text);
    CHECK(s.measures.size() == 2);
    if (s.measures.size() == 2) { EQ(s.measures[0].kind, "rise"); EQ(s.measures[1].probe2, "P2"); }
    CHECK(loadSchematic(saveSchematic(s)).measures == s.measures);
    for (const char* bad : { "measure speed P1", "measure rise", "measure rise P1 P2", "measure delay P1" }) {
        bool threw = false;
        try { (void)loadSchematic(head + bad + "\nend\n"); } catch (const CircuitError&) { threw = true; }
        CHECK_MSG(threw, bad);
    }
    std::string nine = head;
    for (int i = 0; i < 9; ++i) nine += "measure max P1\n";
    bool threw = false;
    try { (void)loadSchematic(nine + "end\n"); } catch (const CircuitError&) { threw = true; }
    CHECK(threw);
    for (const std::string& k : measureKinds()) CHECK_MSG(measureInfo(k) != nullptr && (measureInfo(k)->two == measureTakesTwo(k)), k);
    CHECK(measureKinds().size() == measureInfos().size());
}

TEST(measure_menu_and_statistics) {   // the menu adds them, a screen at a time they gather statistics, the table removes them
    Person p;
    p.a.openExample("inverting-amp");
    p.press(p.button(Act::Measure), MouseButton::Right);
    CHECK(p.a.ui.menu.open && p.menu("Time: frequency, rise, duty\xE2\x80\xA6"));
    CHECK(p.a.ui.menu.open && p.menu("Frequency of P1"));
    CHECK(p.a.ui.measures.size() == 1);
    p.press(p.button(Act::Measure), MouseButton::Right);
    CHECK(p.menu("Amplitude: max, min, RMS, mean\xE2\x80\xA6") && p.menu("Cycle RMS of P1"));
    CHECK(p.a.ui.measures.size() == 2);
    // The plot made room for the table.
    const UiLayout l = p.a.layout();
    CHECK(l.values.y0 >= l.plot.y1 + theme::kChannelBarH - 1 && l.values.y1 <= l.scope.y1 && l.values.h() >= 3 * theme::kValueRowH);
    p.a.eng.setRunning(true);
    p.a.eng.simulate(p.a.eng.secondsPerDiv() * 12);
    for (int i = 0; i < 10; ++i) p.a.tick(0.05);
    CHECK(p.a.ui.measureStats.size() == 2);
    if (p.a.ui.measureStats.size() == 2) {
        CHECK(p.a.ui.measureStats[0].n >= 3);
        NEAR(p.a.ui.measureStats[0].mean, 1000, 5);
        NEAR(p.a.ui.measureStats[1].mean, 2 / std::sqrt(2.0), 0.02);   // the output: 2 V peak
    }
    // Reset, then remove the first.
    p.press(p.button(Act::MeasureReset));
    CHECK(p.a.ui.measureStats[0].n == 0);
    p.press(p.button(Act::MeasureRemove, "0"));
    CHECK(p.a.ui.measures.size() == 1 && p.a.ui.measures[0].kind == "crms");
    // A second click on a measurement's row in the menu removes it.
    p.press(p.button(Act::Measure), MouseButton::Right);
    CHECK(p.menu("Amplitude: max, min, RMS, mean\xE2\x80\xA6") && p.menu("Cycle RMS of P1"));
    CHECK(p.a.ui.measures.empty());
}

TEST(measure_sample) {   // the screenshots' statistics: a few more screens, each measured
    Person p;
    p.a.openExample("astable");
    p.a.eng.simulate(p.a.eng.secondsPerDiv() * 25);
    const std::vector<ScopeStats> s = sampleMeasures(p.a.eng, { {"freq", "P1", ""} }, 3);
    CHECK(s.size() == 1 && s[0].n == 3);
}
