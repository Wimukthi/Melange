// src/app/window_smoke.cpp - --smoke: the real window, hidden, never shown and never
// activated; it runs 60 frames and drives itself with a few messages, checking the render
// target after each of them.  A picture of the last state is written; any failure exits 1.
#include "window.h"

#include "render_internal.h"  // Renderer

#include <d2d1.h>
#include <d2d1helper.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <chrono>
#include <cstdio>
#include <cwchar>
#include <string>
#include <utility>
#include <vector>

namespace ohm {

using Microsoft::WRL::ComPtr;

namespace {

/// The failure message on stderr; the caller returns its code.
int report(const std::wstring& message) {
    fwprintf(stderr, L"Melange: %s\n", message.c_str());
    return 1;
}

/// Writes the bitmap as a PNG, the way the screenshot code does it.
bool writePng(const std::wstring& path, IWICImagingFactory& wic, IWICBitmap* bitmap, uint32_t w, uint32_t h,
              double dpi) {
    ComPtr<IWICBitmapEncoder> encoder;
    if (FAILED(wic.CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder))) return false;
    ComPtr<IStream> stream;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream))) return false;
    ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache))) return false;
    if (FAILED(encoder->CreateNewFrame(&frame, nullptr))) return false;
    if (FAILED(frame->Initialize(nullptr))) return false;
    if (FAILED(frame->SetSize(w, h))) return false;
    if (FAILED(frame->SetResolution(dpi, dpi))) return false;
    if (FAILED(frame->WriteSource(bitmap, nullptr))) return false;
    if (FAILED(frame->Commit())) return false;
    if (FAILED(encoder->Commit())) return false;

    LARGE_INTEGER zero = {};
    if (FAILED(stream->Seek(zero, STREAM_SEEK_SET, nullptr))) return false;
    STATSTG st = {};
    if (FAILED(stream->Stat(&st, STATFLAG_NONAME))) return false;
    std::string bytes(static_cast<size_t>(st.cbSize.QuadPart), '\0');
    ULONG got = 0;
    if (FAILED(stream->Read(&bytes[0], static_cast<ULONG>(bytes.size()), &got))) return false;
    bytes.resize(got);

    const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL,
                                    nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const BOOL ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
    CloseHandle(file);
    return ok && written == bytes.size();
}

}  // namespace

