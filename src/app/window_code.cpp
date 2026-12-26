// src/app/window_code.cpp - the window of the program editor (code_editor.h), owned by the main window: it opens and
// closes as the App says, passes its keys and mouse on and draws the editor whenever something in it changed.
#include "window.h"

#include "beside.h"
#include "render_internal.h"
#include "../core/sch_code.h"
#include "../core/sch_sketch.h"

#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <filesystem>

namespace ohm {

struct CodeWindow {
    HWND hwnd = nullptr;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> target;
    StyleCache sc;
    int opened = 0;              ///< CodeEditor::opened as it was last brought to the front
    std::wstring title;
    WINDOWPLACEMENT last = {};   ///< where it was when it was closed
};

namespace {

/// The editor's code of a key, -1: none.
int codeKeyOf(int vk) {
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return vk;
    switch (vk) {
        case VK_ESCAPE: return App::kEscape;
        case VK_RETURN: return App::kEnter;
        case VK_SPACE: return App::kSpace;
        case VK_DELETE: return App::kDelete;
        case VK_BACK: return App::kBackspace;
        case VK_LEFT: return App::kLeft;
        case VK_RIGHT: return App::kRight;
        case VK_UP: return App::kUp;
        case VK_DOWN: return App::kDown;
        case VK_OEM_PLUS:
        case VK_ADD: return App::kPlus;
        case VK_OEM_MINUS:
        case VK_SUBTRACT: return App::kMinus;
        case VK_TAB: return App::kTab;
        case VK_F5: return App::kF5;
        case VK_HOME: return kCodeHome;
        case VK_END: return kCodeEnd;
        case VK_PRIOR: return kCodePageUp;
        case VK_NEXT: return kCodePageDown;
        case VK_F3: return kCodeF3;
        case VK_F8: return kCodeF8;
        case VK_DIVIDE: return kCodeSlash;
        default: break;
    }
    // The key that types a / on this keyboard, wherever it is (Shift+7 on a German one).
    return (MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_CHAR) & 0xFFFF) == '/' ? static_cast<int>(kCodeSlash) : -1;
}

}  // namespace

HWND Window::codeOwner(HWND otherwise) const { return code_ != nullptr && code_->hwnd != nullptr ? code_->hwnd : otherwise; }

void Window::loadCode() {
    std::vector<std::string> folders = { besideProgram("lib/Code") }, warnings;
    PWSTR docs = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs))) {
        const std::u8string u = (std::filesystem::path(docs) / L"Melange" / L"Code").u8string();
        folders.emplace_back(u.begin(), u.end());
    }
    CoTaskMemFree(docs);
    readCodeSamples(folders, warnings);
    for (const std::string& w : warnings) app_.note(LogEntry::Kind::Warning, "Program", w);
}

LRESULT CALLBACK Window::codeProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    auto* self = reinterpret_cast<Window*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    return self == nullptr || self->code_ == nullptr ? DefWindowProcW(h, msg, wp, lp) : self->codeMessage(h, msg, wp, lp);
}

