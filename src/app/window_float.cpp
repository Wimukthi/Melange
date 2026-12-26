// src/app/window_float.cpp - the detached panels' windows: the scope (with Results), the properties and the
// part palette, each in a window of its own, owned by the main window (they stay above it and go with it when it is
// minimised), free to move to another monitor.  Each has its own render target and renderer; it draws its panel
// shifted to its origin (ui_parts.h Surface) and passes its mouse and keys on with the panel's offset.  Closing one
// docks the panel again.  Dragging a panel's header tears it off into its window under the mouse and hands the drag to
// the system's move loop; while a panel's window moves, its window is see-through and the main window shows the drop
// markers; let go on one, the panel docks there.  The layout is kept between runs in Melange.ini.
#include "window.h"

#include "render_internal.h"  // Renderer

#include <shlobj.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace ohm {

namespace {

const wchar_t* kFloatClass = L"MelangeFloat";

/// k: 0 the scope, 1 the properties, 2 the palette, 3 the second tabbed panel.
Surface surfaceOf(int k) { return k == 0 ? Surface::Scope : k == 1 ? Surface::Props : k == 2 ? Surface::Palette : Surface::Tabs; }
int floatOf(Surface p) { return p == Surface::Scope ? 0 : p == Surface::Props ? 1 : p == Surface::Palette ? 2 : 3; }
float offsetOf(int k) { return k == 0 ? kScopeFloatX : k == 1 ? kPropsFloatX : k == 2 ? kPaletteFloatX : kTabsFloatX; }
/// SavedLayout::places is in kPanels order: the palette, the scope, the properties, the second panel.
SavedLayout::Place& placeFor(SavedLayout& l, int k) { return l.places[k == 2 ? 0 : k == 3 ? 3 : k + 1]; }
const wchar_t* titleOf(int k) { return k == 0 ? L"Scope - Melange" : k == 1 ? L"Properties - Melange" : k == 2 ? L"Parts - Melange" : L"Analyses - Melange"; }

}  // namespace

/// True when a good part of the rectangle is on a monitor that is there now (a second monitor may be gone).
bool placeOnScreen(const SavedLayout::Place& p) {
    if (!p.valid() || p.w < 120 || p.h < 80) return false;
    const RECT r = {p.x, p.y, p.x + p.w, p.y + p.h};
    const HMONITOR m = MonitorFromRect(&r, MONITOR_DEFAULTTONULL);
    if (m == nullptr) return false;
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(m, &mi);
    RECT both = {};
    return IntersectRect(&both, &r, &mi.rcWork) && (both.right - both.left) >= 100 && (both.bottom - both.top) >= 60;
}

SavedLayout::Place windowPlace(HWND w) {
    RECT r = {};
    GetWindowRect(w, &r);
    return {r.left, r.top, r.right - r.left, r.bottom - r.top};
}

LRESULT CALLBACK Window::floatProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        const auto cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    }
    auto* self = reinterpret_cast<Window*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (self == nullptr) return DefWindowProcW(h, msg, wp, lp);
    int k = 0;
    for (int i = 0; i < 4; ++i)
        if (h == self->floats_[i].hwnd) k = i;
    return self->floatMessage(k, h, msg, wp, lp);
}

