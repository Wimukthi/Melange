// tests/test_viewer.cpp - the Results tab's waveform viewer: its arithmetic (axes, ranges, readings, CSV) on made-up
// data, and then used the way a person does: wheel and box zoom, pan, fit, cursors, signals, panes, a run again, CSV.
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include "../src/app/app.h"
#include "../src/app/viewer.h"
#include "check.h"
using namespace ohm;
namespace {
struct Fake : Host {
    std::string csv;
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    std::string askCsv(const std::string&) override { return csv; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc&, const std::string&) override {}
    void hideEdit() override {}
};
struct Person {
    Fake h; App a{h};
    Person() { a.resize(1600, 1000); a.ui.scopeShare = 0.6f; }
    const Button* find(Act act, const std::string& k = "") { static UiLayout l; l = a.layout(); for (auto& b : l.buttons) if (b.act == act && (k.empty() || b.key == k)) return &b; return nullptr; }
    bool press(Act act, const std::string& k = "") { const Button* b = find(act, k); if (b == nullptr || !b->enabled) return false; click((b->r.x0 + b->r.x1) / 2, (b->r.y0 + b->r.y1) / 2); return true; }
    void click(float x, float y, MouseButton b = MouseButton::Left) { a.mouseMove(x, y, {}); a.mouseDown(b, x, y, {}); a.mouseUp(b, x, y, {}); }
    /// Chooses an entry of the open context menu by its label, with the mouse.
    bool add(const std::string& label) { return press(Act::Math, "add") && choose(label); }   // + Add under the plot, then the item
    bool choose(const std::string& label) { const MenuGeom g = menuGeom(a.ui); for (size_t i = 0; i < g.rows.size(); ++i) if (a.ui.menu.items[i].label == label) { const Rc r = g.rows[i]; a.mouseMove((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, {}); a.mouseDown(MouseButton::Left, (r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, {}); a.mouseUp(MouseButton::Left, (r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, {}); return true; } return false; }
    void drag(float x0, float y0, float x1, float y1, MouseButton b = MouseButton::Left) {
        a.mouseMove(x0, y0, {}); a.mouseDown(b, x0, y0, {});
        for (int k = 1; k <= 4; ++k) a.mouseMove(x0 + (x1 - x0) * k / 4, y0 + (y1 - y0) * k / 4, {});
        a.mouseUp(b, x1, y1, {});
    }
    Rc pane(size_t i) { return viewerGeom(a.ui.view, a.layout().plot).panes[i]; }
    const Dataset& data() { return shownRun(a.ui, a.runs)->data; }
    void xr(double& x0, double& x1) { xRange(a.ui.view, data(), x0, x1); }
};
Dataset ramp() {   // x 0..10, "V(a)" = x, "V(b)" = 2x
    Dataset d;
    d.xName = "time"; d.xUnit = "s";
    Signal a{ "V(a)", "V", {}, {} }, b{ "V(b)", "V", {}, {} };
    for (int k = 0; k <= 10; ++k) { d.x.push_back(k); a.re.push_back(k); b.re.push_back(2 * k); }
    d.signals = { a, b };
    return d;
}
}  // namespace

TEST(viewer_axes_and_values) {
    Axis a; a.v0 = 10; a.v1 = 1e5; a.log = true; a.p0 = 100; a.p1 = 500;
    NEAR(a.px(1000), 300, 1e-3); NEAR(a.value(300), 1000, 1e-6);
    Axis b; b.v0 = -1; b.v1 = 1; b.p0 = 200; b.p1 = 0;   // y: up is less
    NEAR(b.px(0.5), 50, 1e-4); NEAR(b.value(150), -0.5, 1e-6);
    CHECK(logSpaced({ 10, 100, 1000, 10000 }) && !logSpaced({ 1, 2, 3, 4 }) && !logSpaced({ 0, 1, 10 }));
    const Dataset d = ramp();
    NEAR(valueAt(d, d.signals[1], YPart::Value, 2.5, false), 5, 1e-12);
    CHECK(std::isnan(valueAt(d, d.signals[0], YPart::Value, 11, false)));
    size_t k0 = 0, k1 = 0; visibleRange(d.x, 2.5, 6.5, k0, k1); CHECK(k0 == 2 && k1 == 7);
    Signal c{ "V(c)", "V", { 0.0, 1.0 }, { 1.0, 0.0 } };
    NEAR(traceValue(c, 0, YPart::Phase), 90, 1e-9); NEAR(traceValue(c, 1, YPart::Db), 0, 1e-9); NEAR(traceValue(c, 0, YPart::Im), 1, 0);
    EQ(traceName("V(c)", YPart::Phase, true), "V(c) phase"); EQ(traceUnit(c, YPart::Phase), "\xC2\xB0");
    // ranges: the values within the x range shown, with a margin; CSV: the points within it, every trace once
    Viewer v; v.panes.resize(2); v.panes[0].signals = { "V(a)", "V(b)" }; v.panes[1].signals = { "V(b)" };
    v.autoX = false; v.x0 = 2; v.x1 = 4;
    double y0 = 0, y1 = 0; yRange(v, d, 0, y0, y1);
    CHECK(y0 < 1 && y0 > 0 && y1 > 10 && y1 < 11);   // a from 1 (the point before 2) to b at 5 (after 4), doubled: 1..10, plus 5 %
    const std::string csv = viewerCsv(v, d);
    EQ(csv, "time (s),V(a) (V),V(b) (V)\n2,2,4\n3,3,6\n4,4,8\n");
}

TEST(ui_viewer_defaults) {   // a transient: the probes in one linear pane; AC: gain and phase on a log axis
    Person p; p.a.openExample("rc-charge"); p.a.simulate(Analysis::Type::Tran); p.a.waitForJobs();
    const Viewer& v = p.a.ui.view;
    CHECK(viewerShown(v) && v.panes.size() == 1 && !v.logX && !v.complex && v.panes[0].signals == std::vector<std::string>{ "V(P1)" });
    CHECK(p.find(Act::Math, "trace|V(P1)") != nullptr && p.find(Act::Math, "trace|V(P1)")->on && p.find(Act::ViewFit) != nullptr);
    Person q; q.a.openExample("sallen-key"); q.a.simulate(Analysis::Type::AC); q.a.waitForJobs();
    const Viewer& w = q.a.ui.view;
    CHECK(w.panes.size() == 2 && w.logX && w.complex && w.panes[0].part == YPart::Db && w.panes[1].part == YPart::Phase);
    CHECK(q.find(Act::ViewPart) != nullptr && q.find(Act::ViewPart)->label == "Shows dB \xE2\x96\xBE");
    CHECK(q.press(Act::ViewPart) && q.a.ui.menu.open && q.a.ui.menu.items.size() == 5 && q.a.ui.menu.items[0].checked && w.panes[0].part == YPart::Db);
    { const Rc r = menuGeom(q.a.ui).rows[2]; q.click(r.x0 + 30, r.y0 + 8); }
    CHECK(!q.a.ui.menu.open && w.panes[static_cast<size_t>(w.active)].part == YPart::Mag);
    q.a.simulate(Analysis::Type::OP); q.a.waitForJobs();   // a table: no viewer
    CHECK(!viewerShown(q.a.ui.view) && q.find(Act::ViewFit) == nullptr);
}

TEST(ui_viewer_mouse) {
    Person p; p.a.openExample("rc-charge"); p.a.simulate(Analysis::Type::Tran); p.a.waitForJobs();
    double x0 = 0, x1 = 0, a0 = 0, a1 = 0; p.xr(a0, a1);
    Rc r = p.pane(0);
    const float mx = r.x0 + r.w() * 0.25f, my = (r.y0 + r.y1) / 2;
    const double at = xAxis(p.a.ui.view, p.data(), r).value(mx);
    p.a.mouseMove(mx, my, {}); p.a.wheel(mx, my, 2, {});   // zoom in about the mouse: the time there stays there
    p.xr(x0, x1);
    CHECK(x1 - x0 < (a1 - a0) * 0.7 && !p.a.ui.view.autoX);
    NEAR(xAxis(p.a.ui.view, p.data(), r).value(mx), at, (a1 - a0) * 1e-6);
    p.drag(r.x0 + 100, r.y0 + 20, r.x0 + 200, r.y0 + 60);   // box zoom: x and y
    double b0 = 0, b1 = 0; p.xr(b0, b1);
    NEAR(b1 - b0, (x1 - x0) * 100 / r.w(), (x1 - x0) * 1e-4);
    CHECK(!p.a.ui.view.panes[0].autoY && !p.a.ui.view.boxing);
    p.drag(r.x0 + 300, my, r.x0 + 200, my, MouseButton::Middle);   // pan: 100 pixels to the left moves the view right
    double c0 = 0, c1 = 0; p.xr(c0, c1);
    NEAR(c0 - b0, (b1 - b0) * 100 / r.w(), (b1 - b0) * 1e-6);
    p.a.doubleClick(mx, my, {}); p.a.mouseUp(MouseButton::Left, mx, my, {});   // fit
    p.xr(c0, c1); CHECK(p.a.ui.view.autoX && p.a.ui.view.panes[0].autoY); NEAR(c1, a1, 0);
    // cursors: on at a third and two thirds; left click puts A, the right click's menu B, a drag moves one
    CHECK(p.press(Act::ViewCursors) && p.a.ui.view.cursors);
    NEAR(p.a.ui.view.cursorA, a1 / 3, a1 * 1e-9);
    r = p.pane(0);   // narrower now: the readings take the right
    const Axis ax = xAxis(p.a.ui.view, p.data(), r);
    p.click(ax.px(a1 * 0.1), my); NEAR(p.a.ui.view.cursorA, a1 * 0.1, a1 * 0.002);
    p.click(ax.px(a1 * 0.9), my, MouseButton::Right); CHECK(p.a.ui.menu.open && p.choose("Cursor B here") && !p.a.ui.menu.open); NEAR(p.a.ui.view.cursorB, a1 * 0.9, a1 * 0.002);
    p.drag(ax.px(a1 * 0.9), my, ax.px(a1 * 0.5), my); NEAR(p.a.ui.view.cursorB, a1 * 0.5, a1 * 0.002);
    NEAR(p.a.ui.view.cursorA, a1 * 0.1, a1 * 0.002);
}

TEST(ui_viewer_signals_panes_csv) {
    Person p; p.a.openExample("ce-amp"); p.a.simulate(Analysis::Type::Tran); p.a.waitForJobs();
    Viewer& v = p.a.ui.view;
    const std::string first = v.panes[0].signals.front();
    std::string other;
    for (const std::string& n : v.names) if (n != first && n.rfind("V(", 0) == 0 && other.empty()) other = n;
    CHECK(!other.empty() && p.add(other) && v.panes[0].signals.back() == other);
    CHECK(p.press(Act::AddPane) && v.panes.size() == 2 && v.active == 1 && v.panes[1].signals.empty());
    CHECK(p.add(first) && v.panes[1].signals == std::vector<std::string>{ first });
    CHECK(p.press(Act::ViewLogY) && v.panes[1].logY && !v.panes[0].logY);
    // a zoom and the run again: the panes and the zoom stay
    const Rc r = p.pane(0); p.a.wheel((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, 1, {});
    const double keep = v.x1;
    p.a.command(Act::RunAnalysis); p.a.waitForJobs();
    CHECK(v.panes.size() == 2 && v.x1 == keep && v.run == p.a.runs.back().id);
    // CSV of what is shown: the x range, one column per trace
    p.h.csv = (std::filesystem::temp_directory_path() / "melange_viewer.csv").string();
    CHECK(p.press(Act::ExportCsv));
    std::ifstream in(p.h.csv); std::stringstream ss; ss << in.rdbuf(); in.close();
    const std::string text = ss.str();
    CHECK(text.rfind("time (s)," + first + " (V)," + other + " (V)\n", 0) == 0);
    size_t rows = 0; for (char c : text) rows += c == '\n';
    double x0 = 0, x1 = 0; xRange(v, p.data(), x0, x1);
    size_t inside = 0; for (double x : p.data().x) inside += x >= x0 && x <= x1;
    CHECK(rows == inside + 1 && inside > 2 && inside < p.data().x.size());
    std::filesystem::remove(p.h.csv);
    CHECK(p.press(Act::RemovePane) && v.panes.size() == 1 && !p.find(Act::RemovePane)->enabled);
    // another analysis starts again
    p.a.simulate(Analysis::Type::DC); p.a.waitForJobs();
    CHECK(v.panes.size() == 1 && v.autoX && v.analysis == 1);
}
