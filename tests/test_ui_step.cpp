// tests/test_ui_step.cpp - stepping a part's values the way a person does it: from the part's menu or the panel's Actions,
// one curve per value, the values changed, stopped again; the plot's range, the CSV and the figures of every run.
#include "../src/app/app.h"
#include "../src/app/overview.h"
#include "../src/app/viewer.h"
#include "../src/core/sch_analysis.h"
#include "check.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
using namespace ohm;
namespace {
struct Fake : Host {
    std::string shown;
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc&, const std::string& t) override { shown = t; }
    void hideEdit() override {}
};
struct Person {
    Fake h; App a{h};
    explicit Person(const char* example) { a.resize(1600, 1000); a.openExample(example); }
    void click(const Rc& r, MouseButton b = MouseButton::Left) {
        const float x = (r.x0 + r.x1) / 2, y = (r.y0 + r.y1) / 2;
        a.mouseMove(x, y, {}); a.mouseDown(b, x, y, {}); a.mouseUp(b, x, y, {});
    }
    bool button(Act act, const std::string& key) {
        for (const Button& b : a.layout().buttons) if (b.act == act && b.key == key) { click(b.r); return true; }
        return false;
    }
    bool menuRow(const std::string& label) {
        const MenuGeom g = menuGeom(a.ui);
        for (size_t i = 0; i < a.ui.menu.items.size() && i < g.rows.size(); ++i)
            if (a.ui.menu.items[i].label == label) { click(g.rows[i]); return true; }
        return false;
    }
    void rightClick(const char* id) {
        for (const Part& p : a.ed.doc().parts)
            if (p.comp.id == id) { const float x = a.ui.sx(p.pos.x), y = a.ui.sy(p.pos.y); click({ x, y, x, y }, MouseButton::Right); }
    }
    void settle() { for (int i = 0; i < 4; ++i) a.waitForJobs(), a.tick(0.01); }
    const SimRun* run() { return shownRun(a.ui, a.runs); }
    std::string field(const std::string& key) { for (const Field& f : a.ed.analysisFields(a.ui.analysis)) if (f.key == key) return f.text; return "-"; }
};
}  // namespace

TEST(step_from_a_part) {
    Person p("rc-charge");
    p.rightClick("R1");
    CHECK(p.menuRow("Step its value in an analysis"));
    p.settle();
    const SimRun* r = p.run();
    CHECK(r != nullptr && r->error.empty() && r->data.steps.size() == 5 && viewerShown(p.a.ui.view));
    if (r == nullptr || r->data.steps.size() != 5) return;
    CHECK(r->title.find("stepping R1") != std::string::npos && p.field("step") == "R1" && p.field("stepParam") == "Resistance");
    // the plot fits every run, not only the drawing's
    double lo = 0, hi = 0, most = -1e9;
    yRange(p.a.ui.view, r->data, 0, lo, hi);
    for (const Dataset& one : r->data.steps) for (const double v : one.find(p.a.ui.view.panes[0].signals[0])->re) most = std::max(most, v);
    CHECK(hi >= most);
    // other values, typed: it runs again by itself
    CHECK(p.button(Act::Field, "stepList"));
    p.a.editDone("1k 10k");
    p.settle();
    CHECK(p.run()->data.steps.size() == 2 && p.run()->data.steps[1].stepValue == 1e4);
    const std::string csv = viewerCsv(p.a.ui.view, p.run()->data);
    CHECK_MSG(csv.find(" R1=1000 (V),") != std::string::npos && csv.find(" R1=10000 (V)") != std::string::npos, csv.substr(0, 200));
    CHECK(p.a.ui.facts.stepped);
    CHECK(p.button(Act::Field, "stepParam"));   // opened and left as it is: the values stay
    p.a.editDone("Resistance");
    CHECK(p.field("stepList") == "1k 10k");
    // a computed trace is there for every run
    CHECK(p.button(Act::Math, "add") && p.menuRow("Math\xE2\x80\xA6"));
    p.a.editDone("V(P1)*2");
    for (const Dataset& one : p.run()->data.steps) CHECK(one.find("V(P1)*2") != nullptr);
    // a range starts from the list's ends
    CHECK(p.button(Act::Field, "stepValues") && p.menuRow("Even steps"));
    p.settle();
    CHECK(p.field("stepFrom") == "1k" && p.field("stepTo") == "10k" && p.field("stepRuns") == "2" && p.run()->error.empty());
    CHECK(p.button(Act::Page, "rep:once"));
    p.settle();
    CHECK(p.run()->data.steps.empty() && p.field("step").empty() && p.run()->error.empty());
}

