// src/app/window_shot.cpp - --window-shot: the real window shown and photographed, with its panels' windows and a menu.
#include "window.h"

#include "render_internal.h"  // Renderer

#include <d2d1.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <chrono>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace ohm {

using Microsoft::WRL::ComPtr;

bool writePng(const std::wstring& path, IWICImagingFactory& wic, IWICBitmap* bitmap, uint32_t w, uint32_t h, double dpi);   // window_smoke.cpp

namespace {

/// The failure message on stderr; the caller returns its code.
int report(const std::wstring& message) {
    fwprintf(stderr, L"Melange: %s\n", message.c_str());
    return 1;
}

/// The window drawn by itself (PrintWindow), with an open drop-down menu over it, as a PNG.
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
    std::string keepAs;       // --save-layout NAME: the panels at the end, as a person's own layout
    std::string layout;       // --layout "Two monitors": a layout of the View menu
    std::string hoverPanel;   // --dock-hover scope X Y: the drop markers as while the scope's window is dragged there
    float hoverX = 0, hoverY = 0, dragX = -1, dragY = 0;
    for (size_t i = 1; i < args.size(); ++i) {
        if (args[i] == L"--window-shot" && i + 1 < args.size()) out = args[++i];
        else if (args[i] == L"--undock") undock = true;
        else if (args[i] == L"--layout" && i + 1 < args.size()) layout = toUtf8(args[++i]);
        else if (args[i] == L"--save-layout" && i + 1 < args.size()) keepAs = toUtf8(args[++i]);
        else if (args[i] == L"--dock-hover" && i + 3 < args.size()) hoverPanel = toUtf8(args[i + 1]), hoverX = std::stof(args[i + 2]), hoverY = std::stof(args[i + 3]), i += 3;
        else if (args[i] == L"--dock" && i + 1 < args.size()) docks.push_back(toUtf8(args[++i]));   // "scope:left": a panel on a side
        else if (args[i] == L"--move-tab" && i + 1 < args.size()) tabs.push_back(toUtf8(args[++i]));   // "results"
        else if (args[i] == L"--tab-drag" && i + 2 < args.size()) dragX = std::stof(args[i + 1]), dragY = std::stof(args[i + 2]), i += 2;   // Results there, beside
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
        app_.moveTab(t == "messages" ? Tab::Messages : Tab::Results, true);
    for (const std::string& d : docks) {   // "scope:left", "tabs:float"
        const size_t colon = d.find(':');
        Dock side = Dock::Float;
        for (const Surface p : kPanels)
            if (colon != std::string::npos && d.substr(0, colon) == panelName(p) && dockOf(d.substr(colon + 1), side)) app_.dock(p, side);
    }
    for (const NamedLayout& n : layouts_)
        if (n.name == layout) applyLayout(n);
    if (dragX >= 0) {
        Docks::TabDrag& d = app_.ui.docks.drag;
        d.tab = Tab::Results, d.x = dragX, d.y = dragY, d.to = Docks::TabDrag::To::Side, d.side = Dock::Beside;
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
    if (!keepAs.empty() && !saveLayout(keepAs).empty()) return report(L"the layout could not be saved");
    if (!captureWindow(hwnd_, out)) return report(L"the window picture could not be written");
    if (!layout.empty() && floats_[0].hwnd != nullptr && !captureWindow(floats_[0].hwnd, named(L"-scope"))) return report(L"the scope's window picture could not be written");
    if (undock && (floats_[0].hwnd == nullptr || floats_[1].hwnd == nullptr || !captureWindow(floats_[0].hwnd, named(L"-scope")) ||
                   !captureWindow(floats_[1].hwnd, named(L"-props"))))
        return report(L"the pictures of the panels' windows could not be written");
    if (floats_[3].hwnd != nullptr && !captureWindow(floats_[3].hwnd, named(L"-tabs"))) return report(L"the second panel's window picture could not be written");
    // The Edit menu open (no focus, so no Alt): the timer takes the picture inside the menu's loop and closes it.
    gShotPath = named(L"-menu");
    gShotWindow = hwnd_;
    SetTimer(hwnd_, 77, 600, menuShotTimer);
    RECT item = {};
    const HMENU bar = GetMenu(hwnd_);
    GetMenuItemRect(hwnd_, bar, 1, &item);
    // With --layout the View menu's Layout entries instead (its first drop-down).
    HMENU shown = GetSubMenu(bar, 1);
    for (int i = 0; !layout.empty() && i < GetMenuItemCount(GetSubMenu(bar, 2)); ++i)
        if (const HMENU sub = GetSubMenu(GetSubMenu(bar, 2), i)) shown = sub;
    TrackPopupMenu(shown, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD, item.left, item.bottom, 0, hwnd_, nullptr);
    pump(0.2);
    if (SUCCEEDED(com)) CoUninitialize();
    if (!gShotDone || !gShotOk) return report(L"the picture with the menu open could not be written");
    return 0;
}

}  // namespace ohm
