// tests/test_probe.cpp - probing the schematic for the Results tab's viewer and computed traces: the arithmetic on
// made-up data, then a person's clicks on nets and parts, a drag between two nets, and a typed expression.
#include <algorithm>
#include <cmath>
#include "../src/app/app.h"
#include "../src/app/viewer.h"
#include "../src/app/overview.h"
#include "../src/core/sch_analysis.h"
#include "check.h"
using namespace ohm;
namespace {
struct Fake : Host {
    bool editing = false;
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc& r, const std::string&) override { editing = true; at = r; }
    Rc at; std::string typed; bool all = false;
    void typeEdit(const std::string& s, bool a) override { typed = s; all = a; }
    void hideEdit() override { editing = false; }
};
struct Person {
    Fake h; App a{h};
    Person() { a.resize(1600, 1000); }
    const Button* find(Act act) { static UiLayout l; l = a.layout(); for (auto& b : l.buttons) if (b.act == act) return &b; return nullptr; }
    bool press(Act act) { const Button* b = find(act); if (b == nullptr) return false; click((b->r.x0 + b->r.x1) / 2, (b->r.y0 + b->r.y1) / 2); return true; }
    void click(float x, float y) { a.mouseMove(x, y, {}); a.mouseDown(MouseButton::Left, x, y, {}); a.mouseUp(MouseButton::Left, x, y, {}); }
    void drag(float x0, float y0, float x1, float y1) { a.mouseMove(x0, y0, {}); a.mouseDown(MouseButton::Left, x0, y0, {}); a.mouseMove((x0 + x1) / 2, (y0 + y1) / 2, {}); a.mouseMove(x1, y1, {}); a.mouseUp(MouseButton::Left, x1, y1, {}); }
    bool add(const std::string& label) {   // + Add under the plot, then the item
        for (const Button& b : a.layout().buttons)
            if (b.act == Act::Math && b.key == "add") {
                click((b.r.x0 + b.r.x1) / 2, (b.r.y0 + b.r.y1) / 2);
                const MenuGeom g = menuGeom(a.ui);
                for (size_t i = 0; i < g.rows.size(); ++i)
                    if (a.ui.menu.items[i].label == label) { click(g.rows[i].x0 + 9, (g.rows[i].y0 + g.rows[i].y1) / 2); return true; }
                return false;
            }
        return false;
    }
    const Part* part(const std::string& id) { for (const Part& p : a.ed.doc().parts) if (p.comp.id == id) return &p; return nullptr; }
    Pt pin(const std::string& id, int k) { return pinPositions(*part(id))[static_cast<size_t>(k)]; }
    void clickAt(Pt g) { click(a.ui.sx(g.x), a.ui.sy(g.y)); }
    const std::vector<std::string>& pane() { return a.ui.view.panes[static_cast<size_t>(a.ui.view.active)].signals; }
    const Dataset& data() { return shownRun(a.ui, a.runs)->data; }
};
bool has(const std::vector<std::string>& v, const std::string& s) { for (const auto& x : v) if (x == s) return true; return false; }
}  // namespace

TEST(viewer_math_traces) {
    Dataset d; d.x = { 0, 1, 2 };
    d.signals = { { "V(a)", "V", { 1, 2, 3 }, {} }, { "V(b)", "V", { 0.5, 0.5, 1 }, {} }, { "I(R1)", "A", { 1e-3, 2e-3, 3e-3 }, {} } };
    addMath(d, { "V(a,b)", "V(a)", "V(b)", "", YPart::Value });
    const Signal* s = d.find("V(a,b)");
    CHECK(s != nullptr && s->unit == "V" && s->re == std::vector<double>({ 0.5, 1.5, 2 }) && s->im.empty());
    addMath(d, { "p", "", "", "v(A)*i(r1) + time", YPart::Value });   // any case; time reads x
    s = d.find("p");
    CHECK(s != nullptr); if (s != nullptr) { NEAR(s->re[2], 3 * 3e-3 + 2, 1e-12); CHECK(s->unit.empty()); }
    THROWS(addMath(d, { "q", "", "", "v(nope)", YPart::Value }));
    THROWS(addMath(d, { "r", "", "", "v(a) +* 2", YPart::Value }));
    CHECK(d.find("q") == nullptr && d.find("r") == nullptr);
    Dataset c; c.x = { 10, 100 };   // AC: a difference is complex, an expression reads the part
    c.signals = { { "V(x)", "V", { 1, 0 }, { 0, 1 } }, { "V(y)", "V", { 0, 0 }, { 1, 0 } } };
    addMath(c, { "V(x,y)", "V(x)", "V(y)", "", YPart::Value });
    s = c.find("V(x,y)"); CHECK(s != nullptr && s->im.size() == 2); if (s != nullptr) { NEAR(s->im[0], -1, 0); NEAR(s->im[1], 1, 0); }
    addMath(c, { "ph", "", "", "v(x)-v(y)", YPart::Phase }); s = c.find("ph");
    CHECK(s != nullptr && s->im.empty()); if (s != nullptr) NEAR(s->re[1], 90, 1e-9);
    Netlist net; net.probes["P1"] = "n3";
    Dataset e; e.signals = { { "V(P1)", "V", {}, {} }, { "V(n4)", "V", {}, {} }, { "I(Q1.c)", "A", {}, {} } };
    EQ(voltageSignal(e, net, "n3"), "V(P1)"); EQ(voltageSignal(e, net, "N4"), "V(n4)"); EQ(voltageSignal(e, net, "n9"), "");
    EQ(currentSignal(e, "q1"), "I(Q1.c)"); EQ(currentSignal(e, "Q"), "");
}

