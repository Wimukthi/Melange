// src/app/app_view.cpp - the mouse, the wheel and the buttons of the Results tab's waveform viewer, and its CSV.
//   wheel: zoom x about the mouse; Ctrl+wheel: zoom the pane's y; Shift+wheel: move along x.
//   left drag: box zoom; middle or right drag, or left with the space bar: pan; double click: fit.
//   with the cursors on: left click puts cursor A there, right click cursor B; dragging a cursor moves it.
#include "app_internal.h"
#include "viewer.h"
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
    }
}

bool App::viewWheel(float x, float y, double notches, Mods m) {
    const SimRun* run = shownRun(ui, runs);
    if (!viewerShown(ui.view) || run == nullptr) return false;
    const UiLayout l = layoutUi(ui, ed, eng);
    if (l.signals.has(x, y)) {
        const int n = static_cast<int>(ui.view.names.size());
        ui.view.listTop = std::clamp(ui.view.listTop - static_cast<int>(std::lround(notches * 3)), 0, std::max(0, n - 1));
        dirtyPicture_ = true;
        return true;
    }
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
            say("A new pane: click signals on the left to show them there", false);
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
            for (const Button& b : layoutUi(ui, ed, eng).buttons)
                if (b.act == Act::AddMath) {
                    ui.editPart = kMathEdit;
                    ui.editKey = "math";
                    host_.showEdit({ b.r.x0, b.r.y0, b.r.x0 + 360, b.r.y1 }, "");
                    say("Type an expression of the signals, such as v(P1)/v(P2), v(P1)*i(R1) or 20*log10(abs(v(P1)))", false);
                }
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
    std::string base = name_.empty() ? std::string("circuit") : name_;
    if (base.size() > 4 && base.compare(base.size() - 4, 4, ".ohm") == 0) base.resize(base.size() - 4);
    const std::string target = host_.askCsv(base + "-" + analysisKeyword(run->type) + ".csv");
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
