// tests/test_ui_page.cpp - the right panel's page of settings (page.h) as a person uses it: opened by a click on a box,
// a button, a trace, a marker or the empty screen; its choices, typing and wheel; what closes it; how it fits.
#include "../src/app/app.h"
#include "../src/app/engine_channels.h"
#include "../src/app/page.h"
#include "../src/app/viewer.h"
#include "check.h"
#include <algorithm>
#include <cmath>
using namespace ohm;
namespace {
struct Quiet : Host {
    bool editing = false; std::string text;
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc&, const std::string& t) override { editing = true; text = t; }
    void hideEdit() override { editing = false; }
};
struct Person {
    Quiet h; App a{h};
    explicit Person(const char* example) {
        a.resize(1600, 1000);
        a.openExample(example);
        a.eng.setRunning(true);
        for (int i = 0; i < 40; ++i) a.tick(0.03);
    }
    void click(float x, float y, MouseButton b = MouseButton::Left) { a.mouseMove(x, y, {}); a.mouseDown(b, x, y, {}); a.mouseUp(b, x, y, {}); }
    const Button* button(Act act, const std::string& key = "") {
        static UiLayout l; l = a.layout();
        for (const Button& b : l.buttons) if (b.act == act && b.key == key) return &b;
        return nullptr;
    }
    bool press(Act act, const std::string& key = "") {
        const Button* b = button(act, key);
        if (b == nullptr) return false;
        const Rc r = b->r;
        click((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2);
        return true;
    }
    bool row(const std::string& cmd) {   // a row of the page: scrolled to when it is below
        const UiLayout l = a.layout();
        for (int k = 0; k < 40 && button(Act::Page, cmd) == nullptr; ++k) a.wheel(l.props.x0 + 30, l.props.y0 + 18, k < 20 ? 1.0f : -1.0f, {});
        return press(Act::Page, cmd);
    }
    Channel ch(const std::string& id) { return channelFor(a.ed.whole(), id); }
    std::string topic() { return pageTopic(a.ui, a.ed); }
    bool says(const std::string& text) {
        for (const PageItem& it : pageOf(a.ui, a.ed, a.eng, a.layout().props, true).items) if ((it.text + " " + it.note).find(text) != std::string::npos) return true;
        return false;
    }
};
}  // namespace

