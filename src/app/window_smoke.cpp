// src/app/window_smoke.cpp - --smoke: the real window, hidden and never activated, 92 frames driven by a few
// messages, the render target checked after each; a picture of the last state; any failure exits 1.
#include "window.h"
#include "app_internal.h"
#include "component_geom.h"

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

}  // namespace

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


int Window::smoke(const std::vector<std::wstring>& args) {
    std::wstring out;
    for (size_t i = 1; i < args.size(); ++i)
        if (args[i] == L"--smoke" && i + 1 < args.size()) out = args[++i];
    if (out.empty()) return report(L"--smoke needs an output path");
    if (hwnd_ == nullptr) return report(L"the window could not be created");

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    auto timedOut = [&] { return std::chrono::steady_clock::now() > deadline; };

    // The first part's centre in pixels, for the click, after WM_SIZE fitted the view.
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

    const auto dialogOf = [&](Surface d) { return dialogs_[dialogIndex(d)].hwnd; };
    const auto clickIn = [&](Surface d, float x, float y) {   // a click in a dialog's window, at a place of its layout
        const LPARAM at = MAKELPARAM(static_cast<WORD>((x - dialogX(d)) * dpiScale()), static_cast<WORD>(y * dpiScale()));
        PostMessageW(dialogOf(d), WM_LBUTTONDOWN, MK_LBUTTON, at);
        PostMessageW(dialogOf(d), WM_LBUTTONUP, 0, at);
    };

    // 80 hidden frames; one scripted message each from frame 8 on, the target checked after each.
    for (int frame = 0; frame < 92; ++frame) {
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
            case 32:  // the Bode plot, through the menu
                PostMessageW(hwnd_, WM_COMMAND, kCmdBode, 0);
                scripted = true;
                break;
            case 40: {  // the component editor: its example, and its text in the edit box of many lines
                PostMessageW(hwnd_, WM_COMMAND, kCmdNewComponent, 0);
                scripted = true;
                break;
            }
            case 42: {
                if (!app().ui.component.open) return report(L"New component did not open");
                app().ui.component.values = app().ui.component.drawing = false;
                app().ui.component.d.text = tidySpiceText(modelText(ModelFrom::Example, ""));
                readComponent(app().ui.component.d);
                if (!app().ui.component.d.ready()) return report(L"the example component cannot be read");
                const Rc r = componentGeom(app().ui).text;
                clickIn(Surface::Component, r.x0 + 40, r.y0 + 40);
                scripted = true;
                break;
            }
            case 46:
                if (text_ == nullptr || !textOpen_ || (GetWindowLongPtrW(text_, GWL_STYLE) & WS_VISIBLE) == 0) return report(L"the text box did not open");
                SendMessageW(text_, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(L"* typed\r\n"));
                PostMessageW(text_, WM_KEYDOWN, VK_ESCAPE, static_cast<LPARAM>(1) << 16);
                scripted = true;
                break;
            case 50:
                if (app().ui.component.d.text.rfind("* typed\n*", 0) != 0 || textOpen_ || app().ui.editPart >= 0) return report(L"the typed text was not taken");
                if (!app().ui.component.d.ready()) return report(L"the typed text broke the component");
                PostMessageW(dialogOf(Surface::Component), WM_KEYDOWN, VK_ESCAPE, static_cast<LPARAM>(1) << 16);
                scripted = true;
                break;
            case 54:
                if (app().ui.component.open) return report(L"the component editor did not close");
                PostMessageW(hwnd_, WM_COMMAND, kCmdNewComponent, 0);
                scripted = true;
                break;
            case 56:  // a logic chip: its program in the large box, Tab on to the table
                app().ui.component = ComponentForm{};
                app().ui.component.open = true;
                app().ui.component.d.kind = "Logic chip";
                makeFromValues(app().ui.component);
                if (!app().ui.component.d.ready()) return report(L"the kind Logic chip cannot be used");
                for (const Button& b : componentGeom(app().ui).buttons)
                    if (b.key == "value:code") clickIn(Surface::Component, b.r.x0 + 40, b.r.y0 + 20);
                scripted = true;
                break;
            case 60:
                if (text_ == nullptr || !textOpen_ || app().ui.editKey != "comp:value:code") return report(L"the program's box did not open");
                SendMessageW(text_, EM_SETSEL, 0, -1);
                SendMessageW(text_, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(L"n = A + B\r\nY = n == 1"));
                PostMessageW(text_, WM_KEYDOWN, VK_TAB, static_cast<LPARAM>(15) << 16);
                scripted = true;
                break;
            case 64:
                if (app().ui.component.d.given["code"].text != "n = A + B\nY = n == 1" || !app().ui.component.d.ready()) return report(L"the program was not taken");
                if (!textOpen_ || app().ui.editKey != "comp:value:table") return report(L"Tab did not go on to the table");
                PostMessageW(text_, WM_KEYDOWN, VK_ESCAPE, static_cast<LPARAM>(1) << 16);
                scripted = true;
                break;
            case 68:
                if (textOpen_) return report(L"the table's box did not close");
                app().ui.component = ComponentForm{};
                app().openSettings("AI");
                FrameDesk::aiProvider(app(), "Anthropic (Claude)");
                for (const Button& b : settingsGeom(app().ui).buttons)
                    if (b.key == "aiKey") FrameDesk::aiSetupPress(app(), b);
                scripted = true;
                break;
            case 72:   // a key is typed as dots, and the box forgets it
                if (edit_ == nullptr || app().ui.editKey != "aiKey") return report(GetForegroundWindow() == dialogOf(Surface::Settings) ? L"the box for a key did not stay open" : L"the box for a key closed: another window has the focus");
                if (SendMessageW(edit_, EM_GETPASSWORDCHAR, 0, 0) == 0) return report(L"the box for a key shows what is typed");
                SendMessageW(edit_, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(L"not-a-key"));
                PostMessageW(edit_, WM_KEYDOWN, VK_ESCAPE, static_cast<LPARAM>(1) << 16);
                scripted = true;
                break;
            case 76:
                if (app().ui.editPart >= 0 || GetWindowTextLengthW(edit_) != 0) return report(L"the box for a key kept what was typed");
                FrameDesk::aiProvider(app(), "");
                FrameDesk::closeDialog(app(), Surface::Settings);
                break;
            case 80:   // the examples browser, through the menu: two letters, and Enter opens what they find
                PostMessageW(hwnd_, WM_COMMAND, kCmdExamples, 0);
                scripted = true;
                break;
            case 83:
                if (!app().ui.gallery.open || app().ui.gallery.found.size() != examples().size()) return report(L"the examples browser did not open");
                for (const wchar_t c : { L'5', L'5', L'5' }) PostMessageW(dialogOf(Surface::Examples), WM_CHAR, c, 0);
                scripted = true;
                break;
            case 86:
                if (app().ui.gallery.text != "555" || app().ui.gallery.found.empty() || app().ui.gallery.found.size() > 20) return report(L"the examples browser does not search");
                PostMessageW(dialogOf(Surface::Examples), WM_KEYDOWN, VK_ESCAPE, static_cast<LPARAM>(1) << 16);
                scripted = true;
                break;
            case 88:
                if (app().ui.gallery.open) return report(L"the examples browser did not close");
                break;
            default:
                break;
        }
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) return report(L"the window closed during the smoke test");
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        const bool drawn = app().tick(1.0 / 60.0);
        if (drawn || scripted) {
            if (!paint()) return report(L"the render target stopped working");
        }
    }

    // The last state: drawn into a WIC bitmap with a software target, as the screenshot code does.
    RECT rc = {};
    GetClientRect(hwnd_, &rc);
    const uint32_t w = static_cast<uint32_t>(rc.right - rc.left), h = static_cast<uint32_t>(rc.bottom - rc.top);
    const float dpi = 96 * dpiScale();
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
    if (!offscreen.draw(*rt.Get(), app().ui, app().layout(), app().ed, app().eng, app().runs))
        return report(L"drawing failed");
    if (!writePng(out, *wic.Get(), bitmap.Get(), w, h, static_cast<double>(dpi))) return report(L"cannot write " + out);
    if (const wchar_t* wrong = smokeDialogs(); wrong != nullptr) return report(wrong);
    if (const wchar_t* wrong = smokeCode(); wrong != nullptr) return report(wrong);
    return 0;
}

}  // namespace ohm