TEST(ui_probe_clicks) {
    Person p; p.a.openExample("rc-charge"); p.a.simulate(Analysis::Type::Tran); p.a.waitForJobs();
    CHECK(p.add("Pick it in the circuit") && p.a.ui.view.probing);
    const size_t parts = p.a.ed.doc().parts.size();
    const Part* r1 = p.part("R1");
    p.clickAt(r1->pos);   // the body of R1: its current
    CHECK(has(p.pane(), "I(R1)") && p.a.ed.selectedParts().empty());
    p.clickAt(p.pin("R1", 0));   // one end of R1: its node's voltage
    const std::string v0 = p.pane().back();
    CHECK(v0.rfind("V(", 0) == 0 && v0 != "V(P1)" && p.a.ed.doc().parts.size() == parts);
    // a drag from one end of R1 to the other: the voltage across it, which is R1 times its current
    const Pt a = p.pin("R1", 0), b = p.pin("R1", 1);
    p.drag(p.a.ui.sx(a.x), p.a.ui.sy(a.y), p.a.ui.sx(b.x), p.a.ui.sy(b.y));
    const std::string diff = p.pane().back();
    CHECK(diff.find(',') != std::string::npos && p.a.ui.view.maths.size() == 1);
    const Signal* d = p.data().find(diff); const Signal* i = p.data().find("I(R1)");
    CHECK(d != nullptr && i != nullptr);
    if (d != nullptr && i != nullptr) { const size_t k = d->re.size() / 3; NEAR(std::abs(d->re[k]), std::abs(i->re[k]) * 1000, std::abs(d->re[k]) * 1e-6 + 1e-9); }
    // a run again keeps the computed trace; Escape ends probing and clicks select again
    p.a.command(Act::RunAnalysis); p.a.waitForJobs();
    CHECK(has(p.pane(), diff) && p.data().find(diff) != nullptr);
    p.a.key(App::kEscape, {}, false); CHECK(!p.a.ui.view.probing);
    p.clickAt(r1->pos); CHECK(p.a.ed.selectedParts().size() == 1);
}

TEST(ui_math_card) {       // the box explains itself: examples and signals to click, an error in place
    Person p; p.a.openExample("rc-charge"); p.a.simulate(Analysis::Type::Tran); p.a.waitForJobs();
    CHECK(p.add("Math\xE2\x80\xA6"));
    EditCardGeom g = editCardGeom(p.a.ui);
    CHECK(!g.rows.empty() && !g.chips.empty() && g.card.has(p.h.at.x0, p.h.at.y0) && g.card.has(p.h.at.x1, p.h.at.y1) && p.h.at.w() > 300);
    CHECK(g.card.x0 >= 0 && g.card.y0 >= 0 && g.card.x1 <= 1600 && g.card.y1 <= 1000);
    const auto at = [&](const Rc& r) { p.a.mouseDown(MouseButton::Left, r.x0 + 4, r.y0 + 4, {}); p.a.mouseUp(MouseButton::Left, r.x0 + 4, r.y0 + 4, {}); };
    const std::vector<EditHelp::Example> examples = p.a.ui.edit.examples;
    at(g.rows[0]); CHECK(p.h.typed == examples[0].text && p.h.all && p.h.editing && p.a.ui.editPart == kMathEdit);
    at(g.chips[0]); CHECK(p.h.typed == p.a.ui.edit.names[0] && !p.h.all);
    p.a.editDone("v(nothing)", true); CHECK(p.h.editing && p.a.ui.editPart == kMathEdit && !p.a.ui.edit.error.empty());   // Enter: stays open
    g = editCardGeom(p.a.ui); at(g.cancel); CHECK(!p.h.editing && p.a.ui.editPart < 0);
    for (const auto& e : examples) {   // every example works
        CHECK(p.add("Math\xE2\x80\xA6")); p.a.editDone(e.text, true); CHECK_MSG(!p.h.editing, e.text); p.a.editCancelled();
    }
}

