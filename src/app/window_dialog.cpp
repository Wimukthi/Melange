// src/app/window_dialog.cpp - the dialogs' windows (dialogs.h): ordinary windows with the system's title bar, owned by the main
// window, moved, resized and left open beside it like any other.  Each has its render target and renderer; it draws its
// dialog shifted to its origin and passes its mouse and keys on with the dialog's offset (surfaces.h).  Where each was is
// kept in Melange.ini.
#include "window.h"

#include "app_internal.h"
#include "dialogs.h"
#include "render_internal.h"  // Renderer, wide()

#include <algorithm>
#include <cmath>

namespace ohm {

namespace {

const wchar_t* kDialogClass = L"MelangeDialog";

DWORD styleOf(const DialogPlace& p) {
    const bool fixed = p.w == p.minW && p.h == p.minH;
    return WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN | (fixed ? 0 : WS_THICKFRAME | WS_MAXIMIZEBOX);
}

bool fixedSize(HWND h) { return (GetWindowLongPtrW(h, GWL_STYLE) & WS_THICKFRAME) == 0; }

}  // namespace

LRESULT CALLBACK Window::dialogProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    auto* self = reinterpret_cast<Window*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (self != nullptr)
        for (int k = 0; k < kDialogCount; ++k)
            if (h == self->dialogs_[k].hwnd) return self->dialogMessage(kDialogs[k], h, msg, wp, lp);
    return DefWindowProcW(h, msg, wp, lp);   // also while it is being made
}

LRESULT Window::dialogMessage(Surface d, HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    Float& f = dialogs_[dialogIndex(d)];
    LRESULT r = 0;
    if (inputMessage(h, msg, wp, lp, dialogX(d), r)) return r;
    const float s = static_cast<float>(GetDpiForWindow(h)) / 96.0f;
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(h, &ps);
            paintDialog(d);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_SIZE:
            if (wp == SIZE_MINIMIZED || LOWORD(lp) == 0 || HIWORD(lp) == 0) return 0;
            if (f.target != nullptr) f.target->Resize(D2D1::SizeU(LOWORD(lp), HIWORD(lp)));
            for (const HWND box : { edit_, text_ })   // what it belongs to moves: finish typing
                if (box != nullptr && GetParent(box) == h && GetFocus() == box) SetFocus(h);
            app_.resizeSurface(d, static_cast<float>(LOWORD(lp)) / s, static_cast<float>(HIWORD(lp)) / s);
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_DPICHANGED: {
            const auto* n = reinterpret_cast<const RECT*>(lp);
            SetWindowPos(h, nullptr, n->left, n->top, n->right - n->left, n->bottom - n->top, SWP_NOZORDER | SWP_NOACTIVATE);
            f.target.Reset();
            if (f.renderer != nullptr) f.renderer->forget();
            return 0;
        }
        case WM_GETMINMAXINFO: {
            const DialogPlace& p = app_.ui.dialogs.of(d);
            RECT rc = { 0, 0, static_cast<LONG>(p.minW * s), static_cast<LONG>(p.minH * s) };
            AdjustWindowRectExForDpi(&rc, static_cast<DWORD>(GetWindowLongPtrW(h, GWL_STYLE)), FALSE, 0, GetDpiForWindow(h));
            reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize = { rc.right - rc.left, rc.bottom - rc.top };
            return 0;
        }
        case WM_CLOSE:   // the window itself goes with the next frame
            FrameDesk::closeDialog(app_, d);
            PostMessageW(hwnd_, WM_NULL, 0, 0);
            return 0;
        default: return DefWindowProcW(h, msg, wp, lp);
    }
}

