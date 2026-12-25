// tests/test_ai_goal_measure.cpp - ai_goal_check.h: the CHECK lines, and what is measured against circuits with known formulas.
#include "ai_person.h"
#include "../src/app/ai_goal_check.h"
#include <chrono>
#include <cmath>
using namespace aitest;

namespace {
constexpr double kPi = 3.14159265358979;
const Schematic& drawing(const std::string& key) { for (const Example& e : examples()) if (e.key == key) return e.schematic; throw CircuitError("no example " + key); }
void put(Schematic& s, const std::string& id, const std::string& what, double v) { for (Part& p : s.parts) if (p.comp.id == id) p.comp.set(what, v); }
/// The one check of this line, measured.
GoalReading one(const Schematic& s, const std::string& line, GoalRun* run = nullptr) {
    std::vector<std::string> wrong; std::vector<GoalCheck> c = goalChecks("CHECK " + line, wrong); GoalReading bad;
    if (c.size() != 1) { bad.error = "not read: " + (wrong.empty() ? line : wrong[0]); return bad; }
    if (bad.error = goalFits(c[0], s); !bad.error.empty()) return bad;
    const GoalRun r = goalMeasure(s, c, nullptr); if (run != nullptr) *run = r;
    if (!r.error.empty()) { bad.error = r.error; return bad; }
    return r.readings[0];
}
void near_(const Schematic& s, const std::string& line, double want, double share) { const GoalReading r = one(s, line); CHECK_MSG(r.error.empty() && std::abs(r.value - want) <= share * std::abs(want), line + ": " + std::to_string(r.value) + " for " + std::to_string(want) + " " + r.error + " " + r.note); }
Schematic parts(const std::string& lines) { return loadSchematic("Melange 2\ntitle t\ndt 1e-06\ndiv 0.001\n" + lines + "end\n"); }
}  // namespace

