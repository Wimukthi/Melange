// src/app/window.cpp - the window: class registration, render target and
// the routing of mouse, keys and file drops to the App.  No logic lives here.
#include "window.h"

#include "beside.h"
#include "../core/sch_sketch.h"

#include "render_internal.h"  // Renderer, wide()

#include <optional>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <filesystem>
#include <sstream>
#include <string>

namespace ohm {

namespace {

/// A client coordinate from a message's lParam, in pixels.
int coordX(LPARAM lp) { return static_cast<int>(static_cast<short>(LOWORD(lp))); }
int coordY(LPARAM lp) { return static_cast<int>(static_cast<short>(HIWORD(lp))); }

/// True when the path is of a file that Open reads, whatever its case.
bool endsOhm(const std::string& path) {
    return !importedFrom(path).empty() || (path.size() >= 4 && _stricmp(path.c_str() + path.size() - 4, ".ohm") == 0);
}

}  // namespace

std::string dropped(WPARAM wp) {
    const HDROP drop = reinterpret_cast<HDROP>(wp);
    std::wstring path(DragQueryFileW(drop, 0, nullptr, 0), L'\0');
    if (!path.empty()) DragQueryFileW(drop, 0, path.data(), static_cast<UINT>(path.size()) + 1);
    DragFinish(drop);
    return toUtf8(path);
}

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

/// The parts that come with Melange and the person's: the .lib files in "lib" beside the program and in
/// Documents\Melange\Libraries.  The kinds of components likewise, from "kinds" and Documents\Melange\Kinds.
void Window::loadLibraries() {
    std::vector<std::string> folders;
    auto utf8 = [](const std::filesystem::path& p) {
        const std::u8string u = p.u8string();
        return std::string(u.begin(), u.end());
    };
    folders.push_back(besideProgram("lib"));
    std::vector<std::string> kinds = { besideProgram("kinds") }, kindWarnings;
    PWSTR docs = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs)))
        for (const wchar_t* of : { L"Libraries", L"Kinds" }) (of[0] == L'L' ? folders : kinds).push_back(utf8(std::filesystem::path(docs) / L"Melange" / of));
    CoTaskMemFree(docs);
    std::istringstream more(app_.ui.prefs.libraries);
    for (std::string folder; std::getline(more, folder, ';');)
        if (!folder.empty()) folders.push_back(folder);
    Library mine = readLibraryFolders(folders);
    if (mine.models.empty() && mine.subckts.empty()) mine.warnings.push_back("There are no parts: the folder lib beside Melange.exe is missing or empty");
    app_.ed.setLibrary(mine);
    setComponentKinds(readKindFolders(kinds, kindWarnings));
    for (const std::string& w : kindWarnings) app_.note(LogEntry::Kind::Warning, "Kinds", w);
    for (const std::string& w : mine.warnings) app_.note(LogEntry::Kind::Warning, "Library", w);   // the rest of the library is there
    if (!mine.warnings.empty()) {   // the first problem in the status bar; all of them in the Messages tab
        app_.ui.message = mine.warnings[0] + (mine.warnings.size() == 1 ? "" : " (and " + std::to_string(mine.warnings.size() - 1) + " more in Messages)");
        app_.ui.messageIsError = true;
    }
}

Window::Window(HINSTANCE instance, bool visible) : instance_(instance), app_(*this) {
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    comIn_ = SUCCEEDED(com) || com == RPC_E_CHANGED_MODE;
    renderer_ = std::make_unique<Renderer>();
    keepLayout_ = visible;   // the shown window starts as it was left (the tests never read that)
    loadSettings();
    loadLibraries();
    loadCode();
    loadExamples();
    loadLayouts();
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
    int x = work.left + (availW - winW) / 2;
    int y = work.top + (availH - winH) / 2;
    bool maximized = false;
    if (visible) {
        RECT last = {};
        if (savedMain(last, maximized)) {
            x = last.left;
            y = last.top;
            winW = last.right - last.left;
            winH = last.bottom - last.top;
        }
    }

    hwnd_ = CreateWindowExW(0, L"Melange", L"Melange", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, x, y, winW, winH, nullptr, nullptr,
                            instance_, this);
    if (hwnd_ == nullptr) return;
    DragAcceptFiles(hwnd_, TRUE);  // dropping an .ohm file or a sketch opens it
    buildMenu();
    darkenMenus();
    setTitle();

    darkTitle(hwnd_);
    if (visible) ShowWindow(hwnd_, maximized ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL);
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

namespace {

/// The second tabbed panel's part of the main window's frame (Renderer::draw).
struct SecondPass final : PanelPass {
    explicit SecondPass(App& a) : app(a) {}
    UiLayout enter() override { return app.enterSecond(); }
    void leave() override { app.leaveSecond(); }
    App& app;
};

}  // namespace

bool Window::paint() {
    SecondPass second(app_);
    if (target_ == nullptr && !createTarget()) return false;
    // The simulation stands still while the frame reads it, and runs on while EndDraw waits for the display.
    std::optional<Engine::Hold> hold(std::in_place, app_.eng);
    const UiLayout l = app_.layout();
    bool ok = renderer_->draw(*target_.Get(), app_.ui, l, app_.ed, app_.eng, app_.runs, Surface::Main, &*hold, &second);
    if (!ok) {
        // A lost target is created again and the frame drawn again.
        renderer_->forget();
        target_.Reset();
        if (!createTarget()) return false;
        hold.reset();
        hold.emplace(app_.eng);
        ok = renderer_->draw(*target_.Get(), app_.ui, l, app_.ed, app_.eng, app_.runs, Surface::Main, &*hold, &second);
    }
    // draw() ends with EndDraw, which presents the frame; with the default present option
    // that wait is for the display's refresh, so the frame rate is the display's.  The detached panels follow.
    syncFloats();
    paintFloat(0);
    paintFloat(1);
    paintFloat(2);
    paintFloat(3);
    dialogFrame();
    return ok;
}

LRESULT Window::onMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    LRESULT dark = 0;
    if (updateMessage(msg, lp) || aiMessage(msg, lp)) return 0;
    if (msg == kPanelMove || msg == kPanelDrop) {
        panelMessage(msg, static_cast<int>(wp));
        return 0;
    }
    if (darkMenuMessage(hwnd, msg, wp, lp, dark)) return dark;
    if (inputMessage(hwnd, msg, wp, lp, 0, dark)) return dark;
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
            if (text_ != nullptr && GetFocus() == text_) SetFocus(hwnd);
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
            if (app_.mayClose()) {
                saveSettings();
                DestroyWindow(hwnd);
            }
            return 0;
        case WM_DESTROY:
            textOpen_ = false;
            text_ = nullptr;
            edit_ = nullptr;  // Windows destroys the child itself, and the panels' windows it owns
            for (Float& f : floats_) f = Float{};
            for (Float& f : dialogs_) f = Float{};
            KillTimer(hwnd, 1);
            PostQuitMessage(0);
            return 0;
        case WM_COMMAND:
            if (HIWORD(wp) == 0) menuCommand(static_cast<int>(LOWORD(wp)));
            return 0;
        case WM_DROPFILES: {
            const std::string path = dropped(wp);
            if (isSketch(path)) (void)app_.load(path);   // into a chip: the circuit stays
            else if (endsOhm(path) && app_.mayClose()) app_.load(path);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace ohm