int Window::smoke(const std::vector<std::wstring>& args) {
    std::wstring out;
    for (size_t i = 1; i < args.size(); ++i)
        if (args[i] == L"--smoke" && i + 1 < args.size()) out = args[++i];
    if (out.empty()) return report(L"--smoke needs an output path");
    if (hwnd_ == nullptr) return report(L"the window could not be created");

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    auto timedOut = [&] { return std::chrono::steady_clock::now() > deadline; };

    // The centre of the first part in pixels, for the click; computed from the layout as it
    // is then, after the creation WM_SIZE has fitted the view.
    auto partCentre = [&] {
        const UiLayout l = app().layout();
        const std::vector<Part>& parts = app().ed.doc().parts;
        const float dpi = dpiScale();
        if (!parts.empty())
            return std::pair<int, int>{static_cast<int>(app().ui.sx(parts.front().pos.x) * dpi),
                                       static_cast<int>(app().ui.sy(parts.front().pos.y) * dpi)};
        return std::pair<int, int>{static_cast<int>((l.canvas.x0 + l.canvas.x1) / 2 * dpi),
                                   static_cast<int>((l.canvas.y0 + l.canvas.y1) / 2 * dpi)};
    };

    // Sixty frames with the window hidden; one scripted message each from frame 8 on, and the
    // render target is checked after each of them.
    for (int frame = 0; frame < 60; ++frame) {
        if (timedOut()) return report(L"the 20 second limit ran out");
        bool scripted = false;
        switch (frame) {
            case 8: {  // a resize to the current client size
                RECT rc = {};
                GetClientRect(hwnd_, &rc);
                PostMessageW(hwnd_, WM_SIZE, SIZE_RESTORED,
                             MAKELPARAM(static_cast<WORD>(rc.right), static_cast<WORD>(rc.bottom)));
                scripted = true;
                break;
            }
            case 14: {  // a click on a part
                const auto [px, py] = partCentre();
                PostMessageW(hwnd_, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(static_cast<WORD>(px),
                                                                            static_cast<WORD>(py)));
                PostMessageW(hwnd_, WM_LBUTTONUP, 0, MAKELPARAM(static_cast<WORD>(px), static_cast<WORD>(py)));
                scripted = true;
                break;
            }
            case 20:  // the keys R and Escape
                PostMessageW(hwnd_, WM_KEYDOWN, 'R', static_cast<LPARAM>(1) << 16);
                PostMessageW(hwnd_, WM_KEYUP, 'R', 0xC0000001);
                PostMessageW(hwnd_, WM_KEYDOWN, VK_ESCAPE, static_cast<LPARAM>(1) << 16);
                PostMessageW(hwnd_, WM_KEYUP, VK_ESCAPE, 0xC0000001);
                scripted = true;
                break;
            case 26: {  // a wheel turn over the canvas; this message has screen positions
                const auto [cx, cy] = partCentre();
                POINT at = {cx, cy};
                ClientToScreen(hwnd_, &at);
                const int px = at.x, py = at.y;
                PostMessageW(hwnd_, WM_MOUSEWHEEL, static_cast<WPARAM>(2 * WHEEL_DELTA) << 16,
                             MAKELPARAM(static_cast<WORD>(px), static_cast<WORD>(py)));
                scripted = true;
                break;
            }
            case 32:  // the Bode tab, through the menu
                PostMessageW(hwnd_, WM_COMMAND, kCmdBode, 0);
                scripted = true;
                break;
            default:
                break;
        }
        MSG msg;
        while (PeekMessageW(&msg, hwnd_, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) return report(L"the window closed during the smoke test");
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        const bool drawn = app().tick(1.0 / 60.0);
        if (drawn || scripted) {
            if (!paint()) return report(L"the render target stopped working");
        }
    }

    // A picture of the last state: the renderer draws the window's own state into a WIC
    // bitmap with a software render target, exactly as the screenshot code does it.
    RECT rc = {};
    GetClientRect(hwnd_, &rc);
    const uint32_t w = static_cast<uint32_t>(rc.right - rc.left), h = static_cast<uint32_t>(rc.bottom - rc.top);
    const float dpi = dpiScale();
    ComPtr<IWICImagingFactory> wic;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))))
        return report(L"WIC could not start");
    ComPtr<IWICBitmap> bitmap;
    if (FAILED(wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap)))
        return report(L"the bitmap could not be created");
    ComPtr<ID2D1Factory> d2d;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory),
                                 reinterpret_cast<void**>(d2d.GetAddressOf()))))
        return report(L"Direct2D could not start");
    const D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi, dpi);
    ComPtr<ID2D1RenderTarget> rt;
    if (FAILED(d2d->CreateWicBitmapRenderTarget(bitmap.Get(), props, &rt))) return report(L"the render target failed");
    rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
    Renderer offscreen;
    if (!offscreen.draw(*rt.Get(), app().ui, app().layout(), app().ed, app().eng, app().bode, app().runs))
        return report(L"drawing failed");
    if (!writePng(out, *wic.Get(), bitmap.Get(), w, h, static_cast<double>(dpi))) return report(L"cannot write " + out);
    return 0;
}

}  // namespace ohm
namespace ohm {

namespace {

/// A picture of the window drawn by itself (PrintWindow: never what lies in front of it on the screen), and of an open
/// drop-down menu (a "#32768" window) at its place over it; as a PNG.
bool captureWindow(HWND hwnd, const std::wstring& path, HWND menu = nullptr) {
    RECT r = {};
    GetWindowRect(hwnd, &r);
    const int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0) return false;
    const HDC screen = GetDC(nullptr);
    const HDC mem = CreateCompatibleDC(screen);
    const HBITMAP bmp = CreateCompatibleBitmap(screen, w, h);
    const HGDIOBJ old = SelectObject(mem, bmp);
    BOOL copied = PrintWindow(hwnd, mem, PW_RENDERFULLCONTENT);
    if (copied && menu != nullptr) {
        RECT m = {};
        GetWindowRect(menu, &m);
        const int mw = m.right - m.left, mh = m.bottom - m.top;
        const HDC mdc = CreateCompatibleDC(screen);
        const HBITMAP mb = CreateCompatibleBitmap(screen, mw, mh);
        const HGDIOBJ mold = SelectObject(mdc, mb);
        copied = PrintWindow(menu, mdc, 0) && BitBlt(mem, m.left - r.left, m.top - r.top, mw, mh, mdc, 0, 0, SRCCOPY);
        SelectObject(mdc, mold);
        DeleteObject(mb);
        DeleteDC(mdc);
    }
    SelectObject(mem, old);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
    bool ok = false;
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmap> bitmap;
    if (copied && SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) &&
        SUCCEEDED(wic->CreateBitmapFromHBITMAP(bmp, nullptr, WICBitmapIgnoreAlpha, &bitmap)))
        ok = writePng(path, *wic.Get(), bitmap.Get(), static_cast<uint32_t>(w), static_cast<uint32_t>(h), 96.0);
    DeleteObject(bmp);
    return ok;
}