LRESULT Window::codeMessage(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    const float s = static_cast<float>(GetDpiForWindow(h)) / 96.0f;
    const float x = static_cast<float>(static_cast<short>(LOWORD(lp))) / s, y = static_cast<float>(static_cast<short>(HIWORD(lp))) / s;
    CodeEditor& e = app_.ui.code;
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(h, &ps);
            paintCode();
            EndPaint(h, &ps);
            return 0;
        }
        case WM_SIZE:
            if (wp == SIZE_MINIMIZED) return 0;
            if (code_->target != nullptr && LOWORD(lp) > 0 && HIWORD(lp) > 0) code_->target->Resize(D2D1::SizeU(LOWORD(lp), HIWORD(lp)));
            CodeDesk::resize(app_, static_cast<float>(LOWORD(lp)) / s, static_cast<float>(HIWORD(lp)) / s);
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_DPICHANGED: {
            const auto* r = reinterpret_cast<const RECT*>(lp);
            SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
            code_->target.Reset();
            code_->sc.forget();
            return 0;
        }
        case WM_GETMINMAXINFO: {
            auto* mm = reinterpret_cast<MINMAXINFO*>(lp);
            mm->ptMinTrackSize = { static_cast<LONG>(640 * s), static_cast<LONG>(360 * s) };
            return 0;
        }
        case WM_SETCURSOR:
            if (LOWORD(lp) != HTCLIENT) break;
            SetCursor(LoadCursorW(nullptr, CodeDesk::overText(app_) ? IDC_IBEAM : IDC_ARROW));
            return TRUE;
        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT t = { sizeof(t), TME_LEAVE, h, 0 };
            TrackMouseEvent(&t);
            CodeDesk::move(app_, x, y);
            return 0;
        }
        case WM_MOUSELEAVE:
            CodeDesk::move(app_, -1, -1);
            return 0;
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDOWN:
            SetFocus(h);
            SetCapture(h);
            CodeDesk::down(app_, msg == WM_RBUTTONDOWN ? MouseButton::Right : MouseButton::Left, x, y, mods(), msg == WM_LBUTTONDBLCLK);
            return 0;
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
            ReleaseCapture();
            CodeDesk::up(app_);
            return 0;
        case WM_CAPTURECHANGED:
            CodeDesk::up(app_);
            return 0;
        case WM_MOUSEWHEEL: {
            POINT at = { static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
            ScreenToClient(h, &at);
            CodeDesk::wheel(app_, static_cast<float>(at.x) / s, static_cast<float>(at.y) / s, static_cast<short>(HIWORD(wp)) / static_cast<double>(WHEEL_DELTA), mods());
            return 0;
        }
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN: {
            const int k = codeKeyOf(static_cast<int>(wp));
            const bool alt = msg == WM_SYSKEYDOWN;
            if (alt && k != App::kUp && k != App::kDown) break;   // Alt+F4 and the like stay with Windows
            if (k >= 0) (void)CodeDesk::key(app_, k, mods(), alt);
            return 0;
        }
        case WM_DROPFILES: {
            const std::string path = dropped(wp);
            if (isSketch(path)) (void)CodeDesk::openSketch(app_, path);
            else CodeDesk::say(e, "Drop a sketch here: a file that ends in .ino, .c or .cpp", true);
            return 0;
        }
        case WM_CHAR:
            CodeDesk::character(app_, static_cast<unsigned>(wp));
            return 0;
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            e.list = false;
            e.dirty = true;
            return 0;
        case WM_CLOSE:   // its text goes to the chip; the window itself goes in codeFrame
            CodeDesk::close(app_);
            PostMessageW(hwnd_, WM_NULL, 0, 0);
            return 0;
        default: break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void Window::paintCode() {
    CodeEditor& e = app_.ui.code;
    if (code_ == nullptr || code_->hwnd == nullptr || !e.open || IsIconic(code_->hwnd)) return;
    if (code_->target == nullptr) {
        if (factory_ == nullptr) return;
        RECT rc = {};
        GetClientRect(code_->hwnd, &rc);
        const float dpi = static_cast<float>(GetDpiForWindow(code_->hwnd));
        const D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_UNKNOWN), dpi, dpi);
        const D2D1_SIZE_U size = D2D1::SizeU(static_cast<UINT>(std::max<LONG>(rc.right, 1)), static_cast<UINT>(std::max<LONG>(rc.bottom, 1)));
        if (FAILED(factory_->CreateHwndRenderTarget(props, D2D1::HwndRenderTargetProperties(code_->hwnd, size, D2D1_PRESENT_OPTIONS_IMMEDIATELY), &code_->target))) return;
    }
    code_->target->BeginDraw();
    drawCode(*code_->target.Get(), code_->sc, e);
    if (FAILED(code_->target->EndDraw())) {   // lost: made anew with the next picture
        code_->sc.forget();
        code_->target.Reset();
    } else {
        e.dirty = false;
    }
}

