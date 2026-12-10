// src/app/window.cpp - the window: class registration, render target and
// the routing of mouse, keys and file drops to the App.  No logic lives here.
#include "window.h"

#include "render_internal.h"  // Renderer, wide()

#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <filesystem>
#include <string>

namespace ohm {

namespace {

/// A client coordinate from a message's lParam, in pixels.
int coordX(LPARAM lp) { return static_cast<int>(static_cast<short>(LOWORD(lp))); }
int coordY(LPARAM lp) { return static_cast<int>(static_cast<short>(HIWORD(lp))); }

/// The cursor a Cursor becomes.
HCURSOR cursorFor(Cursor c) {
    switch (c) {
        case Cursor::Cross: return LoadCursorW(nullptr, IDC_CROSS);
        case Cursor::Hand: return LoadCursorW(nullptr, IDC_HAND);
        case Cursor::Move: return LoadCursorW(nullptr, IDC_SIZEALL);
        case Cursor::SizeNS: return LoadCursorW(nullptr, IDC_SIZENS);
        case Cursor::SizeWE: return LoadCursorW(nullptr, IDC_SIZEWE);
        case Cursor::Arrow: break;
    }
    return LoadCursorW(nullptr, IDC_ARROW);
}

/// The App key code a virtual-key code stands for, or -1 for the keys the App does not know.
int appKeyOf(int vk) {
    if (vk >= 'A' && vk <= 'Z') return vk;
    if (vk >= '0' && vk <= '9') return vk;
    switch (vk) {
        case VK_ESCAPE: return App::kEscape;
        case VK_RETURN: return App::kEnter;
        case VK_SPACE: return App::kSpace;
        case VK_DELETE: return App::kDelete;
        case VK_LEFT: return App::kLeft;
        case VK_RIGHT: return App::kRight;
        case VK_UP: return App::kUp;
        case VK_DOWN: return App::kDown;
        case VK_OEM_PLUS:
        case VK_ADD: return App::kPlus;
        case VK_OEM_MINUS:
        case VK_SUBTRACT: return App::kMinus;
        case VK_F5: return App::kF5;
        case VK_APPS: return App::kMenu;
    }
    return -1;
}

MouseButton buttonOf(UINT msg) {
    if (msg == WM_RBUTTONDOWN || msg == WM_RBUTTONUP || msg == WM_RBUTTONDBLCLK) return MouseButton::Right;
    if (msg == WM_MBUTTONDOWN || msg == WM_MBUTTONUP || msg == WM_MBUTTONDBLCLK) return MouseButton::Middle;
    return MouseButton::Left;
}

/// True when the path ends in .ohm, of any case.
bool endsOhm(const std::string& path) {
    return path.size() >= 4 && _stricmp(path.c_str() + path.size() - 4, ".ohm") == 0;
}

}  // namespace

std::string toUtf8(const std::wstring& s) {
    if (s.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(std::max(n, 0)), '\0');
    if (n > 0)
        WideCharToMultiByte(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), n, nullptr, nullptr);
    return out;
}

bool Window::registerClass(HINSTANCE instance) {
    static bool done = false;
    if (done) return true;
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;  // double clicks come as WM_LBUTTONDBLCLK
    wc.lpfnWndProc = wndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON),
                                             GetSystemMetrics(SM_CYICON), LR_SHARED));
    wc.hIconSm = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                               GetSystemMetrics(SM_CYSMICON), LR_SHARED));
    wc.lpszClassName = L"Melange";
    done = RegisterClassExW(&wc) != 0;
    return done;
}

/// The built-in library and the person's: the .lib files in "lib" beside the program and in Documents\Melange\Libraries.
void Window::loadLibraries() {
    std::vector<std::string> folders;
    auto utf8 = [](const std::filesystem::path& p) {
        const std::u8string u = p.u8string();
        return std::string(u.begin(), u.end());
    };
    wchar_t exe[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, exe, MAX_PATH) > 0) folders.push_back(utf8(std::filesystem::path(exe).parent_path() / L"lib"));
    PWSTR docs = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs)))
        folders.push_back(utf8(std::filesystem::path(docs) / L"Melange" / L"Libraries"));
    CoTaskMemFree(docs);
    Library lib = builtinLibrary();
    const Library mine = readLibraryFolders(folders);
    lib.add(mine);
    app_.ed.setLibrary(std::move(lib));
    if (!mine.warnings.empty()) {   // the first problem; the rest of the library is there
        app_.ui.message = mine.warnings.size() == 1 ? mine.warnings[0]
                                                    : mine.warnings[0] + " (and " + std::to_string(mine.warnings.size() - 1) + " more)";
        app_.ui.messageIsError = true;
    }
}

