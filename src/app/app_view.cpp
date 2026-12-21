// src/app/app_view.cpp - the mouse, the wheel and the buttons of the Results tab's waveform viewer, and its CSV.
//   wheel: zoom x about the mouse; Ctrl+wheel: zoom the pane's y; Shift+wheel: move along x.
//   left drag: box zoom; middle or right drag, or left with the space bar: pan; double click: fit.
//   left click: the settings of the trace there, or of the analysis.
//   with the cursors on: left click puts cursor A there, right click cursor B; dragging a cursor moves it.
#include "app_internal.h"
#include "viewer.h"
#include "overview.h"
#include "../core/sch_analysis.h"

#include <algorithm>
#include <cmath>
#include <fstream>

namespace ohm {

namespace {

bool moved(float x0, float y0, float x1, float y1) {
    const float dx = x1 - x0, dy = y1 - y0;
    return dx * dx + dy * dy > kTravelPx * kTravelPx;
}

/// The signal whose curve passes within 5 pixels of the mouse in a pane, the closest one; "" for none.  Between two
/// pixel columns a curve covers all the heights from one to the other, so a steep edge is easy to hit too.
std::string signalNear(const Viewer& v, const Dataset& d, size_t pane, const Rc& r, float x, float y) {
    const Axis ax = xAxis(v, d, r), ay = yAxis(v, d, pane, r);
    const Pane& p = v.panes[pane];
    std::string best;
    float least = 5;
    for (const std::string& n : p.signals) {
        if (hiddenTrace(v, n)) continue;
        for (const RunAt& run : runsOf(d)) {
            const Signal* s = run.data->find(n);
            if (s == nullptr) continue;
            float last = NAN;
            for (float at = std::max(r.x0, x - 3); at <= std::min(r.x1, x + 3); at += 1) {
                const float now = ay.px(valueAt(*run.data, *s, p.part, ax.value(at), v.logX));
                if (std::isfinite(now) && std::isfinite(last)) {
                    const float away = std::max({ 0.0f, std::min(now, last) - y, y - std::max(now, last) });
                    if (away < least) least = away, best = n;
                }
                last = now;
            }
        }
    }
    return best;
}

}  // namespace

void App::syncView() {
    // A new run of the analysis the viewer shows gets its computed traces before the viewer looks at its signals.
    for (SimRun& r : runs)
        if (&r == shownRun(ui, runs) && plotsRun(&r) && r.analysis == ui.view.analysis && r.id != ui.view.run)
            for (const MathTrace& m : ui.view.maths) try {
                    addMath(r.data, m);
                } catch (const CircuitError&) {
                    // that signal is gone: the viewer starts again
                }
    updateFacts(ui, runs, ed.prefix().empty() ? ed.doc() : ed.whole());
    const SimRun* now = shownRun(ui, runs);
    ui.facts.stale = now != nullptr && now->circuit != circuit_ &&   // a sweep that follows the circuit is on its way
                     std::none_of(runs.begin(), runs.end(), [&](const SimRun& r) { return r.running && r.analysis == now->analysis; });
    if (ed.prefix().empty()) syncViewer(ui.view, shownRun(ui, runs), ed.doc());
    else syncViewer(ui.view, shownRun(ui, runs), ed.whole());
}

bool App::viewDown(MouseButton b, float x, float y, Mods m) {
    syncView();
    const SimRun* run = shownRun(ui, runs);
    if (!viewerShown(ui.view) || run == nullptr) return false;
    const ViewerGeom g = viewerGeom(ui.view, layoutUi(ui, ed, eng).plot);
    const int pane = paneAt(g, x, y);
    drag_ = DragKind::None;
    if (pane < 0) return true;   // the readings, the gaps: nothing
    ui.view.active = pane;
    viewPane_ = pane;
    viewCursor_ = 0;
    viewSpace_ = m.space;
    if (b == MouseButton::Left && ui.view.cursors && !m.space) {
        const Axis ax = xAxis(ui.view, run->data, g.panes[static_cast<size_t>(pane)]);
        const float da = std::abs(ax.px(ui.view.cursorA) - x), db = std::abs(ax.px(ui.view.cursorB) - x);
        if (std::min(da, db) <= 6) viewCursor_ = da <= db ? 1 : 2;
    }
    drag_ = viewCursor_ != 0 ? DragKind::ViewCursor : DragKind::ViewMaybe;
    dirtyPicture_ = true;
    return true;
}

void App::viewMove(float x, float y) {
    const SimRun* run = shownRun(ui, runs);
    const ViewerGeom g = viewerGeom(ui.view, layoutUi(ui, ed, eng).plot);
    if (!viewerShown(ui.view) || run == nullptr || viewPane_ < 0 || viewPane_ >= static_cast<int>(g.panes.size())) {
        captureLost();
        return;
    }
    const Rc& r = g.panes[static_cast<size_t>(viewPane_)];
    if (drag_ == DragKind::ViewMaybe) {
        if (!moved(downX_, downY_, x, y)) return;
        if (dragButton_ == MouseButton::Left && !viewSpace_) {
            drag_ = DragKind::ViewBox;
            ui.view.boxing = true;
            ui.view.bx0 = std::clamp(downX_, r.x0, r.x1);
            ui.view.by0 = std::clamp(downY_, r.y0, r.y1);
        } else {
            drag_ = DragKind::ViewPan;
            viewFrom_ = ui.view;
        }
    }
    const Dataset& d = run->data;
    if (drag_ == DragKind::ViewBox) {
        ui.view.bx1 = std::clamp(x, r.x0, r.x1);
        ui.view.by1 = std::clamp(y, r.y0, r.y1);
    } else if (drag_ == DragKind::ViewPan) {
        panView(ui.view, viewFrom_, d, static_cast<size_t>(viewPane_), r, x - downX_, y - downY_);
    } else if (drag_ == DragKind::ViewCursor) {
        const double v = xAxis(ui.view, d, r).value(std::clamp(x, r.x0, r.x1));
        (viewCursor_ == 1 ? ui.view.cursorA : ui.view.cursorB) = v;
    }
    dirtyPicture_ = true;
}

void App::viewUp(MouseButton b, float x, float y) {
    const SimRun* run = shownRun(ui, runs);
    const ViewerGeom g = viewerGeom(ui.view, layoutUi(ui, ed, eng).plot);
    dirtyPicture_ = true;
    const bool ok = viewerShown(ui.view) && run != nullptr && viewPane_ >= 0 && viewPane_ < static_cast<int>(g.panes.size());
    if (drag_ == DragKind::ViewBox) {
        ui.view.boxing = false;
        if (ok) zoomBox(ui.view, run->data, static_cast<size_t>(viewPane_), g.panes[static_cast<size_t>(viewPane_)], ui.view.bx0, ui.view.by0, ui.view.bx1, ui.view.by1);
    } else if (drag_ == DragKind::ViewMaybe && ok && b == MouseButton::Right) {
        openMenu(x, y);   // the pane's context menu (it can also place cursor B)
    } else if (drag_ == DragKind::ViewMaybe && ok && ui.view.cursors && !viewSpace_ && b == MouseButton::Left) {
        const Rc& r = g.panes[static_cast<size_t>(viewPane_)];
        ui.view.cursorA = xAxis(ui.view, run->data, r).value(std::clamp(x, r.x0, r.x1));
    } else if (drag_ == DragKind::ViewMaybe && ok && !viewSpace_ && b == MouseButton::Left) {   // a trace: its settings; the empty plot: the analysis's
        const std::string n = signalNear(ui.view, run->data, static_cast<size_t>(viewPane_), g.panes[static_cast<size_t>(viewPane_)], x, y);
        FrameDesk::open(*this, n.empty() ? "" : "trace:" + n);
    }
}

bool App::viewWheel(float x, float y, double notches, Mods m) {
    const SimRun* run = shownRun(ui, runs);
    if (!viewerShown(ui.view) || run == nullptr) return false;
    const UiLayout l = layoutUi(ui, ed, eng);
    if (!l.plot.has(x, y)) return false;
    const ViewerGeom g = viewerGeom(ui.view, l.plot);
    const int pane = paneAt(g, x, y);
    if (pane < 0) return true;
    const Rc& r = g.panes[static_cast<size_t>(pane)];
    const double f = std::pow(0.8, notches);   // away from the user: in
    if (m.ctrl) {
        zoomY(ui.view, run->data, static_cast<size_t>(pane), r, y, f);
    } else if (m.shift) {
        const Viewer from = ui.view;
        panView(ui.view, from, run->data, static_cast<size_t>(pane), r, static_cast<float>(notches * r.w() * 0.1), 0);
    } else {
        zoomX(ui.view, run->data, r, std::clamp(x, r.x0, r.x1), f);
    }
    dirtyPicture_ = true;
    return true;
}

bool App::viewDouble(float x, float y) {
    if (!viewerShown(ui.view)) return false;
    const ViewerGeom g = viewerGeom(ui.view, layoutUi(ui, ed, eng).plot);
    if (paneAt(g, x, y) < 0) return false;
    fitViewer(ui.view);
    drag_ = DragKind::None;   // the mouseUp that follows does nothing
    dirtyPicture_ = true;
    return true;
}

void App::viewCommand(Act a, const std::string& key) {
    syncView();
    const SimRun* run = shownRun(ui, runs);
    Viewer& v = ui.view;
    if (!viewerShown(v) || run == nullptr) return;
    const Dataset& d = run->data;
    v.active = std::clamp(v.active, 0, static_cast<int>(v.panes.size()) - 1);
    Pane& p = v.panes[static_cast<size_t>(v.active)];
    dirtyPicture_ = true;
    switch (a) {
        case Act::ToggleTrace:
            if (!toggleTrace(v, key)) say("A pane shows at most 8 traces: add a pane (+ Pane) for more", true);
            break;
        case Act::ViewFit:
            fitViewer(v);
            break;
        case Act::ViewCursors:
            setCursors(v, d, !v.cursors);
            break;
        case Act::ViewLogX: {
            bool positive = !d.x.empty();
            for (double x : d.x) positive = positive && x > 0;
            if (!v.logX && !positive) {
                say("A logarithmic x axis needs x values above 0", true);
                break;
            }
            v.logX = !v.logX;
            if (v.logX && !v.autoX && !(v.x0 > 0)) v.autoX = true;
            if (v.cursors) setCursors(v, d, true);
            break;
        }
        case Act::ViewLogY:
            p.logY = !p.logY;
            if (p.logY && !(p.y0 > 0)) p.autoY = true;
            break;
        case Act::ViewPart: {
            static const YPart order[] = { YPart::Db, YPart::Phase, YPart::Mag, YPart::Re, YPart::Im };
            size_t k = 0;
            while (k < 5 && order[k] != p.part) ++k;
            p.part = order[(k + 1) % 5];
            p.autoY = true;
            if (p.part == YPart::Phase || p.part == YPart::Re || p.part == YPart::Im) p.logY = false;
            break;
        }
        case Act::AddPane: {
            if (v.panes.size() >= 6) break;
            Pane n;
            n.part = v.complex ? YPart::Db : YPart::Value;
            v.panes.push_back(n);
            v.active = static_cast<int>(v.panes.size()) - 1;
            say("A new plot below: press + Add to show something there", false);
            break;
        }
        case Act::RemovePane:
            if (v.panes.size() > 1) {
                v.panes.erase(v.panes.begin() + v.active);
                v.active = std::min(v.active, static_cast<int>(v.panes.size()) - 1);
            }
            break;
        case Act::ExportCsv:
            exportCsv();
            break;
        case Act::ViewProbe:
            v.probing = !v.probing;
            if (v.probing) {
                ui.mode = Mode::Select;
                ui.wireStarted = false;
                say("Probe: click a net for its voltage, a part for its current, or drag from one net to another (Esc ends)", false);
            }
            break;
        case Act::AddMath:
            startMath();
            break;
        default:
            break;
    }
}

bool App::exportCsv() {
    syncView();
    const SimRun* run = shownRun(ui, runs);
    if (!viewerShown(ui.view) || run == nullptr) {
        say("Nothing to save: run an analysis that gives a plot first", true);
        return false;
    }
    const std::string target = host_.askCsv(baseName() + "-" + analysisKeyword(run->type) + ".csv");
    if (target.empty()) return false;
    const std::string text = viewerCsv(ui.view, run->data);
    std::ofstream out(fromUtf8(target), std::ios::binary | std::ios::trunc);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.close();
    if (!out.good()) {
        say("Cannot write " + target, true);
        return false;
    }
    say("Saved " + baseNameOf(target), false);
    return true;
}

}  // namespace ohm
