// src/app/screenshot_png.cpp - one frame drawn offscreen into a PNG file.
#include "render_dialog.h"
#include "screenshot_component.h"

#include <d2d1.h>
#include <d2d1helper.h>
#include <objidl.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <cmath>
#include <cstdio>

namespace ohm {

namespace {

using Microsoft::WRL::ComPtr;

int report(const std::wstring& message) {
    fwprintf(stderr, L"Melange: %s\n", message.c_str());
    return 1;
}

/// Checks an HRESULT, reporting it and returning 1 when it failed.
#define HR(...) \
    do { \
        const HRESULT hr_ = (__VA_ARGS__); \
        if (FAILED(hr_)) { \
            fwprintf(stderr, L"Melange: line %d failed (0x%08X)\n", __LINE__, hr_); \
            return 1; \
        } \
    } while (0)

}  // namespace

int savePng(const UiState& ui, const UiLayout& l, const Editor& ed, const Engine& g, const std::vector<SimRun>& runs, int sizeW, int sizeH, double scale, const std::wstring& outPath) {
    return savePicture(sizeW, sizeH, scale, outPath, [&](ID2D1RenderTarget& rt) {
        Renderer renderer;
        if (!renderer.draw(rt, ui, l, ed, g, runs)) return false;
        StyleCache sc;
        rt.BeginDraw();
        drawDialogFrames(rt, sc, ui, ed);
        return SUCCEEDED(rt.EndDraw());
    });
}

int savePicture(int sizeW, int sizeH, double scale, const std::wstring& outPath, const std::function<bool(ID2D1RenderTarget&)>& draw) {
    // The WIC bitmap at the physical size, the software target at the scaled DPI.
    const uint32_t pixW = static_cast<uint32_t>(std::lround(sizeW * scale));
    const uint32_t pixH = static_cast<uint32_t>(std::lround(sizeH * scale));
    const float dpi = static_cast<float>(96.0 * scale);

    ComPtr<IWICImagingFactory> wic;
    HR(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)));
    ComPtr<IWICBitmap> bitmap;
    HR(wic->CreateBitmap(pixW, pixH, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap));

    ComPtr<ID2D1Factory> d2d;
    HR(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory),
                         reinterpret_cast<void**>(d2d.GetAddressOf())));
    const D2D1_RENDER_TARGET_PROPERTIES rtProps = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi, dpi);
    ComPtr<ID2D1RenderTarget> rt;
    HR(d2d->CreateWicBitmapRenderTarget(bitmap.Get(), rtProps, &rt));
    rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);

    if (!draw(*rt.Get())) return report(L"drawing failed");

    // Encode the bitmap as a PNG.
    ComPtr<IStream> stream;
    HR(CreateStreamOnHGlobal(nullptr, TRUE, &stream));
    ComPtr<IWICBitmapEncoder> encoder;
    HR(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder));
    HR(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache));
    ComPtr<IWICBitmapFrameEncode> frame;
    HR(encoder->CreateNewFrame(&frame, nullptr));
    HR(frame->Initialize(nullptr));
    HR(frame->SetSize(pixW, pixH));
    HR(frame->SetResolution(static_cast<double>(dpi), static_cast<double>(dpi)));
    HR(frame->WriteSource(bitmap.Get(), nullptr));
    HR(frame->Commit());
    HR(encoder->Commit());

    LARGE_INTEGER zero = {};
    HR(stream->Seek(zero, STREAM_SEEK_SET, nullptr));
    STATSTG st = {};
    HR(stream->Stat(&st, STATFLAG_NONAME));
    std::string bytes(static_cast<size_t>(st.cbSize.QuadPart), '\0');
    ULONG got = 0;
    HR(stream->Read(&bytes[0], static_cast<ULONG>(bytes.size()), &got));
    bytes.resize(got);

    const HANDLE file = CreateFileW(outPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return report(L"cannot create " + outPath);
    DWORD written = 0;
    const BOOL ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
    CloseHandle(file);
    if (!ok || written != bytes.size()) return report(L"cannot write " + outPath);
    return 0;
}

}  // namespace ohm