/// Opens the windows of the dialogs that are open and, unless `openOnly`, closes the others'.
void Window::syncDialogs(bool openOnly) {
    if (hwnd_ == nullptr) return;
    for (const Surface d : kDialogs) {
        const int k = dialogIndex(d);
        Float& f = dialogs_[k];
        const bool want = dialogOpen(app_.ui, app_.ed, d);
        if (want && f.hwnd == nullptr && !makeDialog(d)) {
            FrameDesk::closeDialog(app_, d);
            app_.note(LogEntry::Kind::Error, "Window", "The window \"" + dialogTitle(app_.ui, app_.ed, d) + "\" could not be opened");
        } else if (want) {
            const std::wstring title = wide(dialogTitle(app_.ui, app_.ed, d));
            if (title != dialogTitles_[k]) SetWindowTextW(f.hwnd, (dialogTitles_[k] = title).c_str());
            if (const int asked = app_.ui.dialogs.of(d).asked; asked != dialogAsked_[k]) {   // opened, or asked for again
                dialogAsked_[k] = asked;
                app_.ui.dialogs.dirty = true;
                if (!IsWindowVisible(hwnd_)) continue;   // the hidden window of the tests stays hidden
                ShowWindow(f.hwnd, keepLayout_ ? (IsIconic(f.hwnd) ? SW_RESTORE : SW_SHOW) : SW_SHOWNOACTIVATE);
                if (keepLayout_) SetForegroundWindow(f.hwnd), SetFocus(f.hwnd);
            }
        } else if (f.hwnd != nullptr && !openOnly) {
            saved_.dialogs[k] = windowPlace(f.hwnd);
            const bool had = GetForegroundWindow() == f.hwnd;
            for (const HWND box : { edit_, text_ })   // the text boxes live on in the main window
                if (box != nullptr && GetParent(box) == f.hwnd) ShowWindow(box, SW_HIDE), SetParent(box, hwnd_);
            const HWND gone = f.hwnd;
            f.hwnd = nullptr;
            f.target.Reset();
            f.renderer.reset();
            dialogTitles_[k].clear();
            if (had) SetForegroundWindow(surfaceWindow(app_.ui.dialogs.active));
            DestroyWindow(gone);
        }
    }
}

