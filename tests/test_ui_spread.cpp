// tests/test_ui_spread.cpp - Monte Carlo and the worst case as a person uses them: from the panel or the Analyze menu, the
// band and the figures, a histogram and how many builds lie between two limits, other settings, the table, back to one run.
#include "../src/app/app.h"
#include "../src/app/overview.h"
#include "../src/app/viewer_spread.h"
#include "../src/core/sch_analysis.h"
#include "check.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
using namespace ohm;
namespace {
struct Fake : Host {
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc&, const std::string&) override {}
    void hideEdit() override {}
};
struct Person {
    Fake h; App a{h};
    explicit Person(const char* example) { a.resize(1600, 1000); a.openExample(example); }
    void click(const Rc& r) {
        const float x = (r.x0 + r.x1) / 2, y = (r.y0 + r.y1) / 2;
        a.mouseMove(x, y, {}); a.mouseDown(MouseButton::Left, x, y, {}); a.mouseUp(MouseButton::Left, x, y, {});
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
    void settle() { for (int i = 0; i < 4; ++i) a.waitForJobs(), a.tick(0.01); }
    const SimRun* run() { return shownRun(a.ui, a.runs); }
    std::string field(const std::string& key) { for (const Field& f : a.ed.analysisFields(a.ui.analysis)) if (f.key == key) return f.text; return "-"; }
    bool fact(const std::string& key) { for (const auto& r : a.ui.facts.rows) if (r.first.find(key) != std::string::npos) return true; return false; }
};
}  // namespace

TEST(spread_from_the_panel) {
    Person p("sallen-key");
    p.a.simulate(Analysis::Type::AC);
    p.settle();
    CHECK(p.button(Act::Page, "rep:real"));
    p.settle();
    const SimRun* r = p.run();
    CHECK(r != nullptr && r->error.empty() && r->data.steps.size() == 100 && viewerShown(p.a.ui.view) && p.a.ui.view.panes.size() == 2);
    if (r == nullptr || !isSpread(r->data)) return;
    const std::string sig = p.a.ui.view.panes[0].signals[0];
    const SpreadBand* b = bandOf(r->data, sig, YPart::Db);
    CHECK(b != nullptr && b->lo90.re.size() == r->data.x.size());
    if (b == nullptr) return;
    double lo = 0, hi = 0;
    yRange(p.a.ui.view, r->data, 0, lo, hi);
    const Signal* own = r->data.find(sig);
    for (size_t k = 0; k < r->data.x.size(); ++k) {   // the drawn curve inside the band, the band inside the plot
        const double y = traceValue(*own, k, YPart::Db);
        CHECK(b->lo.re[k] <= b->lo90.re[k] && b->lo90.re[k] <= b->hi90.re[k] && b->hi90.re[k] <= b->hi.re[k] && b->lo.re[k] <= y && y <= b->hi.re[k] && b->hi.re[k] <= hi);
        const SpreadBand* ph = bandOf(r->data, sig, YPart::Phase);
        CHECK(ph->hi.re[k] - ph->lo.re[k] < 180);   // a phase near 180 does not wrap across the plot
    }
    CHECK(p.fact("3 dB, upper"));
    CHECK(viewerCsv(p.a.ui.view, r->data).find("Build=100") != std::string::npos);

    // the histogram of the corner, and how many are within limits
    CHECK(p.button(Act::Overview, "do:hist"));
    CHECK(p.a.ui.menu.open && p.menuRow("P1 \xE2\x88\x92" "3 dB, upper"));
    p.settle();
    r = p.run();
    CHECK(r != nullptr && r->data.samples.size() == 100 && viewerShown(p.a.ui.view) && p.a.ui.facts.histogram);
    if (r == nullptr || r->data.samples.empty()) return;
    double bars = 0;
    for (size_t k = 1; k + 1 < r->data.x.size(); k += 2) bars += r->data.signals[0].re[k];
    CHECK(bars == 100);
    CHECK(p.button(Act::Overview, "do:hist"));   // another figure, from the histogram
    CHECK(p.menuRow("P1 highest gain"));
    p.settle();
    CHECK(p.run()->data.xUnit == "dB");
    CHECK(p.button(Act::Overview, "do:run"));
    p.settle();
    CHECK(isSpread(p.run()->data));

    // other builds, then the worst case, then one run again
    const double before = p.run()->data.steps[0].find(sig)->re[5];
    CHECK(p.button(Act::Overview, "do:reseed"));
    p.settle();
    CHECK(p.run()->data.steps[0].find(sig)->re[5] != before);
    const auto pick = [&](size_t k) { if (p.button(Act::Field, "tolPick") && p.a.ui.menu.items.size() == 3) p.click(menuGeom(p.a.ui).rows[k]); };
    pick(1);
    CHECK(p.field("tolPick") == "Bell curve" && p.field("tolL") == "-");   // no inductor here
    pick(2);
    p.settle();
    CHECK(p.run()->data.spread == Dataset::Spread::Corners && p.field("tolBuilds") == "-" && p.run()->error.empty());
    CHECK(p.button(Act::Field, "tolC"));
    p.a.editDone("5 %");
    p.settle();
    CHECK(p.field("tolC") == "5" && p.run()->error.empty());
    p.a.ed.stepAnalysisField(p.a.ui.analysis, "tolC", 1);
    CHECK(p.field("tolC") == "10");
    p.a.ed.stepAnalysisField(p.a.ui.analysis, "tolC", -2);
    CHECK(p.field("tolC") == "2");
    CHECK(p.button(Act::Field, "tolOwn"));
    p.a.editDone("R99 5", true);
    CHECK(p.a.ui.edit.error.find("R99") != std::string::npos);
    p.a.editCancelled();
    p.a.ed.setReal(true);   // the kinds' own tolerances
    CHECK(p.field("tolC") == "-" && p.field("tolOwn") != "-");
    p.settle();
    CHECK_MSG(p.run()->error.empty() && isSpread(p.run()->data), p.run()->title + " running " + std::to_string(p.run()->running) + " cancelled " + std::to_string(p.run()->cancelled) + " live " + std::to_string(p.run()->live) + " n " + std::to_string(p.run()->data.steps.size()) + " runs " + std::to_string(p.a.runs.size()));
    CHECK(p.button(Act::Page, "rep:once"));
    p.settle();
    CHECK(p.run()->data.steps.empty() && p.field("step").empty());
}

