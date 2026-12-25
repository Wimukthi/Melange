// tests/test_ui_analysis.cpp - the Simulate menu and the Results tab, used the way a person does: an analysis is
// added and run on the job pool, its settings typed and stepped in the properties, run again, cancelled, removed,
// undone, saved and opened again.
#include <chrono>
#include <cmath>
#include <filesystem>
#include <thread>
#include "../src/app/app.h"
#include "../src/core/sch_analysis.h"
#include "check.h"
using namespace ohm;
namespace {
struct Fake : Host {
    std::string open, saveTo; int edits = 0, wakes = 0; bool editing = false; std::string text; Rc at;
    std::string askOpen() override { return open; }
    std::string askSaveAs(const std::string&) override { return saveTo; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc& r, const std::string& t) override { editing = true; ++edits; at = r; text = t; }
    void hideEdit() override { editing = false; }
    void wake() override { ++wakes; }
};
struct Person {
    Fake h; App a{h};
    Person() { a.resize(1600, 1000); }
    void click(float x, float y) { a.mouseMove(x, y, {}); a.mouseDown(MouseButton::Left, x, y, {}); a.mouseUp(MouseButton::Left, x, y, {}); }
    const Button* find(Act act, const std::string& k = "") { static UiLayout l; l = a.layout(); for (auto& b : l.buttons) if (b.act == act && (k.empty() || b.key == k)) return &b; return nullptr; }
    bool press(Act act, const std::string& k = "") { const Button* b = find(act, k); if (b == nullptr) return false; click((b->r.x0 + b->r.x1) / 2, (b->r.y0 + b->r.y1) / 2); return true; }
    std::string field(const std::string& key) { for (const Field& f : panelFields(a.ui, a.ed)) if (f.key == key) return f.text; return "?"; }
};
}  // namespace

TEST(ui_simulate_menu) {   // the menu adds an analysis that suits the circuit, opens the Results tab and runs it in the background
    Person p; p.a.openExample("rc-charge");
    CHECK(p.a.ed.doc().analyses.empty() && p.a.ui.analysis == -1);
    p.a.simulate(Analysis::Type::Tran);
    CHECK(p.a.ui.tab == Tab::Results && p.a.ed.doc().analyses.size() == 1 && p.a.ui.analysis == 0 && p.a.ed.dirty());
    CHECK(p.a.runs.size() == 1 && p.a.runs[0].title.find("Transient") == 0);
    p.a.waitForJobs();
    const SimRun* r = shownRun(p.a.ui, p.a.runs);
    CHECK(r != nullptr && !r->running && r->error.empty() && r->data.find("V(P1)") != nullptr && r->data.x.size() == 1001);
    CHECK(!p.a.ui.analysesRunning && p.h.wakes >= 1 && p.a.ui.message.find("done in") != std::string::npos);
    p.a.simulate(Analysis::Type::Tran);   // the same type again: the same analysis, a second run
    p.a.waitForJobs();
    CHECK(p.a.ed.doc().analyses.size() == 1 && p.a.runs.size() == 2);
    p.a.simulate(Analysis::Type::OP);
    p.a.waitForJobs();
    CHECK(p.a.ed.doc().analyses.size() == 2 && p.a.ui.analysis == 1 && shownRun(p.a.ui, p.a.runs)->data.find("V(P1)") != nullptr);
    CHECK(p.press(Act::PickAnalysis, "0") && p.a.ui.analysis == 0 && shownRun(p.a.ui, p.a.runs) == &p.a.runs[1]);
    // the window's frame keeps running while an analysis works: tick never waits for it
    p.a.simulate(Analysis::Type::AC);
    const auto t0 = std::chrono::steady_clock::now();
    p.a.tick(0.01);
    CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() < 0.5);
    p.a.waitForJobs();
    CHECK(shownRun(p.a.ui, p.a.runs)->error.empty());
}