LRESULT Window::floatMessage(int k, HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    Float& f = floats_[k];
    LRESULT r = 0;
    if (inputMessage(hwnd, msg, wp, lp, offsetOf(k), r)) return r;
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(hwnd, &ps);
            paintFloat(k);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_SIZE: {
            if (wp == SIZE_MINIMIZED) return 0;
            const int w = static_cast<short>(LOWORD(lp)), h = static_cast<short>(HIWORD(lp));
            if (f.target != nullptr && w > 0 && h > 0) f.target->Resize(D2D1::SizeU(static_cast<UINT>(w), static_cast<UINT>(h)));
            const float s = static_cast<float>(GetDpiForWindow(hwnd)) / 96.0f;
            if (edit_ != nullptr && GetParent(edit_) == hwnd && GetFocus() == edit_) SetFocus(hwnd);
            app_.resizeSurface(surfaceOf(k), static_cast<float>(w) / s, static_cast<float>(h) / s);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_DPICHANGED: {
            const auto* nr = reinterpret_cast<const RECT*>(lp);
            SetWindowPos(hwnd, nullptr, nr->left, nr->top, nr->right - nr->left, nr->bottom - nr->top, SWP_NOZORDER | SWP_NOACTIVATE);
            f.target.Reset();
            if (f.renderer != nullptr) f.renderer->forget();
            return 0;
        }
        case WM_GETMINMAXINFO: {
            auto* mm = reinterpret_cast<MINMAXINFO*>(lp);
            const float s = static_cast<float>(GetDpiForWindow(hwnd)) / 96.0f;
            mm->ptMinTrackSize.x = static_cast<LONG>((k == 0 || k == 3 ? 360 : k == 1 ? 220 : 150) * s);
            mm->ptMinTrackSize.y = static_cast<LONG>((k == 0 || k == 3 ? 200 : 240) * s);
            return 0;
        }
        case WM_MOVING:
            floatMoved(k, false);
            break;
        case WM_EXITSIZEMOVE:
            floatMoved(k, true);
            break;
        case WM_CLOSE:   // closing the window docks the panel
            app_.detach(surfaceOf(k));
            syncFloats();
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_COMMAND:   // the menu accelerators of the main window are its own; nothing here
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void Window::syncFloats() {
    if (hwnd_ == nullptr) return;
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = floatProc;
        wc.hInstance = instance_;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = static_cast<HICON>(LoadImageW(instance_, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                                 GetSystemMetrics(SM_CYSMICON), LR_SHARED));
        wc.lpszClassName = kFloatClass;
        registered = RegisterClassExW(&wc) != 0;
    }
    for (int k = 0; k < 4; ++k) {
        Float& f = floats_[k];
        const bool want = app_.ui.docks.floating(surfaceOf(k));
        if (want && f.hwnd == nullptr) {
            // Its last place, when that is still on a monitor; else beside the main window's middle, at the panel's size.
            const UINT dpi = GetDpiForWindow(hwnd_);
            const float s = static_cast<float>(dpi) / 96.0f;
            SavedLayout::Place p = placeFor(saved_, k);
            if (!placeOnScreen(p)) {
                RECT main = {};
                GetWindowRect(hwnd_, &main);
                const PanelPlace& pl = app_.ui.docks.of(surfaceOf(k));
                RECT rc = {0, 0, static_cast<LONG>(pl.fw * s), static_cast<LONG>(pl.fh * s)};
                AdjustWindowRectExForDpi(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
                p.w = rc.right - rc.left;
                p.h = rc.bottom - rc.top;
                p.x = k == 0 ? (main.left + main.right - p.w) / 2 : k == 1 || k == 3 ? main.right - p.w - 40 : main.left + 40;
                p.y = k == 0 ? main.bottom - p.h - 60 : k == 3 ? main.top + 200 : main.top + 120;
            }
            f.hwnd = CreateWindowExW(0, kFloatClass, k == 3 && app_.ui.docks.tab2 == Tab::Messages ? L"Messages - Melange" : titleOf(k), WS_OVERLAPPEDWINDOW, p.x, p.y, p.w, p.h,
                                     hwnd_, nullptr, instance_, this);
            if (f.hwnd == nullptr) continue;
            darkTitle(f.hwnd);
            f.renderer = std::make_unique<Renderer>();
            ShowWindow(f.hwnd, keepLayout_ ? SW_SHOWNORMAL : SW_SHOWNOACTIVATE);   // the picture modes never take the focus
        } else if (want && k == 3) {   // the second panel's title: the tab it shows
            const Tab t = app_.ui.docks.tab2;
            const wchar_t* title = t == Tab::Messages ? L"Messages - Melange" : L"Analyses - Melange";
            wchar_t now[64] = {};
            GetWindowTextW(f.hwnd, now, 64);
            if (wcscmp(now, title) != 0) SetWindowTextW(f.hwnd, title);
        } else if (!want && f.hwnd != nullptr) {
            placeFor(saved_, k) = windowPlace(f.hwnd);
            f.moving = false;
            if (edit_ != nullptr && GetParent(edit_) == f.hwnd) {   // the edit box lives on in the main window
                ShowWindow(edit_, SW_HIDE);
                SetParent(edit_, hwnd_);
            }
            const HWND gone = f.hwnd;
            f.hwnd = nullptr;
            f.target.Reset();
            f.renderer.reset();
            DestroyWindow(gone);
            app_.mouseLeave();
        }
    }
}

bool Window::floatTarget(Float& f) {
    if (f.target != nullptr) return true;
    RECT rc = {};
    GetClientRect(f.hwnd, &rc);
    const float dpi = static_cast<float>(GetDpiForWindow(f.hwnd));
    const D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_UNKNOWN), dpi, dpi);
    // IMMEDIATELY: only the main window waits for the display, so two windows do not halve the frame rate.
    const D2D1_HWND_RENDER_TARGET_PROPERTIES hprops = D2D1::HwndRenderTargetProperties(
        f.hwnd, D2D1::SizeU(static_cast<UINT>(std::max<LONG>(rc.right, 1)), static_cast<UINT>(std::max<LONG>(rc.bottom, 1))),
        D2D1_PRESENT_OPTIONS_IMMEDIATELY);
    return factory_ != nullptr && SUCCEEDED(factory_->CreateHwndRenderTarget(props, hprops, &f.target));
}