Window::Window(HINSTANCE instance, bool visible) : instance_(instance), app_(*this) {
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    comIn_ = SUCCEEDED(com) || com == RPC_E_CHANGED_MODE;
    renderer_ = std::make_unique<Renderer>();
    loadLibraries();
    if (!registerClass(instance)) return;

    // The first size: 1600 x 1000 device-independent pixels, never larger than the work area.
    const double dpi = static_cast<double>(GetDpiForSystem()) / 96.0;
    RECT work = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    RECT rc = {0, 0, static_cast<LONG>(1600 * dpi), static_cast<LONG>(1000 * dpi)};
    AdjustWindowRectExForDpi(&rc, WS_OVERLAPPEDWINDOW, TRUE, 0, GetDpiForSystem());
    int winW = static_cast<int>(rc.right - rc.left);
    int winH = static_cast<int>(rc.bottom - rc.top);
    const int availW = work.right - work.left, availH = work.bottom - work.top;
    winW = std::min(winW, availW);
    winH = std::min(winH, availH);
    const int x = work.left + (availW - winW) / 2;
    const int y = work.top + (availH - winH) / 2;

    hwnd_ = CreateWindowExW(0, L"Melange", L"Melange", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, x, y, winW, winH, nullptr, nullptr,
                            instance_, this);
    if (hwnd_ == nullptr) return;
    DragAcceptFiles(hwnd_, TRUE);  // dropping an .ohm file opens it
    buildMenu();
    darkenMenus();
    setTitle();

    // A dark title bar; attribute 19 is the same setting on older Windows.
    const BOOL dark = TRUE;
    if (FAILED(DwmSetWindowAttribute(hwnd_, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark))))
        DwmSetWindowAttribute(hwnd_, static_cast<DWMWINDOWATTRIBUTE>(19), &dark, sizeof(dark));
    if (visible) ShowWindow(hwnd_, SW_SHOWNORMAL);
}

Window::~Window() {
    if (hwnd_ != nullptr && IsWindow(hwnd_)) {
        KillTimer(hwnd_, 1);
        if (edit_ != nullptr) DestroyWindow(edit_);
        DestroyWindow(hwnd_);
    }
    if (frameTimer_ != nullptr) CloseHandle(frameTimer_);
    if (menuTheme_ != nullptr) CloseThemeData(menuTheme_);
    if (menuFont_ != nullptr) DeleteObject(menuFont_);
    if (menuBrush_ != nullptr) DeleteObject(menuBrush_);
    if (editFont_ != nullptr) DeleteObject(editFont_);
    if (editBrush_ != nullptr) DeleteObject(editBrush_);
    target_.Reset();
    if (comIn_) CoUninitialize();
}

LRESULT CALLBACK Window::wndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    Window* self = nullptr;
    if (msg == WM_NCCREATE) {
        const auto cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = static_cast<Window*>(cs->lpCreateParams);
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<Window*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    }
    if (self == nullptr) return DefWindowProcW(h, msg, wp, lp);
    return self->onMessage(h, msg, wp, lp);
}

float Window::dpiScale() const { return static_cast<float>(GetDpiForWindow(hwnd_)) / 96.0f; }

Mods Window::mods() const {
    Mods m;
    m.ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    m.shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    m.space = (GetKeyState(VK_SPACE) & 0x8000) != 0;
    return m;
}

void Window::setTitle() {
    const std::string t = app_.title();
    if (t == lastTitle_) return;
    lastTitle_ = t;
    SetWindowTextW(hwnd_, wide(t).c_str());
}

bool Window::createTarget() {
    if (factory_ == nullptr) {
        const HRESULT hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory),
                                             reinterpret_cast<void**>(factory_.GetAddressOf()));
        if (FAILED(hr)) return false;
    }
    RECT rc = {};
    GetClientRect(hwnd_, &rc);
    const LONG cw = std::max<LONG>(rc.right - rc.left, 1);
    const LONG ch = std::max<LONG>(rc.bottom - rc.top, 1);
    const UINT w = static_cast<UINT>(cw);
    const UINT h = static_cast<UINT>(ch);
    const float dpi = static_cast<float>(GetDpiForWindow(hwnd_));
    const D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_UNKNOWN), dpi, dpi);
    const D2D1_HWND_RENDER_TARGET_PROPERTIES hprops =
        D2D1::HwndRenderTargetProperties(hwnd_, D2D1::SizeU(w, h), D2D1_PRESENT_OPTIONS_NONE);
    return SUCCEEDED(factory_->CreateHwndRenderTarget(props, hprops, &target_));
}

bool Window::paint() {
    if (target_ == nullptr && !createTarget()) return false;
    const UiLayout l = app_.layout();
    bool ok = renderer_->draw(*target_.Get(), app_.ui, l, app_.ed, app_.eng, app_.bode, app_.runs);
    if (!ok) {
        // A lost target is created again and the frame drawn again.
        renderer_->forget();
        target_.Reset();
        if (!createTarget()) return false;
        ok = renderer_->draw(*target_.Get(), app_.ui, l, app_.ed, app_.eng, app_.bode, app_.runs);
    }
    // draw() ends with EndDraw, which presents the frame; with the default present option
    // that wait is for the display's refresh, so the frame rate is the display's.
    return ok;
}