TEST(ui_analysis_settings) {   // the properties edit the chosen analysis while no part is selected
    Person p; p.a.openExample("sallen-key"); p.a.simulate(Analysis::Type::AC); p.a.waitForJobs();
    CHECK(panelTarget(p.a.ui, p.a.ed).analysis == 0);
    EQ(p.field("stop"), "1M");
    CHECK(p.press(Act::Field, "stop") && p.h.editing && p.h.text == "1M");
    p.a.editDone("100k");
    CHECK(p.a.ed.doc().analyses[0].sweep.stop == 1e5 && !p.h.editing);
    CHECK(p.press(Act::Field, "points")); p.a.editDone("0");   // refused: a red message, the old value stays
    CHECK(p.a.ui.messageIsError && p.a.ed.doc().analyses[0].sweep.points == 20);
    CHECK(p.press(Act::Field, "scale") && p.a.ui.menu.open && p.a.ui.menu.items.size() == 3);   // a choice opens its list
    { const Rc r = menuGeom(p.a.ui).rows[2]; p.click(r.x0 + 30, r.y0 + 8); }
    CHECK(!p.a.ui.menu.open && p.a.ed.doc().analyses[0].sweep.scale == Sweep::Scale::Octave);
    const Button* pts = p.find(Act::Field, "points");
    CHECK(pts != nullptr);
    if (pts != nullptr) {
        const float x = (pts->r.x0 + pts->r.x1) / 2, y = (pts->r.y0 + pts->r.y1) / 2;
        p.a.mouseMove(x, y, {}); p.a.wheel(x, y, 1, {});
        CHECK(p.a.ed.doc().analyses[0].sweep.points == 25);
    }
    p.a.command(Act::Undo); CHECK(p.a.ed.doc().analyses[0].sweep.points == 20);
    p.a.command(Act::RunAnalysis); p.a.waitForJobs();
    const SimRun* r = shownRun(p.a.ui, p.a.runs);
    CHECK(r != nullptr && r->data.x.back() <= 1e5 * (1 + 1e-9) && r->data.x.size() == static_cast<size_t>(std::floor(std::log2(1e5 / 10) * 20)) + 1);
    // a part selected: the panel is the part's again
    for (int k = 0; k < static_cast<int>(p.a.ed.doc().parts.size()); ++k)
        if (p.a.ed.doc().parts[static_cast<size_t>(k)].comp.id == "R1") p.a.ed.selectBox({ static_cast<double>(p.a.ed.doc().parts[static_cast<size_t>(k)].pos.x), static_cast<double>(p.a.ed.doc().parts[static_cast<size_t>(k)].pos.y) },
                                                                                          { static_cast<double>(p.a.ed.doc().parts[static_cast<size_t>(k)].pos.x), static_cast<double>(p.a.ed.doc().parts[static_cast<size_t>(k)].pos.y) }, false);
    CHECK(panelTarget(p.a.ui, p.a.ed).part >= 0 && panelTarget(p.a.ui, p.a.ed).analysis == -1);
}

TEST(ui_analysis_cancel_remove_files) {
    Person p; p.a.openExample("buck");
    p.a.simulate(Analysis::Type::Tran);
    Analysis& a = const_cast<Analysis&>(p.a.ed.doc().analyses[0]); (void) a;
    CHECK(p.press(Act::Field, "tstop")); p.a.editDone("2");   // a long run
    CHECK(p.press(Act::Field, "tstep")); p.a.editDone("1u");
    p.a.command(Act::RunAnalysis);
    CHECK(p.a.ui.analysesRunning || p.a.runs.back().running);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    p.a.tick(0.01);
    CHECK(p.press(Act::CancelAnalysis) || !p.a.ui.analysesRunning);
    p.a.waitForJobs();
    CHECK(p.a.runs.back().cancelled && !p.a.ui.analysesRunning);
    // saved and opened again: the analyses come back, the runs do not
    p.a.simulate(Analysis::Type::OP); p.a.waitForJobs();
    p.h.saveTo = (std::filesystem::temp_directory_path() / "melange_ui_analysis.ohm").string();
    CHECK(p.a.saveAs());
    Person q; q.h.open = p.h.saveTo; q.a.openFile();
    CHECK(q.a.ed.doc().analyses.size() == 2 && q.a.ed.doc().analyses[0].tstop == 2 && q.a.runs.empty() && q.a.ui.analysis == 0);
    std::filesystem::remove(p.h.saveTo);
    // removed, and the runs of the later analysis follow it
    q.a.simulate(Analysis::Type::OP); q.a.waitForJobs();
    CHECK(q.a.ui.analysis == 1 && q.a.runs.back().analysis == 1);
    q.a.ui.analysis = 0; CHECK(q.press(Act::RemoveAnalysis));
    CHECK(q.a.ed.doc().analyses.size() == 1 && q.a.ed.doc().analyses[0].type == Analysis::Type::OP && q.a.runs.back().analysis == 0 && q.a.ui.analysis == 0);
    q.a.command(Act::Undo); CHECK(q.a.ed.doc().analyses.size() == 2);
    // F5 in the Results tab runs the chosen analysis; a new document clears the runs
    const size_t n = q.a.runs.size(); q.a.key(App::kF5, {}, false); CHECK(q.a.runs.size() == n + 1); q.a.waitForJobs();
    q.a.newFile(); CHECK(q.a.runs.empty() && q.a.ui.analysis == -1 && q.a.ed.doc().analyses.empty());
}
