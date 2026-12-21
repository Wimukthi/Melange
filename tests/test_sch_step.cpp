// tests/test_sch_step.cpp - an analysis stepped over a part's values or the temperature: against the formulas of RC and
// divider circuits, the settings in the file, what fails, and the values asked for.
#include <cmath>
#include "check.h"
#include "../src/core/sch_analysis.h"
#include "../src/core/sch_file.h"

using namespace ohm;

namespace {

Part part(const char* type, const char* id, Pt at, int rot = 0) {
    Part p;
    p.type = Part::Type::Component;
    p.comp.type = type;
    p.comp.id = id;
    p.pos = at;
    p.rot = rot;
    return p;
}

/// V1 (sine, 1 V) through R1 to C1 (or another part) and ground; the probe P1 sits between.
Schematic divider(const char* type, double r, double other, const char* id) {
    Schematic s;
    s.parts = { part("V", "V1", { 0, 0 }), part("R", "R1", { 10, 0 }), part(type, id, { 20, 0 }) };
    s.parts[0].comp.set("wave", 1).set("amplitude", 1).set("freq", 1000).set("offset", 6);
    s.parts[1].comp.set("value", r);
    s.parts[2].comp.set("value", other);
    const auto label = [&](const char* name, Pt at) {
        Part p;
        p.type = Part::Type::Label;
        p.comp.id = std::string("N") + std::to_string(s.parts.size());
        p.comp.expr = name;
        p.pos = at;
        s.parts.push_back(p);
    };
    const char* nets[3][2] = { { "in", "0" }, { "in", "out" }, { "out", "0" } };
    for (size_t k = 0; k < 3; ++k) {
        const std::vector<Pt> pins = pinPositions(s.parts[k]);
        label(nets[k][0], pins[0]);
        label(nets[k][1], pins[1]);
    }
    Part p;
    p.type = Part::Type::Probe;
    p.comp.id = "P1";
    p.pos = pinPositions(s.parts[2])[0];
    s.parts.push_back(p);
    return s;
}

}  // namespace

TEST(step_ac_is_one_curve_per_value) {   // |H| = 1 / sqrt(1 + (2 pi f R C)^2) for every C
    const Schematic s = divider("C", 1000, 100e-9, "C1");
    Analysis a = defaultAnalysis(Analysis::Type::AC, s);
    setStepPart(a, buildNetlist(s).circuit, "c1");
    EQ(a.step.part, "C1");
    EQ(a.step.list, "25n 50n 100n 200n 400n");
    const Dataset d = runSchematic(s, a);
    EQ(d.stepName, "C1");
    EQ(d.stepUnit, "F");
    CHECK(d.steps.size() == 5);
    for (const Dataset& one : d.steps) {
        const Signal* v = one.find("V(P1)");
        CHECK(v != nullptr && one.stepError.empty() && one.x == d.x);
        if (v == nullptr) return;
        for (size_t k = 0; k < one.x.size(); k += 7)
            NEAR(std::hypot(v->re[k], v->im[k]), 1 / std::hypot(1.0, 2 * 3.14159265358979 * one.x[k] * 1000 * one.stepValue), 1e-6);
    }
    NEAR(d.steps[1].stepValue, 50e-9, 1e-18);
    CHECK(d.find("V(P1)")->re == d.steps[2].find("V(P1)")->re);   // the whole is the run nearest the drawing: 100 nF
}

TEST(step_transient_and_order) {   // the order asked for, and the same numbers as separate runs
    Schematic s = divider("C", 1000, 100e-9, "C1");
    Analysis a = defaultAnalysis(Analysis::Type::Tran, s);
    a.tstop = 2e-3, a.tstep = 1e-5;
    a.step.part = "R1", a.step.list = "4k7, 1k; 2.2k 1k";
    const Dataset d = runSchematic(s, a);
    CHECK(d.steps.size() == 3 && d.steps[0].stepValue == 4700 && d.steps[1].stepValue == 1000 && d.steps[2].stepValue == 2200);
    if (d.steps.size() != 3) return;
    for (const Dataset& one : d.steps) {
        a.step = {};
        s.parts[1].comp.set("value", one.stepValue);
        const Dataset alone = runSchematic(s, a);
        CHECK(alone.find("V(P1)")->re == one.find("V(P1)")->re);
    }
}

