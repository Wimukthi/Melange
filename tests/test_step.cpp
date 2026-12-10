// tests/test_step.cpp - step.h and the .step / .temp lines: the points, the circuits, the runs on a pool and alone
// (the same results), measurements per run, a run that fails among good ones, cancel, and the reader's errors.
#include <cmath>
#include <numbers>
#include "check.h"
#include "../src/core/spice.h"

using namespace ohm;

namespace {

const char* kLowPass = "RC low-pass\nV1 in 0 DC 0 AC 1\nR1 in out {r}\nC1 out 0 {c}\n.param r=1k c=100n\n"
                       ".ac dec 50 10 1meg\n.meas ac fc WHEN vdb(out)=-3 FALL=1\n.step param r list 1k 2k 4k\n.end\n";

}  // namespace

TEST(step_points_and_circuits) {
    StepAxis a{ StepAxis::Kind::Part, "R1", "value", { 1, 2 } }, t{ StepAxis::Kind::Temp, "", "", { 0, 50, 100 } };
    const auto pts = stepPoints({ a, t });
    CHECK(pts.size() == 6 && pts[0] == (std::vector<double>{ 1, 0 }) && pts[1] == (std::vector<double>{ 1, 50 }) && pts[5] == (std::vector<double>{ 2, 100 }));
    CHECK(stepPoints({}).size() == 1 && stepPoints({}).front().empty());
    CHECK(a.label() == "R1.value" && t.label() == "temp");
    Circuit c;
    Component r;
    r.id = "R1";
    r.type = "R";
    r.nodes = { "a", "0" };
    c.components = { r };
    const Circuit s = stepCircuit(c, { a, t }, { 2, 50 });
    CHECK(s.components[0].get("value") == 2 && s.temp == 50 && c.components[0].get("value") != 2 && c.temp != 50);
    THROWS(stepCircuit(c, { StepAxis{ StepAxis::Kind::Part, "R9", "value", { 1 } } }, { 1 }));
    THROWS(stepCircuit(c, { StepAxis{ StepAxis::Kind::Part, "R1", "gain", { 1 } } }, { 1 }));
    THROWS(stepCircuit(c, { StepAxis{ StepAxis::Kind::Param, "", "r", { 1 } } }, { 1 }));
    THROWS(stepPoints({ a, a, a, a }));
    THROWS(stepPoints({ StepAxis{ StepAxis::Kind::Temp, "", "", {} } }));
    StepAxis big{ StepAxis::Kind::Temp, "", "", std::vector<double>(400, 1.0) };
    THROWS(stepPoints({ big, big }));
    CHECK(stepValues(Sweep{ Sweep::Scale::Decade, 1, 100, 1 }) == (std::vector<double>{ 1, 10, 100 }));
}

TEST(step_param_deck_on_a_pool) {   // -3 dB at 1 / (2 pi R C) for each R; the pool gives exactly the runs done alone
    const SpiceDeck d = readSpice(kLowPass);
    CHECK(d.steps.size() == 1 && d.steps[0].kind == StepAxis::Kind::Param && d.steps[0].values == (std::vector<double>{ 1e3, 2e3, 4e3 }));
    JobPool pool(3);
    std::atomic<double> progress{ 0 };
    const auto runs = runSteps(spiceStepper(kLowPass, "", d), d.steps, d.analyses[0], d.measures, &pool, { nullptr, &progress });
    const auto alone = runSteps(spiceStepper(kLowPass, "", d), d.steps, d.analyses[0], d.measures, nullptr);
    CHECK(runs.size() == 3 && progress == 1.0);
    for (size_t k = 0; k < 3; ++k) {
        CHECK(runs[k].error.empty() && runs[k].measures.size() == 1 && runs[k].measures[0].error.empty());
        const double f3 = std::sqrt(std::pow(10, 0.3) - 1) / (2 * std::numbers::pi * runs[k].at[0] * 100e-9);   // where the gain is -3 dB
        NEAR(runs[k].measures[0].value, f3, f3 * 2e-4);
        CHECK(runs[k].measures[0].value == alone[k].measures[0].value && runs[k].data.signals[0].re == alone[k].data.signals[0].re);
    }
    const std::string table = stepTable(d.steps, runs);
    CHECK(table.rfind("r,fc\n1000,", 0) == 0);
    CHECK(std::count(table.begin(), table.end(), '\n') == 4);
}

