// tests/test_ui_speed.cpp - the speed of the live simulation: the engine runs as fast as asked, says what it reaches,
// and a person finds it beside the time base, in the right panel and on the keys , and .
#include <cmath>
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
const Schematic& circuit(const std::string& key) {
    for (const Example& e : examples()) if (e.key == key) return e.schematic;
    throw CircuitError("no example " + key);
}
/// How much circuit time passes in a second of 60 frames.
double inOneSecond(Engine& g) {
    const double t = g.time();
    for (int i = 0; i < 60; ++i) g.advance(1 / 60.0, 1);
    return g.time() - t;
}
bool press(App& a, const std::string& key) {
    const UiLayout l = a.layout();
    for (const Button& b : l.buttons)
        if (b.act == Act::Page && b.key == key) {
            const float x = (b.r.x0 + b.r.x1) / 2, y = (b.r.y0 + b.r.y1) / 2;
            a.mouseMove(x, y, {}); a.mouseDown(MouseButton::Left, x, y, {}); a.mouseUp(MouseButton::Left, x, y, {});
            return true;
        }
    return false;
}
}  // namespace

TEST(speed_of_the_engine) {   // a screen in 2 s, times the factor; or a second in a second, whatever the time base
    using Kind = SimSpeed::Kind;
    const Schematic s = circuit("rc-charge");
    const double div = s.secondsPerDiv;
    Engine g; g.restart(s); g.setRunning(true);
    NEAR(inOneSecond(g), 5 * div, 0.1 * div);
    NEAR(g.reachedRate(), 5 * div, 0.3 * div); NEAR(g.wantedRate(), 5 * div, 1e-12); CHECK(!g.heldBack());
    g.setSpeed({ Kind::Screen, 0.1 });
    CHECK(g.reachedRate() == 0);   // not the old speed's
    NEAR(inOneSecond(g), 0.5 * div, 0.05 * div);
    g.setSpeed({ Kind::Screen, 10 }); NEAR(inOneSecond(g), 50 * div, div);
    g.setSpeed({ Kind::RealTime, 0.02 }); NEAR(g.wantedRate(), 0.02, 1e-12); NEAR(inOneSecond(g), 0.02, 0.001);
    g.setSecondsPerDiv(div * 2); NEAR(g.wantedRate(), 0.02, 1e-12);   // the time base does not change real time
    g.setSpeed({ Kind::Max, 1 }); CHECK(std::isinf(g.wantedRate()));
    const double t = g.time(); g.advance(1 / 60.0, 0.005); CHECK(g.time() > t); CHECK(!g.heldBack());
    g.setRunning(false); CHECK(g.reachedRate() == 0);
}

TEST(speed_same_results) {   // the speed is only how fast one watches: after the same time the circuit is where it is anyway
    const Schematic s = circuit("rc-charge");
    std::vector<double> v;
    for (const double f : { 0.2, 1.0, 5.0 }) {
        Engine g; g.restart(s); g.setRunning(true); g.setSpeed({ SimSpeed::Kind::Screen, f });
        while (g.time() < s.secondsPerDiv * 3) g.advance(1 / 60.0, 1);
        const double left = std::round((s.secondsPerDiv * 60 - g.time()) / s.dt) * s.dt;
        g.simulate(left);
        v.push_back(g.nodeVoltage(g.netlist().probes.begin()->second));
    }
    NEAR(v[0], v[1], 1e-9); NEAR(v[2], v[1], 1e-9);
}

TEST(speed_words) {
    using Kind = SimSpeed::Kind;
    EQ(speedText({}), "Normal"); EQ(speedText({ Kind::Screen, 0.1 }), "\xC3\x97 1/10"); EQ(speedText({ Kind::Screen, 5 }), "\xC3\x97 5"); EQ(speedText({ Kind::RealTime, 1 }), "Real time"); EQ(speedText({ Kind::Max, 1 }), "Fastest");
    EQ(speedWords(1.0), "as fast as in reality"); EQ(speedWords(0.02), "50 times slower than in reality"); EQ(speedWords(170e-6), "5900 times slower than in reality");
    EQ(speedWords(1e-7), "10 million times slower than in reality"); EQ(speedWords(3), "3 times faster than in reality"); EQ(speedWords(0), "");
    SimSpeed s; for (int k = 0; k < 20; ++k) s = stepSpeed(s, 1);
    NEAR(s.factor, 100, 1e-9); s = stepSpeed(s, -40); NEAR(s.factor, 0.01, 1e-12); s = stepSpeed(s, 6); NEAR(s.factor, 1, 1e-12);
    CHECK(stepSpeed({ Kind::Max, 1 }, -1) == SimSpeed{} && stepSpeed({ Kind::Max, 1 }, 1).kind == Kind::Max);
}

TEST(speed_in_the_window) {
    using Kind = SimSpeed::Kind;
    Quiet h; App a{ h }; a.resize(1600, 1000); a.openExample("rc-charge");
    CHECK(press(a, "page:open|speed")); EQ(a.ui.topic, "speed");
    CHECK(press(a, "page:speed|slow")); NEAR(a.eng.speed().factor, 0.1, 1e-12);
    CHECK(press(a, "page:speed|1")); NEAR(a.eng.speed().factor, 0.2, 1e-12);
    CHECK(press(a, "page:speed|real") && a.eng.speed().kind == Kind::RealTime);
    CHECK(press(a, "page:speed|max") && a.eng.speed().kind == Kind::Max);
    CHECK(press(a, "page:speed|normal") && a.eng.speed() == SimSpeed{});
    CHECK(a.key(App::kComma, {}, false)); NEAR(a.eng.speed().factor, 0.5, 1e-12);
    CHECK(a.key(App::kDot, {}, false) && a.key(App::kDot, {}, false)); NEAR(a.eng.speed().factor, 2, 1e-12);
    CHECK(press(a, "page:edit|speed")); a.editDone("1/4"); NEAR(a.eng.speed().factor, 0.25, 1e-12);
    CHECK(press(a, "page:edit|speed")); a.editDone("0"); NEAR(a.eng.speed().factor, 0.25, 1e-12); CHECK(a.ui.messageIsError);
    a.openExample("rlc-ringing"); CHECK(a.eng.speed() == SimSpeed{});   // another circuit begins at the normal speed
}