TEST(page_of_a_channel) {   // a click on its box: scale, coupling and the rest, and it stays open
    Person p("crossover");
    CHECK(p.press(Act::Channel, "P2") && !p.a.ui.menu.open);
    EQ(p.topic(), "ch:P2");
    CHECK(p.says("Trace P2") && p.says("The voltage at the probe P2."));
    CHECK(p.button(Act::Channel, "P2")->kind == "open" && p.button(Act::Channel, "P1")->kind.empty());
    CHECK(p.row("ch:P2|coupling|AC") && p.ch("P2").coupling == Coupling::AC);
    CHECK(p.row("ch:P2|invert|yes") && p.ch("P2").invert);
    CHECK(p.row("ch:P2|invert|no") && !p.ch("P2").invert);
    CHECK(p.row("ch:P2|vstep|1") && p.ch("P2").vdiv > 0);
    CHECK(p.row("ch:P2|vdiv|auto") && p.ch("P2").vdiv == 0);
    CHECK(p.row("ch:P2|pos|0.5"));
    NEAR(p.ch("P2").pos, 0.5, 1e-12);
    EQ(p.topic(), "ch:P2");
    // Typed; the wheel over a value; undone like any change of the circuit.
    CHECK(p.press(Act::Page, "page:edit|vdiv") && p.h.editing);
    p.a.editDone("500m", true);
    NEAR(p.ch("P2").vdiv, 0.5, 1e-12);
    CHECK(p.press(Act::Page, "page:edit|vdiv") && p.h.editing);
    p.a.editDone("many", true);
    CHECK(p.h.editing && p.a.ui.messageIsError);   // the box stays open and says why
    p.a.editCancelled();
    const Rc r = p.button(Act::Page, "page:edit|vdiv")->r;
    p.a.wheel(r.x0 + 5, r.y0 + 5, 1, {});
    NEAR(p.ch("P2").vdiv, 1, 1e-12);
    p.a.wheel(r.x0 + 5, r.y0 + 5, -1, {});
    NEAR(p.ch("P2").vdiv, 0.5, 1e-12);
    // What can be done with it leads to the page of that.
    CHECK(p.row("page:trigger|P2") && p.topic() == "trig" && p.a.eng.trigger().source == "P2");
    CHECK(p.press(Act::Channel, "P2") && p.row("page:src|P2") && p.topic() == "meas" && p.a.ui.measureSource == "P2");
    CHECK(p.row("meas:add|rms") && p.a.ui.measures.size() == 1 && p.a.ui.measures[0].probe == "P2");
    CHECK(p.row("meas:add|rms") && p.a.ui.measures.empty());   // a second click takes it away
    CHECK(p.press(Act::Channel, "P2") && p.row("page:fft|P2") && p.topic() == "math:F1" && p.a.ui.maths.size() == 1 && p.a.ui.maths[0].op == ScopeMath::Op::FFT && p.a.ui.maths[0].a == "P2");
    CHECK(p.press(Act::Channel, "P2") && p.row("page:math|P2") && p.topic() == "math" && p.a.ui.maths.size() == 1);
    CHECK(p.row("math:new|sub") && p.a.ui.maths.size() == 2 && p.a.ui.maths[1].op == ScopeMath::Op::Sub && p.a.ui.maths[1].a == "P2" && p.a.ui.maths[1].b != "P2" && p.button(Act::Math, "mathbox|M1")->kind == "open");
    CHECK(p.press(Act::Channel, "P2") && p.row("page:keep|P2") && p.topic() == "refs" && p.a.ui.refs.size() == 1);
    CHECK(p.row("ref:clear|Ref A") && p.a.ui.refs.empty());
    CHECK(p.press(Act::Channel, "P2") && p.row("page:levels|P2") && p.topic() == "cursors" && p.a.ui.cursors.volts && p.a.ui.cursors.source == "P2");
    CHECK(p.press(Act::Channel, "P2") && p.row("ch:P2|select|") && p.topic().empty() && p.a.ed.selectedParts().size() == 1);
}