TEST(ui_math_typed) {
    Person p; p.a.openExample("rc-charge"); p.a.simulate(Analysis::Type::Tran); p.a.waitForJobs();
    CHECK(p.add("Math\xE2\x80\xA6") && p.h.editing && p.a.ui.editPart == kMathEdit);
    p.a.editDone(" 2*v(p1) ");
    const Signal* s = p.data().find("2*v(p1)"); const Signal* v = p.data().find("V(P1)");
    CHECK(s != nullptr && v != nullptr && has(p.pane(), "2*v(p1)") && !p.h.editing);
    if (s != nullptr && v != nullptr) NEAR(s->re.back(), 2 * v->re.back(), 1e-12);
    CHECK(p.add("Math\xE2\x80\xA6")); p.a.editDone("v(nothing)");
    CHECK(p.a.ui.messageIsError && p.a.ui.view.maths.size() == 1);
    // A trace's name by itself, as on the live scope, and its unit; what the scope works out is offered.
    CHECK(p.add("Math\xE2\x80\xA6")); p.a.editDone("P1 * 3");
    const Signal* t = p.data().find("P1 * 3"); v = p.data().find("V(P1)");
    CHECK(t != nullptr && v != nullptr && t->unit == "V"); if (t != nullptr && v != nullptr) NEAR(t->re.back(), 3 * v->re.back(), 1e-12);
    ScopeMath live; live.op = ScopeMath::Op::Formula; live.name = "M1"; live.expr = "P1 / 7"; p.a.ui.maths = { live };
    CHECK(p.add("Math\xE2\x80\xA6") && p.a.ui.edit.examples[0].text == "P1 / 7"); p.a.editCancelled();
    p.a.simulate(Analysis::Type::DC); p.a.waitForJobs();   // another analysis: its own setup
    CHECK(p.a.ui.view.maths.empty());
}

TEST(overview_panel) {   // nothing selected: the circuit's name, probes, analyses; a row's click goes there
    Person p;
    Schematic d = p.a.ed.doc();
    d.title = "Test circuit";
    d.analyses.clear();
    d.analyses.push_back(defaultAnalysis(Analysis::Type::AC, d));
    p.a.ed.load(d);
    p.a.ed.clearSelection();
    std::vector<OverviewRow> rows = overviewRows(p.a.ui, p.a.ed, p.a.eng, p.a.layout().props);
    CHECK(!rows.empty() && rows[0].kind == OverviewRow::Kind::Title && rows[0].text == L"Test circuit");
    CHECK(std::any_of(rows.begin(), rows.end(), [](const OverviewRow& r) { return r.key == "a:0"; }));
    for (const OverviewRow& r : rows) CHECK(r.r.y1 <= p.a.layout().props.y1 - 34);   // above the Undock button
    const auto row = [&](const std::string& prefix) -> const Button* {
        static UiLayout l;
        l = p.a.layout();
        for (const Button& b : l.buttons) if (b.act == Act::Overview && b.key.rfind(prefix, 0) == 0) return &b;
        return nullptr;
    };
    if (const Button* b = row("p:")) {   // a probe: selects it
        const std::string id = b->key.substr(2);
        p.click((b->r.x0 + b->r.x1) / 2, (b->r.y0 + b->r.y1) / 2);
        CHECK(p.a.ed.selectedParts().size() == 1 && p.a.ed.doc().parts[static_cast<size_t>(p.a.ed.selectedParts()[0])].comp.id == id);
        p.a.ed.clearSelection();
    }
    const Button* a = row("a:0");
    CHECK(a != nullptr);
    p.click((a->r.x0 + a->r.x1) / 2, (a->r.y0 + a->r.y1) / 2);
    CHECK(p.a.ui.tab == Tab::Results && p.a.ui.analysis == 0);
    p.a.ui.tab = Tab::Scope;
    p.a.ed.selectAll();
    rows = overviewRows(p.a.ui, p.a.ed, p.a.eng, p.a.layout().props);
    CHECK(rows[0].text.find(L"selected") != std::wstring::npos && row("") == nullptr);
}
