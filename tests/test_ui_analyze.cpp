// tests/test_ui_analyze.cpp - the toolbar's Analyze menu the way a person uses it: an analysis chosen runs at once and
// shows its result; the spectrum (FFT) of a transient run, with a transient run first when there is none; a changed
// setting runs the analysis again by itself.
#include "../src/app/app.h"
#include "../src/app/viewer.h"
#include "../src/app/overview.h"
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
    Person() { a.resize(1600, 1000); a.openExample("crossover"); }
    void click(float x, float y) { a.mouseMove(x, y, {}); a.mouseDown(MouseButton::Left, x, y, {}); a.mouseUp(MouseButton::Left, x, y, {}); }
    bool analyze(const std::string& label) {   // the toolbar button, then the item
        for (const Button& b : a.layout().buttons)
            if (b.act == Act::Math && b.key == "analyze") {
                click((b.r.x0 + b.r.x1) / 2, (b.r.y0 + b.r.y1) / 2);
                const MenuGeom g = menuGeom(a.ui);
                for (size_t i = 0; i < a.ui.menu.items.size() && i < g.rows.size(); ++i)
                    if (a.ui.menu.items[i].label == label) { const Rc r = g.rows[i]; click((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2); return true; }
                return false;
            }
        return false;
    }
    void settle() { for (int i = 0; i < 4; ++i) a.waitForJobs(), a.tick(0.01); }
};
}  // namespace

TEST(analyze_runs_at_once) {
    Person p;
    CHECK(p.analyze("Transient"));
    p.settle();
    const SimRun* r = shownRun(p.a.ui, p.a.runs);
    CHECK(r != nullptr && r->type == Analysis::Type::Tran && !r->running && r->error.empty() && tabShown(p.a.ui, Tab::Results));
    CHECK(p.analyze("AC sweep"));
    p.settle();
    r = shownRun(p.a.ui, p.a.runs);
    CHECK(r != nullptr && r->type == Analysis::Type::AC && r->error.empty());
    CHECK(p.analyze("Live Bode plot") && tabShown(p.a.ui, Tab::Bode));
    CHECK(p.analyze("Live spectrum on the scope") && p.a.ui.math.op == ScopeMath::Op::FFT);
}

TEST(analyze_spectrum_of_a_transient) {
    Person p;
    p.a.runs.clear();
    CHECK(p.analyze("Spectrum (FFT)"));   // no transient run yet: one first, then its spectrum
    p.settle();
    const SimRun* r = shownRun(p.a.ui, p.a.runs);
    CHECK(r != nullptr && r->title.rfind("Spectrum of ", 0) == 0 && !r->running && r->error.empty());
    if (r == nullptr || r->running) return;
    const Dataset& d = r->data;
    CHECK(d.xUnit == "Hz" && !d.x.empty() && d.x.front() > 0);
    // V3 is 300 mV at 8 kHz: the high band P3 has its strongest line there, near 300 mV (-10.5 dBV).
    const Signal* s = d.find("V(P3)");
    CHECK(s != nullptr && s->unit == "dBV");
    if (s == nullptr) return;
    size_t best = 0;
    for (size_t k = 0; k < s->re.size(); ++k) if (s->re[k] > s->re[best]) best = k;
    NEAR(d.x[best], 8000, 150);
    NEAR(s->re[best], 20 * std::log10(0.3), 2.5);
    CHECK(viewerShown(p.a.ui.view));
}

TEST(analyze_runs_again_on_a_change) {
    Person p;
    CHECK(p.analyze("Transient"));
    p.settle();
    const size_t before = p.a.runs.size();
    const int i = p.a.ui.analysis;
    std::string key, error;
    for (const Field& f : p.a.ed.analysisFields(i)) if (key.empty() && !f.choice) key = f.key;
    CHECK(!key.empty() && p.a.ed.setAnalysisField(i, key, "5ms", error));
    p.a.tick(0.01);
    CHECK(p.a.runs.size() == before + 1);
    p.settle();
    CHECK(p.a.runs.size() == before + 1);   // once, not again
    p.a.ui.analysis = -1;                    // nothing chosen: nothing runs
    p.a.tick(0.01);
    CHECK(p.a.runs.size() == before + 1);
}

TEST(panel_info_of_an_analysis) {   // under the settings: what to do, what the run found, what it is for
    Person p;
    const auto rows = [&] { return overviewRows(p.a.ui, p.a.ed, p.a.eng, p.a.layout().props); };
    const auto press = [&](const std::string& key) {
        for (const Button& b : p.a.layout().buttons)
            if (b.act == Act::Overview && b.key == key) { p.click((b.r.x0 + b.r.x1) / 2, (b.r.y0 + b.r.y1) / 2); return true; }
        return false;
    };
    const auto value = [&](const std::wstring& name) {
        for (const OverviewRow& r : rows()) if (r.kind == OverviewRow::Kind::Key && r.text == name) return r.value;
        return std::wstring();
    };
    CHECK(p.analyze("Transient"));
    p.settle();
    CHECK(!p.a.ui.facts.rows.empty() && p.a.ui.facts.transient);
    CHECK(value(L"P3").find(L" to ") != std::wstring::npos);
    const float top = p.a.layout().props.y0 + 30 + 34 * static_cast<float>(panelFields(p.a.ui, p.a.ed).size());
    for (const OverviewRow& r : rows()) CHECK(r.r.y0 >= top && r.r.y1 <= p.a.layout().props.y1 - 34);   // under the fields, over Undock
    CHECK(press("do:spectrum"));
    p.settle();
    CHECK(p.a.ui.facts.spectrum && value(L"P3").find(L"dBV at ") != std::wstring::npos);
    CHECK(press("do:run"));   // back to the time plot
    p.settle();
    CHECK(!p.a.ui.facts.spectrum && p.a.ui.facts.transient);
    CHECK(p.analyze("AC sweep"));
    p.settle();
    CHECK(value(L"P1").find(L"dB at ") != std::wstring::npos);
    CHECK(value(L"").find(L"3 dB: ") != std::wstring::npos);
    CHECK(value(L"P1").find(L"-0.0") == std::wstring::npos);
    CHECK(p.analyze("Noise"));
    p.settle();
    CHECK(value(L"Output").find(L"V  rms") != std::wstring::npos);
}

TEST(panel_info_of_a_part) {   // a resistor: V, I and P that agree; its pins
    Person p;
    for (int i = 0; i < 20; ++i) p.a.tick(0.02);
    for (size_t k = 0; k < p.a.ed.doc().parts.size(); ++k) if (p.a.ed.doc().parts[k].comp.id == "R17") p.a.ed.selectPart(static_cast<int>(k));
    const std::vector<OverviewRow> rows = overviewRows(p.a.ui, p.a.ed, p.a.eng, p.a.layout().props);
    const auto has = [&](const std::wstring& t) { return std::any_of(rows.begin(), rows.end(), [&](const OverviewRow& r) { return r.text == t; }); };
    CHECK(has(L"Voltage") && has(L"Current") && has(L"Power") && has(L"Pins: net and voltage") && has(L"What it is"));
}