HWND gShotWindow = nullptr;
std::wstring gShotPath;
bool gShotDone = false, gShotOk = false;

/// Fires inside the menu's own message loop: the picture with the menu open, then the menu closes.
void CALLBACK menuShotTimer(HWND hwnd, UINT, UINT_PTR id, DWORD) {
    KillTimer(hwnd, id);
    const HWND menu = FindWindowW(L"#32768", nullptr);   // the open drop-down
    gShotOk = menu != nullptr && captureWindow(gShotWindow, gShotPath, menu);
    gShotDone = true;
    EndMenu();
}

}  // namespace

int Window::windowShot(const std::vector<std::wstring>& args) {
    std::wstring out;
    bool undock = false, simulate = false;   // simulate: the AC sweep
    double settle = 0;                        // seconds to run after the example opens
    std::vector<std::pair<float, float>> clicks;
    std::string example, file, refFrom;
    std::vector<std::string> docks, tabs;
    std::string hoverPanel;   // --dock-hover scope X Y: the drop markers as while the scope's window is dragged there
    float hoverX = 0, hoverY = 0;
    for (size_t i = 1; i < args.size(); ++i) {
        if (args[i] == L"--window-shot" && i + 1 < args.size()) out = args[++i];
        else if (args[i] == L"--undock") undock = true;
        else if (args[i] == L"--dock-hover" && i + 3 < args.size()) hoverPanel = toUtf8(args[i + 1]), hoverX = std::stof(args[i + 2]), hoverY = std::stof(args[i + 3]), i += 3;
        else if (args[i] == L"--dock" && i + 1 < args.size()) docks.push_back(toUtf8(args[++i]));   // "scope:left": a panel on a side
        else if (args[i] == L"--move-tab" && i + 1 < args.size()) tabs.push_back(toUtf8(args[++i]));   // "results"
        else if (args[i] == L"--click" && i + 2 < args.size()) clicks.emplace_back(std::stof(args[i + 1]), std::stof(args[i + 2])), i += 2;
        else if (args[i] == L"--simulate") simulate = true;
        else if (args[i] == L"--afterglow" && i + 1 < args.size()) app_.ui.prefs.afterglow = std::stod(args[++i]), settle = 1;   // 0 to 4: screens run first
        else if (args[i] == L"--cursors") app_.ui.cursors.time = app_.ui.cursors.volts = true, app_.ui.cursors.x1 = 2.5, app_.ui.cursors.x2 = 5;   // both pairs on
        else if (args[i] == L"--example" && i + 1 < args.size()) example = toUtf8(args[++i]);
        else if (args[i] == L"--file" && i + 1 < args.size()) file = toUtf8(args[++i]);   // a circuit file instead
        else if (args[i] == L"--ref-from" && i + 1 < args.size()) refFrom = toUtf8(args[++i]), settle = 1;   // its P1 as Ref A first
        else if (args[i] == L"--scheme" && i + 1 < args.size()) app_.ui.prefs.scheme = toUtf8(args[++i]);
    }
    if (out.empty()) return report(L"--window-shot needs an output path");
    const size_t dot = out.find_last_of(L'.');
    applyTheme(app_.ui.prefs);
    settingsChanged();
    auto named = [&](const wchar_t* tag) { return dot == std::wstring::npos ? out + tag : out.substr(0, dot) + tag + out.substr(dot); };
    if (hwnd_ == nullptr) return report(L"the window could not be created");
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);   // shown, without taking the focus from what the person is doing
    // Frames for a second: the window settles, the simulation runs.
    auto pump = [&](double seconds) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
        while (std::chrono::steady_clock::now() < end) {
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            app_.tick(0.016);
            paint();
            Sleep(16);
        }
    };
    if (undock) {   // both panels in windows of their own, without the focus, beside the main window
        app_.detach(Surface::Scope);
        app_.detach(Surface::Props);
        syncFloats();
        for (const Float& f : floats_)
            if (f.hwnd != nullptr) ShowWindow(f.hwnd, SW_SHOWNOACTIVATE);
    }
    for (const std::string& t : tabs)   // --move-tab results: into the second panel
        app_.moveTab(t == "bode" ? Tab::Bode : t == "messages" ? Tab::Messages : Tab::Results, true);
    for (const std::string& d : docks) {   // "scope:left", "tabs:float"
        const size_t colon = d.find(':');
        Dock side = Dock::Float;
        for (const Surface p : kPanels)
            if (colon != std::string::npos && d.substr(0, colon) == panelName(p) && dockOf(d.substr(colon + 1), side)) app_.dock(p, side);
    }
    syncFloats();
    pump(1.0);
    if (!refFrom.empty()) {
        if (!app_.load(refFrom)) return report(L"the reference file does not load");
        app_.eng.setRunning(true);
        for (int i = 0; i < 3; ++i) app_.eng.simulate(app_.eng.secondsPerDiv() * 10.7), app_.tick(0.05);
        if (!app_.saveRef("P1")) return report(L"no P1 to save as a reference");
    }
    if (!example.empty()) app_.openExample(example);
    if (!file.empty() && !app_.load(file)) return report(L"the file does not load");
    for (int i = 0; settle > 0 && i < 48; ++i) {   // the afterglow: screens as a fast sweep shows them, 48 in 2.4 s
        app_.eng.simulate(app_.eng.secondsPerDiv() * 10.7);
        app_.tick(0.05);
    }
    if (settle > 0) pump(0.2);
    if (simulate) {
        app_.simulate(Analysis::Type::AC);
        app_.waitForJobs();
        pump(0.3);
    }
    for (const auto& [x, y] : clicks) {   // after them the last place stays under the mouse: its tip shows
        app_.mouseMove(x, y, {});
        app_.mouseDown(MouseButton::Left, x, y, {});
        app_.mouseUp(MouseButton::Left, x, y, {});
        app_.ui.still = 0;
        pump(0.6);
    }
    for (const Surface p : kPanels)   // as if its header were dragged there: torn off, its window moving, the mouse there
        if (hoverPanel == panelName(p)) {
            dragPanel(p, 40, 10);
            pump(0.2);
            POINT at = {static_cast<LONG>(hoverX * dpiScale()), static_cast<LONG>(hoverY * dpiScale())};
            ClientToScreen(hwnd_, &at);
            const int k = p == Surface::Scope ? 0 : p == Surface::Props ? 1 : 2;
            floatMoved(k, false, &at);
            pump(0.3);
            if (!captureWindow(hwnd_, named(L"-moving"))) return report(L"the picture of the drag could not be written");
            floatMoved(k, true);   // let go: docked at the marker there, or left in its window
            pump(0.3);
        }
    if (!captureWindow(hwnd_, out)) return report(L"the window picture could not be written");
    if (undock && (floats_[0].hwnd == nullptr || floats_[1].hwnd == nullptr || !captureWindow(floats_[0].hwnd, named(L"-scope")) ||
                   !captureWindow(floats_[1].hwnd, named(L"-props"))))
        return report(L"the pictures of the panels' windows could not be written");
    if (floats_[3].hwnd != nullptr && !captureWindow(floats_[3].hwnd, named(L"-tabs"))) return report(L"the second panel's window picture could not be written");
    // The Edit menu open below its place on the bar (the window does not have the focus, so Alt cannot open it; the
    // drop-down is the same).  The timer takes the picture inside the menu's own loop and closes it.
    gShotPath = named(L"-menu");
    gShotWindow = hwnd_;
    SetTimer(hwnd_, 77, 600, menuShotTimer);
    RECT item = {};
    const HMENU bar = GetMenu(hwnd_);
    GetMenuItemRect(hwnd_, bar, 1, &item);
    TrackPopupMenu(GetSubMenu(bar, 1), TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD, item.left, item.bottom, 0, hwnd_, nullptr);
    pump(0.2);
    if (SUCCEEDED(com)) CoUninitialize();
    if (!gShotDone || !gShotOk) return report(L"the picture with the menu open could not be written");
    return 0;
}

}  // namespace ohm