bool Window::makeDialog(Surface d) {
    static const bool registered = [this] {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof wc;
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = dialogProc;
        wc.hInstance = instance_;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = static_cast<HICON>(LoadImageW(instance_, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
        wc.lpszClassName = kDialogClass;
        return RegisterClassExW(&wc) != 0;
    }();
    if (!registered) return false;
    const int k = dialogIndex(d);
    Float& f = dialogs_[k];
    const DialogPlace& p = app_.ui.dialogs.of(d);
    const DWORD style = styleOf(p);
    // As large as it was, in the middle of the main window; where it was, when that is still on a monitor.
    const UINT dpi = GetDpiForWindow(hwnd_);
    const float s = static_cast<float>(dpi) / 96.0f;
    RECT rc = { 0, 0, std::lround(p.w * s), std::lround(p.h * s) }, main = {};
    AdjustWindowRectExForDpi(&rc, style, FALSE, 0, dpi);
    GetWindowRect(hwnd_, &main);
    MONITORINFO mi = { sizeof mi };
    GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
    LONG w = std::min(rc.right - rc.left, mi.rcWork.right - mi.rcWork.left), h = std::min(rc.bottom - rc.top, mi.rcWork.bottom - mi.rcWork.top);
    LONG x = std::clamp((main.left + main.right - w) / 2, mi.rcWork.left, mi.rcWork.right - w), y = std::clamp((main.top + main.bottom - h) / 2, mi.rcWork.top, mi.rcWork.bottom - h);
    const SavedLayout::Place& last = saved_.dialogs[k];
    const bool again = keepLayout_ && placeOnScreen(last);
    if (again) {
        x = last.x, y = last.y;
        if ((style & WS_THICKFRAME) != 0) w = last.w, h = last.h;
    }
    f.hwnd = CreateWindowExW(0, kDialogClass, L"Melange", style, x, y, w, h, hwnd_, nullptr, instance_, this);
    if (f.hwnd == nullptr) return false;
    if (const UINT there = GetDpiForWindow(f.hwnd); there != dpi && (!again || fixedSize(f.hwnd))) {   // another monitor's scale
        const float q = static_cast<float>(there) / 96.0f;
        RECT o = { 0, 0, std::lround(p.w * q), std::lround(p.h * q) };
        AdjustWindowRectExForDpi(&o, style, FALSE, 0, there);
        SetWindowPos(f.hwnd, nullptr, 0, 0, o.right - o.left, o.bottom - o.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    darkTitle(f.hwnd);
    f.renderer = std::make_unique<Renderer>();
    dialogAsked_[k] = -1;
    RECT c = {};
    GetClientRect(f.hwnd, &c);
    const float now = static_cast<float>(GetDpiForWindow(f.hwnd)) / 96.0f;
    app_.resizeSurface(d, static_cast<float>(c.right) / now, static_cast<float>(c.bottom) / now);
    return true;
}

void Window::paintDialog(Surface d) {
    Float& f = dialogs_[dialogIndex(d)];
    if (f.hwnd == nullptr || f.renderer == nullptr || IsIconic(f.hwnd) || !floatTarget(f)) return;
    Engine::Hold hold(app_.eng);
    if (!f.renderer->draw(*f.target.Get(), app_.ui, UiLayout{}, app_.ed, app_.eng, app_.runs, d, &hold)) {
        f.renderer->forget();
        f.target.Reset();
        InvalidateRect(f.hwnd, nullptr, FALSE);
    }
}

void Window::dialogFrame() {
    syncDialogs(false);
    if (app_.ui.dialogs.toMain) {   // a part was taken in the explorer: Esc and Ctrl+R are the drawing's now
        app_.ui.dialogs.toMain = false;
        if (keepLayout_ && IsWindowVisible(hwnd_)) SetForegroundWindow(hwnd_), SetFocus(hwnd_);
    }
    if (!app_.ui.dialogs.dirty) return;
    app_.ui.dialogs.dirty = false;
    for (const Surface d : kDialogs) paintDialog(d);
}

const wchar_t* Window::smokeDialogs() {
    const auto pump = [&] {
        for (int k = 0; k < 2; ++k) {
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) TranslateMessage(&msg), DispatchMessageW(&msg);
            app_.tick(0.03);
            dialogFrame();
        }
    };
    app_.ed.load(Schematic{});
    app_.ed.selectPart(app_.ed.place(Part::Type::Component, "V", { 0, 0 }, 0));
    app_.character('/');
    app_.openGallery("");
    FrameDesk::newComponent(app_, "");
    app_.openSettings();
    app_.openAbout();
    FrameDesk::openExplorer(app_, "");
    app_.command(Act::EditSource);
    pump();
    for (const Surface d : kDialogs) {   // all of them at once
        const Float& f = dialogs_[dialogIndex(d)];
        if (f.hwnd == nullptr || f.target == nullptr) return L"a dialog's window did not open and draw";
        if (GetWindowTextLengthW(f.hwnd) == 0) return L"a dialog's window has no title";
        SetWindowPos(f.hwnd, nullptr, 40, 40, 2000, 1500, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    const Rc size = surfaceRect(app_.ui, Surface::Settings);
    RECT rc = {};
    GetClientRect(dialogs_[dialogIndex(Surface::Settings)].hwnd, &rc);
    if (std::abs(size.w() * dpiScale() - static_cast<float>(rc.right)) > 2) return L"a dialog does not follow its window's size";
    PostMessageW(dialogs_[dialogIndex(Surface::Find)].hwnd, WM_CHAR, L'z', 0);
    PostMessageW(hwnd_, WM_KEYDOWN, 'W', static_cast<LPARAM>(1) << 16);   // the main window works beside them
    pump();
    if (app_.ui.finder.text != "z" || app_.ui.mode != Mode::Wire) return L"the keys do not go to the window they were typed in";
    for (const Surface d : kDialogs) SendMessageW(dialogs_[dialogIndex(d)].hwnd, WM_CLOSE, 0, 0);
    pump();
    for (const Surface d : kDialogs)
        if (dialogs_[dialogIndex(d)].hwnd != nullptr || dialogOpen(app_.ui, app_.ed, d)) return L"a dialog's window did not close";
    return nullptr;
}

Window::Modal::Modal(Window& w) {
    w.syncDialogs(false);   // one that is closed must not own the box: it would take the box along
    const HWND front = GetActiveWindow();
    owner = w.hwnd_;
    std::vector<HWND> all = { w.hwnd_ };
    for (const Float& f : w.floats_) all.push_back(f.hwnd);
    for (const Float& f : w.dialogs_) all.push_back(f.hwnd);
    for (const HWND h : all)
        if (h != nullptr && h == front) owner = h;
    for (const HWND h : all)
        if (h != nullptr && h != owner && IsWindowEnabled(h)) EnableWindow(h, FALSE), off_.push_back(h);
}

Window::Modal::~Modal() {
    for (const HWND h : off_) EnableWindow(h, TRUE);
}

}  // namespace ohm