TEST(step_from_the_panel) {   // Actions, then the card's offer of parts; a wrong name says so and changes nothing
    Person p("sallen-key");
    p.a.simulate(Analysis::Type::AC);
    p.settle();
    CHECK(!p.button(Act::Field, "step"));   // Once: no part to name
    CHECK(p.button(Act::Page, "rep:values|0") && p.menuRow("C2"));
    p.settle();
    CHECK(p.field("step") == "C2" && p.run()->error.empty() && p.run()->data.steps.size() == 5);
    CHECK(p.button(Act::Field, "step"));
    CHECK(p.a.ui.editKey == "step" && !p.a.ui.edit.examples.empty() && p.a.ui.edit.examples[0].text == "temp" && p.a.ui.edit.examples.size() > 3);
    p.a.editDone("nobody", true);
    CHECK(p.a.ui.editKey == "step" && p.a.ui.edit.error.find("nobody") != std::string::npos);
    p.a.editDone("C1");
    p.settle();
    const SimRun* r = p.run();
    CHECK(r != nullptr && r->error.empty() && r->data.steps.size() == 5);
    if (r == nullptr) return;
    CHECK(p.a.ui.view.panes.size() == 2);   // gain and phase as before
    bool corner = false;
    for (const auto& row : p.a.ui.facts.rows) corner = corner || (row.first[0] == ' ' && row.second.find("3 dB: ") != std::string::npos);
    CHECK(corner);
    CHECK(p.button(Act::Field, "stepParam") && !p.a.ui.edit.examples.empty());
    p.a.editCancelled();
    p.a.key('Z', { true, false, false }, false);   // one undo step
    CHECK(p.field("step") == "C2");
}

TEST(step_of_one_point_is_a_plot) {   // an operating point over the temperature
    Person p("ce-amp");
    p.a.simulate(Analysis::Type::OP);
    p.settle();
    CHECK(!viewerShown(p.a.ui.view));
    p.a.stepPart("temp");
    p.settle();
    const SimRun* r = p.run();
    CHECK(r != nullptr && r->error.empty() && r->data.x.size() == 5 && viewerShown(p.a.ui.view));
    p.a.ed.setAnalysisField(p.a.ui.analysis, "step", "", p.h.shown);
    p.a.tick(0.01);
    p.settle();
    CHECK(!viewerShown(p.a.ui.view) && p.run()->data.x.size() == 1);
}

TEST(step_spectrum_and_speed) {   // the spectrum of every run; the plot's range with many long runs is quick
    Person p("rc-charge");
    p.a.simulate(Analysis::Type::Tran);
    p.settle();
    p.a.stepPart("C1");
    p.settle();
    p.a.runSpectrum();
    p.settle();
    CHECK(p.run()->error.empty() && p.run()->data.steps.size() == 5 && p.run()->data.steps[4].find("V(P1)") != nullptr);
    CHECK(p.a.ui.facts.spectrum && p.a.ui.facts.stepped);
    Dataset d;   // 20 runs of 50,000 points
    d.x.resize(50000), d.signals = { { "V(P1)", "V", std::vector<double>(50000, 1.0), {} } };
    for (size_t k = 0; k < d.x.size(); ++k) d.x[k] = static_cast<double>(k), d.signals[0].re[k] = std::sin(static_cast<double>(k) * 0.01);
    const Dataset one = d;
    d.steps.assign(20, one);
    Viewer v;
    v.panes.resize(1), v.panes[0].signals = { "V(P1)" };
    double lo = 0, hi = 0, best = 1e9;
    for (int k = 0; k < 10; ++k) {
        const auto t = std::chrono::steady_clock::now();
        yRange(v, d, 0, lo, hi);
        best = std::min(best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count());
    }
    CHECK_MSG(best < 20, std::to_string(best) + " ms");
    std::printf("  a million points: %.2f ms\n", best);
}