TEST(step_temperature_and_sources) {   // a diode at three temperatures: its forward voltage falls about 2 mV/K
    const std::string deck = "diode\nV1 a 0 DC 1\nR1 a d 1k\nD1 d 0 dm\n.model dm D(IS=1e-14)\n.op\n.temp 0 50 100\n"
                             ".step V1 1 3 1\n.end\n";
    const SpiceDeck d = readSpice(deck);
    CHECK(d.steps.size() == 2 && d.steps[0].kind == StepAxis::Kind::Temp && d.steps[1].part == "v1" && d.steps[1].values.size() == 3);
    JobPool pool(4);
    const auto runs = runSteps(spiceStepper(deck, "", d), d.steps, d.analyses[0], {}, &pool);
    CHECK(runs.size() == 9);
    for (const StepResult& r : runs) CHECK(r.error.empty());
    const double v0 = runs[1].data.find("V(d)")->re[0], v100 = runs[7].data.find("V(d)")->re[0];   // V1 = 2 V
    CHECK(runs[1].at == (std::vector<double>{ 0, 2 }) && runs[7].at == (std::vector<double>{ 100, 2 }));
    CHECK_MSG(v0 - v100 > 0.1 && v0 - v100 < 0.25, "the diode voltage fell by " + std::to_string(v0 - v100));
    CHECK(runs[2].data.find("V(d)")->re[0] > runs[0].data.find("V(d)")->re[0]);   // more current at V1 = 3 V
}

TEST(step_failures_and_cancel) {
    Circuit c;
    Component v, r;
    v.id = "V1";
    v.type = "V";
    v.nodes = { "a", "0" };
    r.id = "R1";
    r.type = "R";
    r.nodes = { "a", "0" };
    c.components = { v, r };
    Analysis op;
    const std::vector<StepAxis> axes{ { StepAxis::Kind::Part, "R1", "value", { 1, -1, 2 } } };   // -1 ohm is refused
    JobPool pool(2);
    const auto runs = runSteps([&](const std::vector<double>& at) { return stepCircuit(c, axes, at); }, axes, op, {}, &pool);
    CHECK(runs.size() == 3 && runs[0].error.empty() && !runs[1].error.empty() && runs[2].error.empty() && runs[1].data.x.empty());
    std::atomic<bool> cancel{ true };
    THROWS(runSteps([&](const std::vector<double>& at) { return stepCircuit(c, axes, at); }, axes, op, {}, &pool, { &cancel, nullptr }));
    THROWS(runSteps([&](const std::vector<double>& at) { return stepCircuit(c, axes, at); }, axes, op, {}, nullptr, { &cancel, nullptr }));
}

TEST(step_reader_errors) {
    for (const char* line : { ".step", ".step param", ".step param r", ".step param r 1 2", ".step param r 1 2 0", ".step param r 2 1 1",
                              ".step param q 1 2 1", ".step r1 1 2 1", ".step v9 1 2 1", ".step dec param r 1 100 0", ".step dec param r 0 100 5",
                              ".step oct param r list 1 2", ".step param r list", ".step param r list x",
                              ".step temp 1 2 1\n.step temp 1 2 1\n.step temp 1 2 1\n.step temp 1 2 1" })
        THROWS(readSpice(std::string("t\nV1 a 0 DC 1\nR1 a 0 {r}\n.param r=1k\n.op\n") + line + "\n.end\n"));
    const SpiceDeck ok = readSpice("t\nV1 a 0 DC 1\nR1 a 0 {r}\n.param r=1k\n.op\n.step oct param r 1k 4k 2\n.end\n");
    CHECK(ok.steps.size() == 1 && ok.steps[0].values.size() == 5);
    CHECK(readSpice("t\nV1 a 0 DC 1\nR1 a 0 {r}\n.param r=1k\n.op\n.end\n", "", { { "r", 5e3 } }).circuit.components[1].get("value") == 5e3);
    CHECK(readSpice("t\nV1 a 0 DC 1\nR1 a 0 {2*r}\n.param r=1k\n.op\n.end\n", "", { { "r", 5e3 } }).circuit.components[1].get("value") == 1e4);
}
