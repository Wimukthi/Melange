// src/app/window_float.cpp - the detached panels' windows: the scope (with Bode and Results) and the properties, each in a
// window of its own, owned by the main window (they stay above it and go with it when it is minimised), free to move to
// another monitor.  Each has its own render target and renderer; it draws its panel shifted to its origin (ui.h
// Surface) and passes its mouse and keys on with the panel's offset.  Closing one docks the panel again.  The layout is
// kept between runs in %LOCALAPPDATA%\Melange\layout.txt.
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

Surface surfaceOf(int k) { return k == 0 ? Surface::Scope : Surface::Props; }
float offsetOf(int k) { return k == 0 ? kScopeFloatX : kPropsFloatX; }

/// The file the layout is kept in; empty when there is no local application data folder.
std::filesystem::path layoutFile() {
    PWSTR base = nullptr;
    std::filesystem::path p;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &base))) p = std::filesystem::path(base) / L"Melange" / L"layout.txt";
    CoTaskMemFree(base);
    return p;
}

/// True when a good part of the rectangle is on a monitor that is there now (a second monitor may be gone).
bool onScreen(const SavedLayout::Place& p) {
    if (!p.valid() || p.w < 120 || p.h < 80) return false;
    const RECT r = {p.x, p.y, p.x + p.w, p.y + p.h};
    const HMONITOR m = MonitorFromRect(&r, MONITOR_DEFAULTTONULL);
    if (m == nullptr) return false;
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(m, &mi);
    RECT both = {};
    return IntersectRect(&both, &r, &mi.rcWork) && (both.right - both.left) >= 100 && (both.bottom - both.top) >= 60;
}

SavedLayout::Place placeOf(HWND w) {
    RECT r = {};
    GetWindowRect(w, &r);
    return {r.left, r.top, r.right - r.left, r.bottom - r.top};
}

}  // namespace

LRESULT CALLBACK Window::floatProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        const auto cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    }
    auto* self = reinterpret_cast<Window*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (self == nullptr) return DefWindowProcW(h, msg, wp, lp);
    const int k = h == self->floats_[1].hwnd ? 1 : 0;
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
            mm->ptMinTrackSize.x = static_cast<LONG>((k == 0 ? 360 : 220) * s);
            mm->ptMinTrackSize.y = static_cast<LONG>((k == 0 ? 200 : 240) * s);
            return 0;
        }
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
    for (int k = 0; k < 2; ++k) {
        Float& f = floats_[k];
        const bool want = k == 0 ? app_.ui.scopeFloat : app_.ui.propsFloat;
        if (want && f.hwnd == nullptr) {
            // Its last place, when that is still on a monitor; else beside the main window's middle, at the panel's size.
            const UINT dpi = GetDpiForWindow(hwnd_);
            const float s = static_cast<float>(dpi) / 96.0f;
            SavedLayout::Place p = k == 0 ? saved_.scope : saved_.props;
            if (!onScreen(p)) {
                RECT main = {};
                GetWindowRect(hwnd_, &main);
                RECT rc = {0, 0, static_cast<LONG>((k == 0 ? app_.ui.scopeFW : app_.ui.propsFW) * s),
                           static_cast<LONG>((k == 0 ? app_.ui.scopeFH : app_.ui.propsFH) * s)};
                AdjustWindowRectExForDpi(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
                p.w = rc.right - rc.left;
                p.h = rc.bottom - rc.top;
                p.x = k == 0 ? (main.left + main.right - p.w) / 2 : main.right - p.w - 40;
                p.y = k == 0 ? main.bottom - p.h - 60 : main.top + 120;
            }
            f.hwnd = CreateWindowExW(0, kFloatClass, k == 0 ? L"Scope - Melange" : L"Properties - Melange", WS_OVERLAPPEDWINDOW, p.x, p.y, p.w, p.h,
                                     hwnd_, nullptr, instance_, this);
            if (f.hwnd == nullptr) continue;
            const BOOL dark = TRUE;
            DwmSetWindowAttribute(f.hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
            f.renderer = std::make_unique<Renderer>();
            ShowWindow(f.hwnd, keepLayout_ ? SW_SHOWNORMAL : SW_SHOWNOACTIVATE);   // the picture modes never take the focus
        } else if (!want && f.hwnd != nullptr) {
            (k == 0 ? saved_.scope : saved_.props) = placeOf(f.hwnd);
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

void Window::paintFloat(int k) {
    Float& f = floats_[k];
    if (f.hwnd == nullptr || f.renderer == nullptr || IsIconic(f.hwnd)) return;
    if (f.target == nullptr) {
        RECT rc = {};
        GetClientRect(f.hwnd, &rc);
        const float dpi = static_cast<float>(GetDpiForWindow(f.hwnd));
        const D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_UNKNOWN), dpi, dpi);
        // IMMEDIATELY: only the main window waits for the display, so two windows do not halve the frame rate.
        const D2D1_HWND_RENDER_TARGET_PROPERTIES hprops = D2D1::HwndRenderTargetProperties(
            f.hwnd, D2D1::SizeU(static_cast<UINT>(std::max<LONG>(rc.right, 1)), static_cast<UINT>(std::max<LONG>(rc.bottom, 1))),
            D2D1_PRESENT_OPTIONS_IMMEDIATELY);
        if (factory_ == nullptr || FAILED(factory_->CreateHwndRenderTarget(props, hprops, &f.target))) return;
    }
    const UiLayout l = app_.layout();
    if (!f.renderer->draw(*f.target.Get(), app_.ui, l, app_.ed, app_.eng, app_.bode, app_.runs, surfaceOf(k))) {
        f.renderer->forget();
        f.target.Reset();
    }
}

HWND Window::surfaceWindow(Surface which) const {
    if (which == Surface::Scope && floats_[0].hwnd != nullptr) return floats_[0].hwnd;
    if (which == Surface::Props && floats_[1].hwnd != nullptr) return floats_[1].hwnd;
    return hwnd_;
}

void Window::loadLayout() {
    const std::filesystem::path file = layoutFile();
    if (file.empty()) return;
    std::ifstream in(file, std::ios::binary);
    if (!in) return;
    std::ostringstream text;
    text << in.rdbuf();
    SavedLayout l;
    if (!parseLayout(text.str(), l)) return;
    saved_ = l;
    app_.ui.scopeShare = l.scopeShare;
    app_.ui.scopeFloat = l.scopeFloat && onScreen(l.scope);
    app_.ui.propsFloat = l.propsFloat && onScreen(l.props);
}

bool Window::savedMain(RECT& r, bool& maximized) const {
    if (!onScreen(saved_.main)) return false;
    r = {saved_.main.x, saved_.main.y, saved_.main.x + saved_.main.w, saved_.main.y + saved_.main.h};
    maximized = saved_.maximized;
    return true;
}

void Window::saveLayout() {
    if (hwnd_ == nullptr) return;
    SavedLayout l = saved_;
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
    l.scopeFloat = app_.ui.scopeFloat;
    l.propsFloat = app_.ui.propsFloat;
    if (floats_[0].hwnd != nullptr) l.scope = placeOf(floats_[0].hwnd);
    if (floats_[1].hwnd != nullptr) l.props = placeOf(floats_[1].hwnd);
    const std::filesystem::path file = layoutFile();
    if (file.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << formatLayout(l);
}

}  // namespace ohm
