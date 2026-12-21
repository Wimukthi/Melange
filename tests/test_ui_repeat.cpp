// tests/test_ui_repeat.cpp - one list of analyses everywhere (analyses.h), and an analysis's Parts and Repeat it in the
// right panel; the same words on the live scope's page.
#include "../src/app/analyses.h"
#include "../src/app/app.h"
#include "../src/app/page.h"
#include "../src/core/sch_analysis.h"
#include "check.h"
#include <algorithm>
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
    explicit Person(const char* example) { a.resize(1500, 900); a.openExample(example); }
    void click(const Rc& r) {
        const float x = (r.x0 + r.x1) / 2, y = (r.y0 + r.y1) / 2;
        a.mouseMove(x, y, {}); a.mouseDown(MouseButton::Left, x, y, {}); a.mouseUp(MouseButton::Left, x, y, {});
    }
    const Button* find(Act act, const std::string& key) {
        static UiLayout l;
        l = a.layout();
        for (const Button& b : l.buttons) if (b.act == act && b.key == key) return &b;
        return nullptr;
    }
    bool press(Act act, const std::string& key) {
        const Button* b = find(act, key);
        if (b != nullptr) click(b->r);
        return b != nullptr;
    }
    const Button* chip(const std::string& text) {
        static UiLayout l;
        l = a.layout();
        for (const Button& b : l.buttons) if (b.act == Act::Page && b.label == text) return &b;
        return nullptr;
    }
    std::vector<std::string> menu() { std::vector<std::string> out; for (const MenuItem& m : a.ui.menu.items) if (!m.label.empty()) out.push_back(m.label); return out; }
    void settle() { for (int i = 0; i < 4; ++i) a.waitForJobs(), a.tick(0.01); }
    const Analysis& analysis() { return a.ed.doc().analyses[static_cast<size_t>(a.ui.analysis)]; }
};
}  // namespace

TEST(analyses_one_list) {   // + Analysis and Analyze open the same; with none yet the panel lists them, to click
    Person p("rc-charge");
    CHECK(p.press(Act::Math, "analyze"));
    const std::vector<std::string> bar = p.menu();
    p.a.key(App::kEscape, {}, false);
    CHECK(p.press(Act::Math, "addtab"));
    CHECK(p.menu() == bar && bar.size() == analysisChoices().size());   // nothing to run again yet
    for (size_t k = 0; k < bar.size() && k < analysisChoices().size(); ++k) EQ(bar[k], analysisChoices()[k].name);
    p.a.key(App::kEscape, {}, false);
    p.a.command(Act::TabResults);
    CHECK(p.a.ed.doc().analyses.empty() && p.press(Act::Page, "an:" + std::to_string(static_cast<int>(Analysis::Type::DC))));
    p.settle();
    CHECK(p.a.ed.doc().analyses.size() == 1 && p.analysis().type == Analysis::Type::DC && shownRun(p.a.ui, p.a.runs) != nullptr);
    CHECK(p.find(Act::Page, "an:spectrum") == nullptr);   // the list is gone: the result is there
}

TEST(repeat_in_the_panel) {
    Person p("sallen-key");
    p.a.simulate(Analysis::Type::AC);
    p.settle();
    CHECK(p.chip("Once") && p.chip("Once")->on && !p.chip("Values")->on && !p.chip("Real builds")->on);
    // Between the settings and the actions, over nothing else.
    const UiLayout l = p.a.layout();
    for (const Button& b : l.buttons)
        for (const Button& c : l.buttons)
            if (&b < &c && b.r.x0 >= l.props.x0 && c.r.x0 >= l.props.x0 && b.act != Act::PanelGrip && c.act != Act::PanelGrip && b.r.y0 > l.props.y0 && c.r.y0 > l.props.y0)
                CHECK_MSG(b.r.x1 <= c.r.x0 || c.r.x1 <= b.r.x0 || b.r.y1 <= c.r.y0 || c.r.y1 <= b.r.y0, b.label + b.key + " over " + c.label + c.key);
    // Values: the parts to choose from, the temperature first.
    CHECK(p.press(Act::Page, "rep:values|0") && p.a.ui.menu.open);
    const std::vector<std::string> m = p.menu();
    CHECK(m.size() > 5 && m[0] == "Temperature" && std::find(m.begin(), m.end(), "R1") != m.end() && std::find(m.begin(), m.end(), "P1") == m.end());
    p.a.key(App::kEscape, {}, false);
    CHECK(p.analysis().step.part.empty());         // nothing chosen: as it was
    p.a.stepPart("R1");
    p.settle();
    CHECK(p.chip("Values")->on && p.find(Act::Field, "step") && p.find(Act::Field, "stepList"));
    // Real builds: its own settings, without a part to name.
    CHECK(p.press(Act::Page, "rep:real"));
    p.settle();
    CHECK(spreads(p.analysis()) && p.chip("Real builds")->on && p.find(Act::Field, "tolBuilds") && !p.find(Act::Field, "step"));
    // Parts: ideal and real, as the toolbar's button.
    CHECK(p.chip("Ideal")->on && p.press(Act::Page, "rep:parts") && p.a.ed.real());
    p.settle();
    CHECK(p.chip("Real") && p.chip("Real")->on && shownRun(p.a.ui, p.a.runs)->error.empty());
    CHECK(p.press(Act::Page, "rep:once"));
    p.settle();
    CHECK(p.analysis().step.part.empty() && shownRun(p.a.ui, p.a.runs)->data.steps.empty());
}

TEST(repeat_parts_run_again) {   // a transient does not follow the circuit, but Ideal or Real chosen in its settings does run it
    Person p("rc-charge");
    p.a.simulate(Analysis::Type::Tran);
    p.settle();
    const auto highest = [&] {
        double v = 0;
        const Signal* s = shownRun(p.a.ui, p.a.runs)->data.find("V(P1)");
        if (s != nullptr) for (const double x : s->re) v = std::max(v, x);
        return v;
    };
    const double ideal = highest();
    const long long id = shownRun(p.a.ui, p.a.runs)->id;
    CHECK(p.press(Act::Page, "rep:parts"));
    p.settle();
    CHECK(p.a.ed.real() && shownRun(p.a.ui, p.a.runs)->id > id && highest() > 1 && highest() < ideal);   // the source's 50 ohms slow the charging
    // The live scope's page has the same two choices.
    p.a.command(Act::TabScope);
    CHECK(p.press(Act::Page, "page:open|ch:P1") || p.press(Act::XY, ""));
    CHECK(p.press(Act::XY, ""));
    CHECK(p.chip("Real") && p.chip("Real")->on && p.chip("Once") && p.chip("Once")->on);
    CHECK(p.press(Act::Page, "page:ghosts") && p.a.ed.doc().ghosts && p.chip("Real builds")->on);
}