TEST(page_opened_and_closed) {   // the row's buttons, the traces and markers of the screen; the x, Esc, a part, the drawing
    Person p("inverting-amp");
    CHECK(p.press(Act::Trigger) && p.topic() == "trig" && !p.a.ui.menu.open && p.button(Act::Trigger)->on);
    CHECK(p.row("trig:slope|1") && p.a.eng.trigger().slope == ScopeTrigger::Slope::Falling);
    CHECK(p.press(Act::Page, "page:edit|level") && p.h.editing);
    p.a.editDone("0.25 V", true);
    CHECK(!p.a.eng.trigger().autoLevel);
    NEAR(p.a.eng.trigger().level, 0.25, 1e-12);
    CHECK(p.row("page:level|1") && p.a.eng.trigger().level > 0.25);
    CHECK(p.press(Act::Page, "page:edit|trigpos"));
    p.a.editDone("30 %", true);
    NEAR(p.a.eng.trigger().pos, 0.3, 1e-9);
    CHECK(p.row("trig:level|auto") && p.a.eng.trigger().autoLevel);
    // The time.
    CHECK(p.press(Act::Page, "page:open|time") && p.topic() == "time");
    CHECK(p.press(Act::Page, "page:edit|time"));
    p.a.editDone("200u", true);
    NEAR(p.a.eng.secondsPerDiv(), 2e-4, 1e-12);
    CHECK(p.press(Act::Page, "page:time|1"));
    NEAR(p.a.eng.secondsPerDiv(), 5e-4, 1e-12);
    p.a.editDone("", true);
    CHECK(p.row("page:pause") && p.a.ui.scopePaused);
    const double span = p.a.ui.viewSpan;
    CHECK(p.press(Act::Page, "page:time|-1") && p.a.ui.viewSpan < span);   // frozen: the picture zooms
    CHECK(p.row("page:pause") && !p.a.ui.scopePaused);
    // Cursors: a time pair to drag at once.
    CHECK(p.press(Act::Cursors) && p.topic() == "cursors" && p.a.ui.cursors.time);
    CHECK(p.row("cur:off") && !p.a.ui.cursors.time && p.topic() == "cursors");
    CHECK(p.press(Act::XY) && p.topic() == "screen");
    CHECK(p.row("glow:set|2") && p.a.ui.prefs.afterglow == 2);
    CHECK(p.row("page:ghosts") && p.a.ed.real() && p.a.ed.doc().ghosts);
    CHECK(p.row("page:close") && p.topic().empty());
    // The screen: near a trace that trace, elsewhere the screen; a marker its own.
    for (int i = 0; i < 40; ++i) p.a.tick(0.03);   // the real parts restarted it
    const UiLayout l = p.a.layout();
    CHECK(!p.a.scopeCurves().empty() && !p.a.scopeCurves().front().points.empty());
    if (p.a.scopeCurves().empty()) return;
    const Curve c = p.a.scopeCurves().front();
    const TraceView v = traceView(c, p.ch(c.probe));
    const Curve::Point q = c.points[c.points.size() / 2];
    const float px = l.plot.x0 + static_cast<float>(q.x) * l.plot.w() / 10;
    p.click(px, l.plot.y0 + l.plot.h() / 2 - static_cast<float>(v.y(0.5 * (q.lo + q.hi)) * l.plot.h() / 8));
    CHECK(p.topic().rfind("ch:", 0) == 0);
    p.click(l.plot.x0 + 0.77f * l.plot.w(), l.plot.y0 + 3);
    EQ(p.topic(), "screen");
    float ly = 0, tx = 0;
    CHECK(p.a.triggerMarks(ly, tx));
    p.click(l.plot.x1 - 4, ly);
    EQ(p.topic(), "trig");
    // Esc closes it; so does a click in the drawing; a selected part has the panel.
    CHECK(p.a.key(App::kEscape, {}, false) && p.topic().empty());
    p.press(Act::Trigger);
    p.click(l.canvas.x0 + 5, l.canvas.y1 - 5);
    CHECK(p.topic().empty() && p.a.ui.topic.empty());
    p.press(Act::Trigger);
    p.a.ed.selectPart(0);
    CHECK(p.topic().empty());
    p.press(Act::Trigger);
    CHECK(p.topic() == "trig" && p.a.ed.selectedParts().empty());
    p.a.openExample("rc-charge");
    CHECK(p.a.ui.topic.empty());
}

TEST(page_fits) {   // every page at every size: inside the panel, nothing over anything else, all of it reached by scrolling
    Person p("crossover");
    for (int k = 0; k < 3; ++k) (void)p.a.saveRef("P1");
    ScopeMath spectrum;
    spectrum.op = ScopeMath::Op::FFT; spectrum.name = "F1";
    p.a.ui.maths = { spectrum };
    p.a.ui.xy.on = p.a.ui.cursors.time = p.a.ui.cursors.volts = true;
    for (const float height : { 1100.0f, 800.0f, 620.0f }) {
        p.a.resize(1300, height);
        for (const char* topic : { "ch:P1", "time", "trig", "cursors", "math", "meas", "refs", "screen" }) {
            p.a.ui.topic = topic;
            const Rc panel = p.a.layout().props;
            std::vector<std::string> seen;
            float over = 0;
            for (float down = 0; down <= over + 40; down += 40) {
                p.a.ui.pageScroll = down;
                const Page page = pageOf(p.a.ui, p.a.ed, p.a.eng, panel, true);
                over = page.over;
                for (size_t i = 0; i < page.items.size(); ++i) {
                    const PageItem& it = page.items[i];
                    CHECK_MSG(it.r.x0 >= panel.x0 && it.r.x1 <= panel.x1 && it.r.y0 >= panel.y0 && it.r.y1 <= panel.y1 - 30, topic + (" " + it.text));
                    for (size_t j = i + 1; j < page.items.size(); ++j) {
                        const Rc& o = page.items[j].r;
                        CHECK_MSG(o.x0 >= it.r.x1 - 0.01f || o.x1 <= it.r.x0 + 0.01f || o.y0 >= it.r.y1 - 0.01f || o.y1 <= it.r.y0 + 0.01f, topic + (" " + it.text));
                    }
                    if (!it.cmd.empty() && std::find(seen.begin(), seen.end(), it.cmd) == seen.end()) seen.push_back(it.cmd);
                }
            }
            // As many as on a panel with room for everything.
            size_t all = 0;
            p.a.ui.pageScroll = 0;
            std::vector<std::string> whole;
            for (const PageItem& it : pageOf(p.a.ui, p.a.ed, p.a.eng, { panel.x0, 0, panel.x1, 4000 }, true).items)
                if (!it.cmd.empty() && std::find(whole.begin(), whole.end(), it.cmd) == whole.end()) whole.push_back(it.cmd), ++all;
            CHECK_MSG(seen.size() == all, topic);
        }
    }
}