LRESULT Window::onMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    LRESULT dark = 0;
    if (darkMenuMessage(hwnd, msg, wp, lp, dark)) return dark;
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;  // every pixel is drawn; no flicker
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(hwnd, &ps);
            paint();
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_SIZE: {
            if (wp == SIZE_MINIMIZED) return 0;
            const int w = coordX(lp), h = coordY(lp);
            if (target_ != nullptr && w > 0 && h > 0)
                target_->Resize(D2D1::SizeU(static_cast<UINT>(w), static_cast<UINT>(h)));
            const float s = dpiScale();
            if (edit_ != nullptr && GetFocus() == edit_) SetFocus(hwnd);  // the row it belongs to moves: finish typing
            app_.resize(static_cast<float>(w) / s, static_cast<float>(h) / s);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
            const float s = dpiScale();
            mmi->ptMinTrackSize.x = static_cast<LONG>(900 * s);
            mmi->ptMinTrackSize.y = static_cast<LONG>(600 * s);
            return 0;
        }
        case WM_DPICHANGED: {
            const auto* r = reinterpret_cast<const RECT*>(lp);
            SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                         SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOSENDCHANGING);
            target_.Reset();  // the new DPI needs a new target; WM_SIZE resizes it
            if (renderer_ != nullptr) renderer_->forget();
            return 0;
        }
        case WM_CLOSE:
            if (app_.mayClose()) DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            edit_ = nullptr;  // Windows destroys the child itself
            KillTimer(hwnd, 1);
            PostQuitMessage(0);
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                SetCursor(cursorFor(app_.cursor()));
                return TRUE;
            }
            break;
        case WM_MOUSEMOVE:
            if (!trackingLeave_) {
                TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&t);
                trackingLeave_ = true;
            }
            app_.mouseMove(static_cast<float>(coordX(lp)) / dpiScale(), static_cast<float>(coordY(lp)) / dpiScale(),
                           mods());
            return 0;
        case WM_MOUSELEAVE:
            trackingLeave_ = false;
            app_.mouseLeave();
            return 0;
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
        case WM_RBUTTONDBLCLK:
        case WM_MBUTTONDBLCLK:
            SetFocus(hwnd);  // an open edit box loses the focus and takes its text over
            SetCapture(hwnd);
            selfReleased_ = false;
            app_.mouseDown(buttonOf(msg), static_cast<float>(coordX(lp)) / dpiScale(),
                           static_cast<float>(coordY(lp)) / dpiScale(), mods());
            return 0;
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
        case WM_MBUTTONUP:
            app_.mouseUp(buttonOf(msg), static_cast<float>(coordX(lp)) / dpiScale(),
                         static_cast<float>(coordY(lp)) / dpiScale(), mods());
            if ((wp & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON)) == 0 && GetCapture() == hwnd) {
                selfReleased_ = true;
                ReleaseCapture();
                selfReleased_ = false;
            }
            return 0;
        case WM_LBUTTONDBLCLK:
            SetFocus(hwnd);
            SetCapture(hwnd);
            selfReleased_ = false;
            app_.doubleClick(static_cast<float>(coordX(lp)) / dpiScale(), static_cast<float>(coordY(lp)) / dpiScale(),
                             mods());
            return 0;
        case WM_CAPTURECHANGED:
            // A drag the window did not release itself is cancelled.
            if (!selfReleased_) app_.captureLost();
            return 0;
        case WM_MOUSEWHEEL: {
            // High-resolution wheels: fractions of WHEEL_DELTA.
            const double notches = static_cast<short>(HIWORD(wp)) / static_cast<double>(WHEEL_DELTA);
            POINT at = {coordX(lp), coordY(lp)};  // this message has screen positions, unlike the others
            ScreenToClient(hwnd, &at);
            app_.wheel(static_cast<float>(at.x) / dpiScale(), static_cast<float>(at.y) / dpiScale(), notches, mods());
            return 0;
        }
        case WM_KEYDOWN: {  // Alt and F10 stay with Windows: the menu, Alt+F4
            const int code = appKeyOf(static_cast<int>(wp));
            if (code >= 0) app_.key(code, mods(), (lp & (1 << 30)) != 0);  // bit 30: the key was already down
            return 0;
        }
        case WM_SYSKEYDOWN:   // Shift+F10 is the menu key; Alt and F10 alone stay with Windows
            if (wp == VK_F10 && (GetKeyState(VK_SHIFT) & 0x8000) != 0) {
                app_.key(App::kMenu, mods(), false);
                return 0;
            }
            break;
        case WM_KEYUP:
            if (wp == VK_SPACE) app_.keyUp(App::kSpace);
            return 0;
        case WM_COMMAND:
            if (HIWORD(wp) == 0) menuCommand(static_cast<int>(LOWORD(wp)));
            return 0;
        case WM_CTLCOLOREDIT:
            return editColours(reinterpret_cast<HDC>(wp));
        case WM_DROPFILES: {
            const HDROP drop = reinterpret_cast<HDROP>(wp);
            const UINT len = DragQueryFileW(drop, 0, nullptr, 0);
            if (len > 0) {
                std::wstring path(len, L'\0');
                DragQueryFileW(drop, 0, path.data(), len + 1);
                const std::string utf8 = toUtf8(path);
                if (endsOhm(utf8) && app_.mayClose()) app_.load(utf8);
            }
            DragFinish(drop);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace ohm