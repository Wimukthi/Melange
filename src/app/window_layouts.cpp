// src/app/window_layouts.cpp - View > Layout: the layouts beside the program and the person's own (layouts.h), the
// panels' windows put on the monitors that are there, and saving one.  Melange never deletes a file: a
// layout goes when its file does.
#include "window.h"

#include "app_internal.h"
#include "render_internal.h"  // wide()

#include <algorithm>

namespace ohm {

namespace {

BOOL CALLBACK addMonitor(HMONITOR m, HDC, LPRECT, LPARAM to) {
    reinterpret_cast<std::vector<HMONITOR>*>(to)->push_back(m);
    return TRUE;
}

/// The window's frame as it looks: Windows adds an invisible border around it.
RECT seenRect(HWND w) {
    RECT r = {};
    if (FAILED(DwmGetWindowAttribute(w, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r))) || r.right <= r.left) GetWindowRect(w, &r);
    return r;
}

/// Moves a window so that what is seen of it fills p.
void fillPlace(HWND w, const ScreenRect& p) {
    if (IsZoomed(w) || IsIconic(w)) ShowWindow(w, SW_SHOWNOACTIVATE);
    for (int i = 0; i < 2; ++i) {   // twice: on a monitor of another scaling Windows resizes it after the first
        RECT all = {};
        GetWindowRect(w, &all);
        const RECT seen = seenRect(w);
        const int l = seen.left - all.left, t = seen.top - all.top, r = all.right - seen.right, b = all.bottom - seen.bottom;
        SetWindowPos(w, nullptr, p.x - l, p.y - t, p.w + l + r, p.h + t + b, SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

constexpr int kMostLayouts = 50;
constexpr Surface kFloats[4] = {Surface::Scope, Surface::Props, Surface::Palette, Surface::Tabs};   // floats_

}  // namespace

std::vector<ScreenRect> Window::monitors() const {
    std::vector<HMONITOR> all;
    EnumDisplayMonitors(nullptr, nullptr, addMonitor, reinterpret_cast<LPARAM>(&all));
    const HMONITOR mine = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
    std::vector<ScreenRect> out;
    ScreenRect first;
    for (const HMONITOR m : all) {
        MONITORINFO mi = {sizeof(mi)};
        if (!GetMonitorInfoW(m, &mi)) continue;
        const RECT& w = mi.rcWork;
        const ScreenRect r = {w.left, w.top, w.right - w.left, w.bottom - w.top};
        if (m == mine) first = r;
        else out.push_back(r);
    }
    std::sort(out.begin(), out.end(), [](const ScreenRect& a, const ScreenRect& b) { return a.x != b.x ? a.x < b.x : a.y < b.y; });
    out.insert(out.begin(), first);
    return out;
}

HMENU Window::layoutsMenu() const {
    const HMENU m = CreatePopupMenu();
    bool own = false;
    for (size_t i = 0; i < layouts_.size() && i < kMostLayouts; ++i) {
        const NamedLayout& n = layouts_[i];
        if (n.own() && !own && i > 0) AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        own = own || n.own();
        AppendMenuW(m, MF_STRING, kCmdLayout0 + static_cast<int>(i), wide(n.about.empty() ? n.name : n.name + "\t" + n.about).c_str());
    }
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, kCmdSaveLayout, L"Save this layout\u2026\tthe panels as they are now");
    return m;
}

void Window::applyLayout(const NamedLayout& n) {
    int missing = 0;
    const SavedLayout l = placedOn(n, monitors(), missing);
    for (int k = 0; k < 4; ++k)
        if (l.docks.floating(kFloats[k])) saved_.places[k == 2 ? 0 : k == 3 ? 3 : k + 1] = l.places[k == 2 ? 0 : k == 3 ? 3 : k + 1];
    FrameDesk::arrange(app_, l.docks, l.scopeShare);
    syncFloats();
    for (int k = 0; k < 4; ++k)
        if (floats_[k].hwnd != nullptr) fillPlace(floats_[k].hwnd, l.places[k == 2 ? 0 : k == 3 ? 3 : k + 1]);
    if (IsWindowVisible(hwnd_) && GetActiveWindow() != nullptr) SetActiveWindow(hwnd_);
    FrameDesk::tell(app_, "Layout: " + n.name + (missing > 0 ? ". It needs another monitor, so its panels are docked here." : ". View > Layout > Standard puts everything back."));
    InvalidateRect(hwnd_, nullptr, FALSE);
}

bool Window::layoutCommand(int id) {
    if (id == kCmdSaveLayout) {
        FrameDesk::nameLayout(app_);
        return true;
    }
    if (id < kCmdLayout0 || id >= kCmdLayout0 + kMostLayouts) return false;
    const size_t i = static_cast<size_t>(id - kCmdLayout0);
    if (i < layouts_.size()) applyLayout(NamedLayout(layouts_[i]));
    return true;
}

std::string Window::saveLayout(const std::string& name) {
    if (const std::string wrong = layoutNameError(name, layouts_); !wrong.empty()) return wrong;
    NamedLayout n;
    n.name = name;
    n.layout = layoutNow();
    const std::vector<ScreenRect> screens = monitors();
    for (int k = 0; k < 4; ++k)
        if (floats_[k].hwnd != nullptr) {
            WINDOWPLACEMENT wp = {sizeof(wp)};
            RECT r = seenRect(floats_[k].hwnd);
            if (IsIconic(floats_[k].hwnd) && GetWindowPlacement(floats_[k].hwnd, &wp)) r = wp.rcNormalPosition;
            n.on.push_back(placeAsOn(kFloats[k], {r.left, r.top, r.right - r.left, r.bottom - r.top}, screens));
        }
    if (!writeOwn(L"layouts", name, formatNamed(n))) return "Cannot write the layout's file";
    loadLayouts();
    rebuildMenu();
    for (const NamedLayout& l : layouts_)   // where it is, to copy or delete it
        if (l.name == name) app_.note(LogEntry::Kind::Info, "File", "The layout " + name + " is in " + l.path);
    return {};
}

}  // namespace ohm