TEST(page_of_an_analysis_trace) {   // its box under the plot: what the plot shows, hidden, a plot of its own; the tab: the analysis
    Person p("crossover");
    p.a.simulate(Analysis::Type::AC);
    for (int i = 0; i < 4; ++i) p.a.waitForJobs(), p.a.tick(0.01);
    p.a.tick(0.03);
    Viewer& v = p.a.ui.view;
    CHECK(!v.panes.empty() && !v.panes[0].signals.empty());
    const std::string n = v.panes[0].signals[0];
    CHECK(p.press(Act::Math, "trace|" + n));
    EQ(p.topic(), "trace:" + n);
    CHECK(p.button(Act::Math, "trace|" + n)->kind == "open" && p.says("The voltage at"));
    CHECK(p.row("page:part|2") && v.panes[0].part == YPart::Mag);
    CHECK(p.row("page:part|0") && v.panes[0].part == YPart::Db);
    CHECK(p.row("add:hide|" + n) && hiddenTrace(v, n));
    CHECK(p.row("add:hide|" + n) && !hiddenTrace(v, n));
    const size_t panes = v.panes.size();
    CHECK(p.row("newpane:" + n) && v.panes.size() == panes + 1 && p.topic() == "trace:" + n);
    CHECK(p.row("page:viewcursors") && v.cursors);
    CHECK(p.press(Act::PickAnalysis, std::to_string(p.a.ui.analysis)) && p.topic().empty() && panelTarget(p.a.ui, p.a.ed).analysis == p.a.ui.analysis);
    // On its curve too; beside the curves the analysis's settings are back.
    if (v.cursors) p.a.command(Act::ViewCursors);
    while (v.panes.size() > 1) v.active = static_cast<int>(v.panes.size()) - 1, p.a.command(Act::RemovePane);
    const SimRun* run = shownRun(p.a.ui, p.a.runs);
    const Rc r = viewerGeom(v, p.a.layout().plot).panes[0];
    const float x = r.x0 + r.w() * 0.7f;   // where the low-pass output is far below the others
    const float y = yAxis(v, run->data, 0, r).px(valueAt(run->data, *run->data.find(n), v.panes[0].part, xAxis(v, run->data, r).value(x), v.logX));
    const auto click = [&](float at) { p.a.mouseMove(x, at, {}); p.a.mouseDown(MouseButton::Left, x, at, {}); p.a.mouseUp(MouseButton::Left, x, at, {}); };
    click(y + 2);
    EQ(p.topic(), "trace:" + n);
    click(r.y1 - 3);
    CHECK(p.topic().empty() && panelTarget(p.a.ui, p.a.ed).analysis == p.a.ui.analysis);
    CHECK(p.press(Act::Math, "trace|" + n) && p.press(Act::TabScope) && p.topic().empty());   // the live view: not its trace
}