TEST(step_operating_point_is_a_curve) {   // a divider from 6 V: out = 6 R2 / (R1 + R2), over R2
    const Schematic s = divider("R", 1000, 1000, "R2");
    Analysis a = defaultAnalysis(Analysis::Type::OP, s);
    a.step.part = "R2", a.step.param = "resistance", a.step.values = StepOver::Values::Ratio;
    a.step.from = 10000, a.step.to = 100, a.step.runs = 5;
    const Dataset d = runSchematic(s, a);
    const Signal* v = d.find("V(P1)");
    CHECK(d.steps.empty() && d.x.size() == 5 && v != nullptr && d.xName == "R2" && d.xUnit == "Ohm");
    if (v == nullptr) return;
    for (size_t k = 0; k < d.x.size(); ++k) {
        NEAR(d.x[k], 100 * std::pow(10, 0.5 * static_cast<double>(k)), 1e-6 * d.x[k]);
        NEAR(v->re[k], 6 * d.x[k] / (1000 + d.x[k]), 1e-6);
    }
    a.type = Analysis::Type::TF, a.source = "V1", a.output = "P1";
    const Dataset t = runSchematic(s, a);
    const Signal* g = t.find("transfer_function");
    const Signal* z = t.find("output_impedance");
    CHECK(g != nullptr && z != nullptr && t.x.size() == 5);
    if (g == nullptr || z == nullptr) return;
    NEAR(g->re[2], 0.5, 1e-9);
    NEAR(z->re[2], 500, 1e-3);
    EQ(z->unit, "Ohm");
}

TEST(step_temperature) {   // a diode's voltage falls by about 2 mV a degree
    const Schematic s = [] {
        Schematic q = divider("R", 1000, 1000, "R2");
        q.parts[2].comp = Component{};
        q.parts[2].comp.type = "D", q.parts[2].comp.id = "D1";
        return q;
    }();
    Analysis a = defaultAnalysis(Analysis::Type::OP, s);
    setStepPart(a, buildNetlist(s).circuit, "TEMP");
    const Dataset d = runSchematic(s, a);
    const Signal* v = d.find("V(P1)");
    CHECK(v != nullptr && d.x.size() == 5 && d.x.back() == 100 && d.xName == "Temperature");
    if (v == nullptr) return;
    const double slope = (v->re[4] - v->re[0]) / 100;
    CHECK_MSG(slope < -1e-3 && slope > -3e-3, std::to_string(slope));
}

TEST(step_what_fails) {   // one value that cannot work leaves the others; none that works is an error
    const Schematic s = divider("C", 1000, 100e-9, "C1");
    Analysis a = defaultAnalysis(Analysis::Type::AC, s);
    a.step.part = "R1", a.step.list = "1k -5 2k";
    const Dataset d = runSchematic(s, a);
    CHECK(d.steps.size() == 3 && !d.steps[1].stepError.empty() && d.steps[1].signals.empty() && d.steps[2].stepError.empty());
    a.step.list = "-1 -2";
    THROWS(runSchematic(s, a));
    for (const char* bad : { "", "1k x", "  ,;" }) {
        a.step.list = bad;
        THROWS(runSchematic(s, a));
    }
    a.step.list = "1k";
    a.step.param = "colour";
    THROWS(runSchematic(s, a));
    a.step.param.clear(), a.step.part = "R9";
    THROWS(runSchematic(s, a));
    a.step.part = "R1", a.step.values = StepOver::Values::Ratio, a.step.from = 0, a.step.to = 10;
    THROWS(checkAnalysis(a));
    a.step.values = StepOver::Values::Even;
    checkAnalysis(a);
    CHECK(stepOverValues(a.step).size() == 5);
    a.step.runs = 201;
    THROWS(checkAnalysis(a));
    std::atomic<bool> stop{ true };
    a.step.runs = 5;
    THROWS(runSchematic(s, a, { &stop, nullptr }));
}

TEST(step_in_the_file) {   // written only when there is one, and read back the same
    Schematic s = divider("C", 1000, 100e-9, "C1");
    s.analyses = { defaultAnalysis(Analysis::Type::AC, s), defaultAnalysis(Analysis::Type::Tran, s) };
    CHECK(saveSchematic(s).find(" step=") == std::string::npos);
    s.analyses[0].step.part = "V1", s.analyses[0].step.param = "Amplitude", s.analyses[0].step.list = "1 2 3";
    s.analyses[1].step.part = "C1", s.analyses[1].step.values = StepOver::Values::Even, s.analyses[1].step.from = 1e-9, s.analyses[1].step.to = 3e-9;
    const std::string text = saveSchematic(s);
    const Schematic back = loadSchematic(text);
    EQ(saveSchematic(back), text);
    EQ(back.analyses[0].step.list, "1 2 3");
    CHECK(back.analyses[1].step.values == StepOver::Values::Even && back.analyses[1].step.to == 3e-9 && back.analyses[1].step.runs == 5);
    EQ(analysisSummary(back.analyses[0]).substr(analysisSummary(back.analyses[0]).find(", ")), ", stepping V1 Amplitude");
}

TEST(step_percent_as_shown) {   // a duty cycle is typed in percent, as in its box
    Schematic s = divider("R", 1000, 1000, "R2");
    s.parts[0].comp.set("wave", 2).set("duty", 0.5);
    const Circuit c = buildNetlist(s).circuit;
    Analysis a;
    a.step.part = "V1", a.step.param = "duty", a.step.list = "25 75";
    const StepPlan p = stepPlan(c, a);
    CHECK(p.param == "duty" && p.now == 50 && p.display == 100 && p.values.size() == 2);
    CHECK(stepParams(c.components[0]).front()->name == "amplitude");
}
