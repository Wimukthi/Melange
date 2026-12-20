// src/app/app_memory.cpp - a paused scope's memory with the mouse: the wheel over the plot zooms in 1-2-5 steps about
// the time under the mouse, a drag pans, a double click returns to the screen that was shown when it paused.
#include "app_internal.h"

#include <algorithm>
#include <cmath>

namespace ohm {

namespace {

/// The next 1-2-5 step from v (snapped to the nearest first), any size; steps > 0 goes larger.
double step125(double v, int steps) {
    const double e = std::floor(std::log10(v));
    const double m = v / std::pow(10.0, e);
    int i = m < 1.5 ? 0 : m < 3.5 ? 1 : m < 7.5 ? 2 : 3;   // 1, 2, 5, 10
    int idx = static_cast<int>(e) * 3 + i + steps;
    const int dec = idx >= 0 ? idx / 3 : -((-idx + 2) / 3);
    const double mant[] = {1, 2, 5};
    return mant[idx - dec * 3] * std::pow(10.0, dec);
}

}  // namespace

double stepTimeBase(double v, int steps) {
    // The 1-2-5 ladder from 100 ns to 1 s per division; a value off the ladder snaps to its
    // nearest step first.
    static const double kLadder[] = {1e-7, 2e-7, 5e-7, 1e-6, 2e-6, 5e-6, 1e-5, 2e-5, 5e-5, 1e-4,
                                     2e-4, 5e-4, 1e-3, 2e-3, 5e-3, 1e-2, 2e-2, 5e-2, 1e-1, 2e-1,
                                     5e-1, 1e0};
    constexpr int kN = static_cast<int>(sizeof(kLadder) / sizeof(kLadder[0]));
    int idx = 0;
    if (v > 0) {
        double best = 1e300;
        for (int i = 0; i < kN; ++i) {
            const double d = std::abs(std::log(v / kLadder[static_cast<size_t>(i)]));
            if (d < best) {
                best = d;
                idx = i;
            }
        }
    }
    return kLadder[static_cast<size_t>(std::clamp(idx + steps, 0, kN - 1))];
}

void App::setView(double t0, double span) {
    const ScopeCapture& m = ui.memory;
    const double whole = m.end - m.first;
    if (whole <= 0) return;
    // From a fiftieth of the screen it paused at (a slice is about a two-thousandth) to the whole memory.
    span = std::clamp(span, m.span / 50, std::max(whole, m.span));
    t0 = span >= whole ? m.first + (whole - span) / 2 : std::clamp(t0, m.first, m.end - span);
    ui.viewT0 = t0;
    ui.viewSpan = span;
    ui.frozen = curvesOf(m, t0, span);
    dirtyPicture_ = true;
}

bool App::memoryWheel(float x, float y, int steps) {
    if (!ui.scopePaused || ui.memory.probes.empty() || ui.tab != Tab::Scope || steps == 0) return false;
    const UiLayout l = layoutUi(ui, ed, eng);
    if (!l.plot.has(x, y)) return false;
    const double f = std::clamp((x - l.plot.x0) / l.plot.w(), 0.0f, 1.0f);
    const double at = ui.viewT0 + f * ui.viewSpan;                  // stays under the mouse
    const double perDiv = step125(ui.viewSpan / 10, -steps);
    setView(at - f * perDiv * 10, perDiv * 10);
    return true;
}

bool App::memoryDown(MouseButton b, float x, float y) {
    if (b != MouseButton::Left || !ui.scopePaused || ui.memory.probes.empty() || ui.tab != Tab::Scope) return false;
    const UiLayout l = layoutUi(ui, ed, eng);
    if (!l.plot.has(x, y)) return false;
    drag_ = DragKind::ScopePan;
    panFromX_ = x;
    panFromT_ = ui.viewT0;
    return true;
}

void App::memoryMove(float x) {
    const UiLayout l = layoutUi(ui, ed, eng);
    setView(panFromT_ - (x - panFromX_) / l.plot.w() * ui.viewSpan, ui.viewSpan);
}

bool App::scopeDragMove(float x, float y) {
    switch (drag_) {
        case DragKind::Channel: scopeMove(y); return true;
        case DragKind::TrigLevel:
        case DragKind::TrigPos: triggerMove(x, y); return true;
        case DragKind::ScopePan: memoryMove(x); return true;
        case DragKind::ScopeCursor: cursorMove(x, y); return true;
        default: return false;
    }
}

bool App::scopeDragUp() {
    if (drag_ == DragKind::Channel) {
        drag_ = DragKind::None;
        scopeUp();
        return true;
    }
    if (drag_ != DragKind::TrigLevel && drag_ != DragKind::TrigPos && drag_ != DragKind::ScopePan && drag_ != DragKind::ScopeCursor) return false;
    drag_ = DragKind::None;
    ui.trigDrag = 0;
    ui.cursors.drag = 0;
    dirtyPicture_ = true;
    return true;
}

bool App::memoryDouble(float x, float y) {
    if (!ui.scopePaused || ui.memory.probes.empty() || ui.tab != Tab::Scope) return false;
    if (!layoutUi(ui, ed, eng).plot.has(x, y)) return false;
    setView(ui.memory.t0, ui.memory.span);
    return true;
}

}  // namespace ohm