void Window::codeFrame(double wall) {
    CodeEditor& e = app_.ui.code;
    if (!e.open && (code_ == nullptr || code_->hwnd == nullptr)) return;
    const bool redraw = CodeDesk::tick(app_, std::min(wall, 0.2));
    if (code_ == nullptr) code_ = std::make_shared<CodeWindow>();
    CodeWindow& c = *code_;
    if (!e.open) {
        c.last.length = sizeof c.last;
        GetWindowPlacement(c.hwnd, &c.last);
        const HWND gone = c.hwnd;
        c.hwnd = nullptr;
        c.target.Reset();
        c.sc.forget();
        c.title.clear();
        DestroyWindow(gone);
        if (keepLayout_) SetForegroundWindow(hwnd_);
        return;
    }
    if (c.hwnd == nullptr) {
        static const bool registered = [this] {
            WNDCLASSEXW wc = {};
            wc.cbSize = sizeof wc;
            wc.style = CS_DBLCLKS;
            wc.lpfnWndProc = codeProc;
            wc.hInstance = instance_;
            wc.hCursor = LoadCursorW(nullptr, IDC_IBEAM);
            wc.hIcon = static_cast<HICON>(LoadImageW(instance_, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
            wc.lpszClassName = L"MelangeCode";
            return RegisterClassExW(&wc) != 0;
        }();
        const UINT dpi = GetDpiForWindow(hwnd_);
        const float s = static_cast<float>(dpi) / 96.0f;
        RECT rc = { 0, 0, static_cast<LONG>(e.w * s), static_cast<LONG>(e.h * s) }, main = {};
        AdjustWindowRectExForDpi(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
        GetWindowRect(hwnd_, &main);
        MONITORINFO mi = { sizeof mi };
        GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
        const LONG w = std::min(rc.right - rc.left, mi.rcWork.right - mi.rcWork.left), h = std::min(rc.bottom - rc.top, mi.rcWork.bottom - mi.rcWork.top);
        const LONG x = std::clamp((main.left + main.right - w) / 2, mi.rcWork.left, mi.rcWork.right - w), y = std::clamp((main.top + main.bottom - h) / 2, mi.rcWork.top, mi.rcWork.bottom - h);
        if (registered) c.hwnd = CreateWindowExW(0, L"MelangeCode", L"Program - Melange", WS_OVERLAPPEDWINDOW, x, y, w, h, hwnd_, nullptr, instance_, this);
        if (c.hwnd == nullptr) {
            e.open = false;
            return app_.note(LogEntry::Kind::Error, "Program", "The window of the program editor could not be opened");
        }
        if (c.last.length != 0) c.last.showCmd = SW_HIDE, SetWindowPlacement(c.hwnd, &c.last);
        darkTitle(c.hwnd);
        DragAcceptFiles(c.hwnd, TRUE);   // sketches
    }
    const std::wstring title = wide(e.id + ": program of the " + e.chipName + (e.changed() ? " *" : "") + " - Melange");
    if (title != c.title) SetWindowTextW(c.hwnd, (c.title = title).c_str());
    if (c.opened != e.opened) {   // opened, or asked for again
        c.opened = e.opened;
        if (IsIconic(c.hwnd)) ShowWindow(c.hwnd, SW_RESTORE);
        if (IsWindowVisible(hwnd_)) ShowWindow(c.hwnd, keepLayout_ ? SW_SHOW : SW_SHOWNOACTIVATE);   // the hidden window of the tests stays hidden
        if (keepLayout_) SetForegroundWindow(c.hwnd), SetFocus(c.hwnd);
        e.dirty = true;
    }
    if (redraw || e.dirty) paintCode();
}

const wchar_t* Window::smokeCode() {
    const auto pump = [&] {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) TranslateMessage(&msg), DispatchMessageW(&msg);
        app_.tick(0.03);
        codeFrame(0.3);
    };
    app_.ed.load(Schematic{});
    const int part = app_.ed.place(Part::Type::Component, "X", { 0, 0 }, 0, "ATtiny85");
    CodeEditor& e = app_.ui.code;
    if (part < 0 || !CodeDesk::open(app_, part)) return L"the program editor did not open";
    pump();
    if (code_ == nullptr || code_->hwnd == nullptr || code_->target == nullptr || e.dirty) return L"the program editor's window did not draw";
    e.text.setText("");
    for (const wchar_t c : { L'i', L'n', L't', L' ', L'a', L';' }) PostMessageW(code_->hwnd, WM_CHAR, c, 0);
    PostMessageW(code_->hwnd, WM_KEYDOWN, VK_RETURN, static_cast<LPARAM>(28) << 16);
    pump();
    pump();
    if (e.text.line(0) != "int a;" || e.text.count() != 2) return L"the program editor does not take what is typed";
    if (e.problems.empty()) return L"the program editor does not check the program";   // it has no main()
    SendMessageW(code_->hwnd, WM_CLOSE, 0, 0);
    pump();
    if (e.open || code_->hwnd != nullptr) return L"the program editor did not close";
    if (app_.ed.doc().parts[static_cast<size_t>(part)].comp.expr.rfind("int a;", 0) != 0) return L"the program was lost when its window closed";
    return nullptr;
}

}  // namespace ohm