TEST(ai_goal_lines) {
    std::vector<std::string> wrong;
    const std::vector<GoalCheck> c = goalChecks("Hello.\n```\nCHECK P2 frequency = 1 kHz within 5%\n- CHECK P1 gain at 1k = 26 dB within 1\n**CHECK I( R1 ) mean \xE2\x89\xA4 20 mA**\ncheck first P1 peak to peak > 2\nCHECK P1 mean = 0 within 10m\nCHECK P1 duty cycle = 25% within 2%\n```", wrong);
    CHECK_MSG(c.size() == 6 && wrong.empty(), std::to_string(c.size()) + (wrong.empty() ? "" : wrong[0])); if (c.size() != 6) return;
    EQ(goalName(c[0]), "P2 frequency"); NEAR(c[0].within, 50, 1e-9); EQ(goalWant(c[0]), "1 kHz \xC2\xB1 5 %");
    CHECK(c[1].db && c[1].at == 1000 && c[1].target == 26 && c[1].within == 1); EQ(c[2].probe, "I(R1)"); CHECK(c[2].op == '<'); NEAR(c[2].target, 0.02, 1e-12);
    CHECK(c[3].first && std::string(c[3].kind->key) == "pkpk" && c[3].op == '>'); NEAR(c[4].within, 0.01, 1e-12); NEAR(c[5].within, 2, 1e-12);
    for (const char* bad : { "CHECK", "CHECK ", "CHECK P1", "CHECK P1 =", "CHECK P1 mean = lots", "CHECK P1 colour = 3", "CHECK P1 mean = 0", "CHECK = 5", "CHECK P1 frequency = -3", "CHECK P1 mean = 1e300", "CHECK P1 gain at never = 3",
                             "CHECK P1 mean = 3 within nothing", "CHECK P1 cutoff = 0", "CHECK ((((( = 3", "CHECK P1 mean = nan", "CHECK P1 mean = inf" }) { wrong.clear(); CHECK_MSG(goalChecks(bad, wrong).empty(), bad); }
    wrong.clear(); std::string many; for (int k = 0; k < 500; ++k) many += "CHECK P1 mean = 3\n"; CHECK(goalChecks(many, wrong).size() == kMostChecks);
    wrong.clear(); const std::vector<GoalCheck> wide = goalChecks("CHECK P1 mean = 3 within 90%", wrong); NEAR(wide.at(0).within, 0.3, 1e-12);   // not everything is good
    GoalCheck no = c[0]; const Schematic& s = drawing("rc-charge"); CHECK(!goalFits(no, s).empty()); no = c[2]; CHECK(goalFits(no, s).empty() && no.amps); no.probe = "I(R9)"; CHECK(!goalFits(no, s).empty()); no.probe = "V(nowhere)"; CHECK(!goalFits(no, s).empty());
}
TEST(ai_goal_standard_values) {
    NEAR(nearestStandard(7960, 12), 8200, 1e-6); NEAR(nearestStandard(7960, 24), 8200, 1e-6); NEAR(nearestStandard(5000, 24), 5100, 1e-6); NEAR(nearestStandard(5000, 12), 4700, 1e-6); NEAR(nearestStandard(9.7e-9, 12), 1e-8, 1e-14); NEAR(nearestStandard(4700, 12), 4700, 1e-6); NEAR(nearestStandard(1.02e6, 24), 1e6, 1e-3);
    double other = 0; (void)nearestStandard(7960, 12, &other); NEAR(other, 6800, 1e-6); NEAR(nearestStandard(0, 12), 0, 0); EQ(formatValue(nearestStandard(47.1e-9, 12)), "47n");
    NEAR(goalTimeBase(0.5), 0.5, 1e-12); NEAR(goalTimeBase(0.003), 0.005, 1e-12); NEAR(goalTimeBase(7e-4), 1e-3, 1e-12); NEAR(goalTimeBase(100), 1, 0); NEAR(goalTimeBase(0), 1e-7, 1e-13);
}
TEST(ai_goal_rc) {
    Schematic s = drawing("rc-charge"); const double fc = 1 / (2 * kPi * 1000 * 4.7e-6);
    near_(s, "P1 cutoff = 30", fc, 0.001); near_(s, "P1 gain at 338.6 = 1", 1 / std::sqrt(101.0), 0.002); near_(s, "P1 gaindb at 33.86 = -3", -3.0103, 0.002); near_(s, "P1 phase at 33.86 = -45", -45, 0.002); near_(s, "P1 bandwidth = 1", fc, 0.001);
    near_(s, "P1 frequency = 100", 100, 0.002); near_(s, "P1 mean = 5", 5, 0.005); near_(s, "P1 period = 10m", 0.01, 0.002); near_(s, "P1 duty = 50", 50, 0.02);
    CHECK(!one(s, "P1 highcut = 30").error.size() && !one(s, "P1 lowcut = 30").error.empty() && !one(s, "P1 peak = 30").error.empty());
    const GoalReading r = one(s, "P1 cutoff = 33.9 within 1%"); CHECK(r.reached && r.miss < 0.5); CHECK(!one(s, "P1 cutoff = 36 within 5%").reached);
    for (Part& p : s.parts) if (p.comp.id == "V1") p.comp.set("wave", 0);   // one step from 0 to 5 V: rise 2.197 RC, 2 % after 3.912 RC
    near_(s, "first P1 rise = 10m", 2.1972 * 4.7e-3, 0.02); near_(s, "P1 settle = 20m", 3.912 * 4.7e-3, 0.02); near_(s, "P1 mean = 5", 5, 0.001); CHECK(!one(s, "P1 frequency = 5").error.empty());
    put(s, "R1", "value", 1e6); CHECK(one(s, "P1 mean = 5 within 1%").reached);   // 4.7 s: far longer than a screen
}
TEST(ai_goal_rlc) {
    Schematic s = drawing("rlc-ringing"); const double f0 = 1 / (2 * kPi * std::sqrt(0.01 * 1e-6)), z = 0.05;   // Q 10
    near_(s, "P1 peak = 1.6k", f0 * std::sqrt(1 - 2 * z * z), 0.001); near_(s, "P1 peakgain = 20", 20 * std::log10(1 / (2 * z * std::sqrt(1 - z * z))), 0.002);
    near_(s, "first P1 overshoot < 10", 100 * std::exp(-kPi * z / std::sqrt(1 - z * z)), 0.02); near_(s, "first P1 frequency = 1.6k", f0 * std::sqrt(1 - z * z), 0.02); near_(s, "first P1 max < 12", 10 + 8.54, 0.01);
    CHECK(!one(s, "P1 frequency = 1.6k").reached);   // it dies away: no wave stays
}
TEST(ai_goal_amps) {
    Schematic s = drawing("inverting-amp"); near_(s, "P1 gain at 1k = 2", 2, 0.001); near_(s, "P1 gain = 6 dB", 6.0206, 0.002); near_(s, "P1 pkpk = 4", 4, 0.01); near_(s, "I(R1) pkpk = 200u", 2e-4, 0.01);
    put(s, "R2", "value", 5e5); const GoalReading r = one(s, "P1 gain at 1k = 50"); CHECK_MSG(std::abs(r.value - 50) < 0.1 && !r.reached && has(r.note, "clipped"), r.note);   // 1 V in: the output cannot follow
    const Schematic n = parts("part V1 V 0 0 1 amplitude=0.1 freq=1000 wave=1\npart U1 OpAmp 10 0 0\npart RF R 20 0 0 value=19000\npart RG R 30 0 0 value=1000\nground GND1 0 2 0\nlabel L1 0 -2 0 in\nlabel L2 7 1 0 in\nlabel L3 13 0 0 out\nlabel L4 7 -1 0 fb\nlabel L5 18 0 0 out\nlabel L6 22 0 0 fb\nlabel L7 28 0 0 fb\nground GND2 32 0 0\nprobe P1 13 0 0\n");
    near_(n, "P1 gain at 1k = 20", 1 + 19000.0 / 1000, 0.001); near_(n, "V(out) gain at 1k = 20", 20, 0.001); CHECK(one(n, "V(out) gain = 20 within 1%").reached);
    const Schematic& ce = drawing("ce-amp"); CHECK(!one(ce, "P1 lowcut = 10").error.empty() || one(ce, "P1 lowcut = 10").value > 0);
}
TEST(ai_goal_oscillators) {
    Schematic s = drawing("astable"); const double period = 0.69 * 2 * 47e3 * 100e-9; near_(s, "P1 frequency = 150", 1 / period, 0.1); near_(s, "P1 duty = 50", 50, 0.06);
    put(s, "C1", "value", 15.5e-6); put(s, "C2", "value", 15.5e-6); GoalRun run; const auto t0 = std::chrono::steady_clock::now(); const GoalReading r = one(s, "P1 frequency = 1", &run);
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    CHECK_MSG(std::abs(r.value - 1) < 0.1 && run.perDiv >= 0.2 && run.dt > 1e-6, std::to_string(r.value) + " " + r.error + " " + std::to_string(run.perDiv) + " in " + std::to_string(took));
    CHECK(std::abs(one(s, "P1 frequency = 150").value - 1) < 0.1);   // looked for at 150 Hz, found at 1 Hz
    CHECK(std::abs(one(drawing("astable"), "P1 frequency = 1").value * period - 1) < 0.1);   // and the other way round
}
TEST(ai_goal_supplies) {
    const Schematic& s = drawing("buck"); const GoalReading v = one(s, "P1 mean = 6"), i = one(s, "I(R1) mean = 0.6"); CHECK_MSG(v.error.empty() && v.value > 5 && v.value < 6.5 && std::abs(i.value - v.value / 10) < 0.01, std::to_string(v.value) + " " + std::to_string(i.value));
    near_(s, "V(0) pkpk < 1", 0, 0); GoalRun run; (void)one(drawing("schmitt"), "P2 rise < 1u", &run); CHECK(run.error.empty());
    Schematic none; std::vector<std::string> wrong; const std::vector<GoalCheck> c = goalChecks("CHECK P1 mean = 3", wrong); CHECK(!goalMeasure(none, c, nullptr).all());
    std::atomic<bool> stop{ true }; bool ended = false; try { (void)goalMeasure(s, c, &stop); } catch (const Cancelled&) { ended = true; } CHECK(ended);
}