TEST(spread_table_and_menu) {   // an operating point: a table of ranges
    Person p("ce-amp");
    p.a.simulate(Analysis::Type::OP);
    p.settle();
    CHECK(p.button(Act::Page, "rep:real"));
    p.settle();
    const SimRun* r = p.run();
    CHECK(r != nullptr && r->error.empty() && isSpread(r->data) && !viewerShown(p.a.ui.view));
    if (r == nullptr) return;
    const std::vector<SpreadFigure>& f = figuresOf(r->data, "V(P1)");
    CHECK(f.size() == 1 && f[0].lo <= f[0].mean && f[0].mean <= f[0].hi && f[0].values.size() == 100);
    CHECK(p.button(Act::Overview, "do:hist"));
    CHECK(p.menuRow("P1 value"));
    p.settle();
    CHECK(viewerShown(p.a.ui.view) && p.run()->data.samples.size() == 100);
}

TEST(spread_histogram_steps) {
    SpreadFigure f{ "V(P1)", "highest", "V", 5, { 4.9, 5.0, 5.0, 5.1, 5.3 } };
    const Dataset d = histogramOf(f);
    double n = 0;
    for (size_t k = 1; k + 1 < d.x.size(); k += 2) {
        double in = 0;
        for (const double v : f.values) in += v >= d.x[k] - 1e-9 && v < d.x[k + 1] - 1e-9 ? 1 : 0;
        CHECK(in == d.signals[0].re[k]);
        n += in;
    }
    CHECK(n == 5);
    f.values.assign(50, 3.0);   // no spread at all: one bar
    const Dataset one = histogramOf(f);
    CHECK(*std::max_element(one.signals[0].re.begin(), one.signals[0].re.end()) == 50);
}

TEST(spread_is_quick_to_show) {   // 1000 builds of 1000 points: the range of the plot, every frame
    Dataset d;
    d.x.resize(1000), d.xUnit = "s", d.signals = { { "V(P1)", "V", std::vector<double>(1000), {} } };
    for (size_t k = 0; k < 1000; ++k) d.x[k] = static_cast<double>(k), d.signals[0].re[k] = std::sin(static_cast<double>(k) * 0.01);
    const Dataset one = d;
    d.steps.assign(1000, one);
    d.spread = Dataset::Spread::Random;
    Viewer v;
    v.panes.resize(1), v.panes[0].signals = { "V(P1)" };
    double lo = 0, hi = 0;
    const auto t0 = std::chrono::steady_clock::now();
    yRange(v, d, 0, lo, hi);
    const auto t1 = std::chrono::steady_clock::now();
    yRange(v, d, 0, lo, hi);
    const auto t2 = std::chrono::steady_clock::now();
    const double first = std::chrono::duration<double, std::milli>(t1 - t0).count(), again = std::chrono::duration<double, std::milli>(t2 - t1).count();
    CHECK_MSG(again < 2 && first < 300, std::to_string(first) + " ms, then " + std::to_string(again) + " ms");
    std::printf("  a million values: %.1f ms once, then %.3f ms\n", first, again);
}

TEST(spread_names_a_part_that_is_gone) {
    for (const bool real : { false, true }) {
        Person p("sallen-key");
        p.a.simulate(Analysis::Type::AC);
        p.a.stepPart("tolerance");
        p.settle();
        std::string error;
        CHECK(p.a.ed.setAnalysisField(p.a.ui.analysis, "tolOwn", "R3 5", error));
        for (size_t i = 0; i < p.a.ed.doc().parts.size(); ++i)
            if (p.a.ed.doc().parts[i].comp.id == "R3") { p.a.ed.selectPart(static_cast<int>(i)); break; }
        p.a.ed.deleteSelection();
        p.a.ed.setReal(real);
        p.settle();
        p.a.command(Act::RunAnalysis);
        p.settle();
        CHECK_MSG(p.run() != nullptr && p.run()->error.find("R3") != std::string::npos, p.run()->title + " [" + p.run()->error + "] " + std::to_string(p.run()->data.steps.size()));
    }
}