void Window::paintFloat(int k) {
    Float& f = floats_[k];
    if (f.hwnd == nullptr || f.renderer == nullptr || IsIconic(f.hwnd)) return;
    if (!floatTarget(f)) return;
    Engine::Hold hold(app_.eng);
    const bool second = k == 3;   // the second panel draws while it plays the scope panel
    const UiLayout l = second ? app_.enterSecond() : app_.layout();
    const bool ok = f.renderer->draw(*f.target.Get(), app_.ui, l, app_.ed, app_.eng, app_.runs, second ? Surface::Scope : surfaceOf(k), &hold);
    if (second) app_.leaveSecond();
    if (!ok) {
        f.renderer->forget();
        f.target.Reset();
    }
}

HWND Window::surfaceWindow(Surface which) const {
    if (which == Surface::Main) return hwnd_;
    const HWND w = isDialog(which) ? dialogs_[dialogIndex(which)].hwnd : floats_[floatOf(which)].hwnd;
    return w != nullptr ? w : hwnd_;
}

void Window::dragPanel(Surface p, float gx, float gy) {
    if (p == Surface::Main || hwnd_ == nullptr) return;
    const int k = floatOf(p);
    if (!app_.ui.docks.floating(p)) {
        // Torn off: its window, as big as the panel was, with the point that was grabbed under the mouse.
        app_.dock(p, Dock::Float);
        const UINT dpi = GetDpiForWindow(hwnd_);
        const float s = static_cast<float>(dpi) / 96.0f;
        const PanelPlace& pl = app_.ui.docks.of(p);
        RECT rc = {0, 0, static_cast<LONG>(pl.fw * s), static_cast<LONG>(pl.fh * s)};
        AdjustWindowRectExForDpi(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
        POINT c = {};
        GetCursorPos(&c);
        placeFor(saved_, k) = {c.x - static_cast<int>(gx * s) + rc.left, c.y - static_cast<int>(gy * s) + rc.top, rc.right - rc.left, rc.bottom - rc.top};
        syncFloats();
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
    PostMessageW(hwnd_, kPanelMove, static_cast<WPARAM>(k), 0);   // after the App has finished with this mouse message
}

void Window::placePanel(Surface p, float x, float y) {
    if (p == Surface::Main || hwnd_ == nullptr) return;
    const int k = floatOf(p);
    const UINT dpi = GetDpiForWindow(hwnd_);
    const float s = static_cast<float>(dpi) / 96.0f;
    const PanelPlace& pl = app_.ui.docks.of(p);
    RECT rc = {0, 0, static_cast<LONG>(pl.fw * s), static_cast<LONG>(pl.fh * s)};
    AdjustWindowRectExForDpi(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
    POINT c = {static_cast<LONG>(x * s), static_cast<LONG>(y * s)};
    ClientToScreen(hwnd_, &c);
    placeFor(saved_, k) = {c.x + rc.left, c.y + rc.top, rc.right - rc.left, rc.bottom - rc.top};
    if (floats_[k].hwnd != nullptr) SetWindowPos(floats_[k].hwnd, nullptr, c.x + rc.left, c.y + rc.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
}

bool Window::mouseInMain(float& x, float& y) {
    POINT c = {};
    if (hwnd_ == nullptr || !GetCursorPos(&c) || !ScreenToClient(hwnd_, &c)) return false;
    const float s = static_cast<float>(GetDpiForWindow(hwnd_)) / 96.0f;
    x = static_cast<float>(c.x) / s;
    y = static_cast<float>(c.y) / s;
    return true;
}

void Window::panelMessage(UINT msg, int k) {
    if (k < 0 || k > 3) return;
    Float& f = floats_[k];
    if (msg == kPanelDrop) {
        app_.dockDrop();
        syncFloats();
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    if (f.hwnd == nullptr || (GetKeyState(VK_LBUTTON) & 0x8000) == 0) return;   // already let go: the window stays where it is
    // The window that had the press lets the mouse go, and the system moves the panel's window until the button is up.
    if (GetCapture() != nullptr) {
        selfReleased_ = true;
        ReleaseCapture();
        selfReleased_ = false;
    }
    POINT c = {};
    GetCursorPos(&c);
    SendMessageW(f.hwnd, WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM(c.x, c.y));
}

bool Window::floatMoved(int k, bool done, const POINT* at) {
    Float& f = floats_[k];
    if (f.hwnd == nullptr) return false;
    const LONG_PTR ex = GetWindowLongPtrW(f.hwnd, GWL_EXSTYLE);
    if (done) {
        if (!f.moving) return false;
        f.moving = false;
        SetWindowLongPtrW(f.hwnd, GWL_EXSTYLE, ex & ~static_cast<LONG_PTR>(WS_EX_LAYERED));
        RedrawWindow(f.hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
        PostMessageW(hwnd_, kPanelDrop, static_cast<WPARAM>(k), 0);   // not inside the window's own message: docking destroys it
        return true;
    }
    if (!f.moving) {   // see-through while it moves, so that the markers below it show
        f.moving = true;
        SetWindowLongPtrW(f.hwnd, GWL_EXSTYLE, ex | WS_EX_LAYERED);
        SetLayeredWindowAttributes(f.hwnd, 0, 110, LWA_ALPHA);
    }
    POINT c = {};
    if (at != nullptr) c = *at;
    else GetCursorPos(&c);
    ScreenToClient(hwnd_, &c);
    const float s = dpiScale();
    app_.dockHover(surfaceOf(k), static_cast<float>(c.x) / s, static_cast<float>(c.y) / s);
    InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
}

void Window::takeLayout(const std::string& text) {
    SavedLayout l;
    if (!parseLayout(text, l)) return;
    saved_ = l;
    app_.ui.scopeShare = l.scopeShare;
    app_.ui.docks.moved = l.docks.moved;
    app_.ui.docks.tab2 = l.docks.tab2;
    for (int k = 0; k < 4; ++k) {   // a window that was on a monitor that is gone now docks
        PanelPlace& pl = app_.ui.docks.of(surfaceOf(k));
        const PanelPlace fw = pl;
        pl = l.docks.of(surfaceOf(k));
        pl.fw = fw.fw;
        pl.fh = fw.fh;
        if (pl.side == Dock::Float && !placeOnScreen(placeFor(saved_, k))) pl.side = pl.home;
    }
}

bool Window::savedMain(RECT& r, bool& maximized) const {
    if (!placeOnScreen(saved_.main)) return false;
    r = {saved_.main.x, saved_.main.y, saved_.main.x + saved_.main.w, saved_.main.y + saved_.main.h};
    maximized = saved_.maximized;
    return true;
}

SavedLayout Window::layoutNow() const {
    SavedLayout l = saved_;
    if (hwnd_ == nullptr) return l;
    WINDOWPLACEMENT wp = {sizeof(wp)};
    if (GetWindowPlacement(hwnd_, &wp)) {
        // The restored place, in workspace coordinates; the work area's corner makes them screen coordinates.
        const RECT& n = wp.rcNormalPosition;
        MONITORINFO mi = {sizeof(mi)};
        GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
        const int dx = mi.rcWork.left - mi.rcMonitor.left, dy = mi.rcWork.top - mi.rcMonitor.top;
        l.main = {n.left + dx, n.top + dy, n.right - n.left, n.bottom - n.top};
        l.maximized = wp.showCmd == SW_SHOWMAXIMIZED || IsZoomed(hwnd_);
    }
    l.scopeShare = app_.ui.scopeShare;
    l.docks = app_.ui.docks;
    for (int k = 0; k < 4; ++k)
        if (floats_[k].hwnd != nullptr) placeFor(l, k) = windowPlace(floats_[k].hwnd);
    for (int k = 0; k < kDialogCount; ++k)
        if (dialogs_[k].hwnd != nullptr) l.dialogs[k] = windowPlace(dialogs_[k].hwnd);
    return l;
}

}  // namespace ohm
