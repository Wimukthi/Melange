// src/app/render_text.cpp - the brushes, text formats and laid-out texts kept between frames, and drawing text.
#include "render_internal.h"

#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <string>
#include <tuple>
#include <utility>

namespace ohm {

using Microsoft::WRL::ComPtr;

ID2D1SolidColorBrush* StyleCache::brush(ID2D1RenderTarget& rt, uint32_t argb) {
    auto it = brushes.find(argb);
    if (it != brushes.end()) return it->second.Get();
    ComPtr<ID2D1SolidColorBrush> b;
    if (FAILED(rt.CreateSolidColorBrush(colorF(argb), &b))) return nullptr;
    brushes.emplace(argb, b);
    return b.Get();
}

IDWriteTextFormat* StyleCache::format(float size, DWRITE_FONT_WEIGHT weight) {
    if (!dw) {
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                       reinterpret_cast<IUnknown**>(dw.GetAddressOf()))))
            return nullptr;
    }
    const FmtKey key{size, static_cast<int>(weight)};
    auto it = formats.find(key);
    if (it != formats.end()) return it->second.Get();
    ComPtr<IDWriteTextFormat> f;
    if (FAILED(dw->CreateTextFormat(weight == kFixedWidth ? L"Consolas" : L"Segoe UI", nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                    DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", &f)))
        return nullptr;
    f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    formats.emplace(key, f);
    return f.Get();
}

StyleCache::Text StyleCache::text(const std::wstring& s, float size, DWRITE_FONT_WEIGHT weight) {
    auto key = std::make_tuple(s, size, static_cast<int>(weight));
    const auto it = texts.find(key);
    if (it != texts.end()) return it->second;
    Text t;
    t.w = 0.6f * size * static_cast<float>(s.size());
    t.h = 1.3f * size;
    IDWriteTextFormat* f = format(size, weight);
    if (!f || s.empty() || !dw) return t;
    if (FAILED(dw->CreateTextLayout(s.c_str(), static_cast<uint32_t>(s.size()), f, 100000.0f, 10000.0f, &t.layout)))
        return t;
    DWRITE_TEXT_METRICS m{};
    if (SUCCEEDED(t.layout->GetMetrics(&m))) {
        if (m.widthIncludingTrailingWhitespace > 0) t.w = m.widthIncludingTrailingWhitespace;
        if (m.height > 0) t.h = m.height;
    }
    if (texts.size() >= kMaxTexts) texts.clear();
    texts.emplace(std::move(key), t);
    return t;
}

void textSize(StyleCache& sc, const std::wstring& s, float size, DWRITE_FONT_WEIGHT weight, float& w, float& h) {
    const StyleCache::Text t = sc.text(s, size, weight);
    w = t.w;
    h = t.h;
}

void drawText(ID2D1RenderTarget& rt, StyleCache& sc, const std::wstring& s, float x, float y, uint32_t color,
              float size, float maxW, DWRITE_FONT_WEIGHT weight) {
    if (s.empty() || maxW <= 0) return;
    std::wstring text = s;
    float w = 0, h = 0;
    textSize(sc, text, size, weight, w, h);
    if (w > maxW) {
        while (w > maxW && size > 8.0f) {  // shrink until it fits
            size -= 0.5f;
            textSize(sc, text, size, weight, w, h);
        }
        if (w > maxW) {
            while (!text.empty() && w > maxW) {  // or shorten with an ellipsis
                text.resize(text.size() - 1);
                textSize(sc, text + L"…", size, weight, w, h);
            }
            text += L"…";
        }
    }
    const StyleCache::Text t = sc.text(text, size, weight);
    ID2D1SolidColorBrush* b = sc.brush(rt, color);
    if (!t.layout || !b) return;
    rt.DrawTextLayout({x, y}, t.layout.Get(), b, D2D1_DRAW_TEXT_OPTIONS_NONE);
}

}  // namespace ohm
