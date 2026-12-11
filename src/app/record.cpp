// src/app/record.cpp - a Direct2D render target that draws nothing and keeps every shape (picture.h).
#include "picture.h"
#include "render_internal.h"

#include <algorithm>

namespace ohm {

namespace {

using Microsoft::WRL::ComPtr;

/// Turns the figures of a geometry or of letters into a shape.
class Outline final : public ID2D1SimplifiedGeometrySink {
public:
    Outline(PicShape& s, float dx, float dy) : s_(s), dx_(dx), dy_(dy) {}
    STDMETHOD(QueryInterface)(REFIID, void** out) override { *out = nullptr; return E_NOINTERFACE; }
    STDMETHOD_(ULONG, AddRef)() override { return 1; }
    STDMETHOD_(ULONG, Release)() override { return 1; }
    STDMETHOD_(void, SetFillMode)(D2D1_FILL_MODE m) override { s_.evenOdd = m == D2D1_FILL_MODE_ALTERNATE; }
    STDMETHOD_(void, SetSegmentFlags)(D2D1_PATH_SEGMENT) override {}
    STDMETHOD_(void, BeginFigure)(D2D1_POINT_2F p, D2D1_FIGURE_BEGIN b) override {
        skip_ = s_.fill && b == D2D1_FIGURE_BEGIN_HOLLOW;
        put('M', p);
    }
    STDMETHOD_(void, AddLines)(const D2D1_POINT_2F* p, UINT32 n) override {
        for (UINT32 i = 0; i < n; ++i) put('L', p[i]);
    }
    STDMETHOD_(void, AddBeziers)(const D2D1_BEZIER_SEGMENT* b, UINT32 n) override {
        for (UINT32 i = 0; i < n; ++i) {
            put('C', b[i].point1);
            put(0, b[i].point2);
            put(0, b[i].point3);
        }
    }
    STDMETHOD_(void, EndFigure)(D2D1_FIGURE_END e) override {
        if (e == D2D1_FIGURE_END_CLOSED && !skip_) s_.ops += 'Z';
    }
    STDMETHOD(Close)() override { return S_OK; }

private:
    void put(char op, D2D1_POINT_2F p) {
        if (skip_) return;
        if (op != 0) s_.ops += op;
        s_.pts.push_back({ p.x + dx_, p.y + dy_ });
    }
    PicShape& s_;
    float dx_, dy_;
    bool skip_ = false;
};

class Recorder final : public ID2D1RenderTarget, public IDWriteTextRenderer {
public:
    Recorder(Picture& p, ID2D1RenderTarget& real) : p_(p), real_(real) {}

    STDMETHOD(QueryInterface)(REFIID, void** out) override { *out = nullptr; return E_NOINTERFACE; }
    STDMETHOD_(ULONG, AddRef)() override { return 1; }
    STDMETHOD_(ULONG, Release)() override { return 1; }
    STDMETHOD_(void, GetFactory)(ID2D1Factory** f) const override { real_.GetFactory(f); }

    // What can be made is made by the real target.
    STDMETHOD(CreateSolidColorBrush)(const D2D1_COLOR_F* c, const D2D1_BRUSH_PROPERTIES* b, ID2D1SolidColorBrush** out) override { return real_.CreateSolidColorBrush(c, b, out); }
    STDMETHOD(CreateGradientStopCollection)(const D2D1_GRADIENT_STOP* s, UINT32 n, D2D1_GAMMA g, D2D1_EXTEND_MODE m, ID2D1GradientStopCollection** out) override { return real_.CreateGradientStopCollection(s, n, g, m, out); }
    STDMETHOD(CreateLinearGradientBrush)(const D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES* l, const D2D1_BRUSH_PROPERTIES* b, ID2D1GradientStopCollection* s, ID2D1LinearGradientBrush** out) override { return real_.CreateLinearGradientBrush(l, b, s, out); }
    STDMETHOD(CreateBitmap)(D2D1_SIZE_U, const void*, UINT32, const D2D1_BITMAP_PROPERTIES*, ID2D1Bitmap**) override { return E_NOTIMPL; }
    STDMETHOD(CreateBitmapFromWicBitmap)(IWICBitmapSource*, const D2D1_BITMAP_PROPERTIES*, ID2D1Bitmap**) override { return E_NOTIMPL; }
    STDMETHOD(CreateSharedBitmap)(REFIID, void*, const D2D1_BITMAP_PROPERTIES*, ID2D1Bitmap**) override { return E_NOTIMPL; }
    STDMETHOD(CreateBitmapBrush)(ID2D1Bitmap*, const D2D1_BITMAP_BRUSH_PROPERTIES*, const D2D1_BRUSH_PROPERTIES*, ID2D1BitmapBrush**) override { return E_NOTIMPL; }
    STDMETHOD(CreateRadialGradientBrush)(const D2D1_RADIAL_GRADIENT_BRUSH_PROPERTIES*, const D2D1_BRUSH_PROPERTIES*, ID2D1GradientStopCollection*, ID2D1RadialGradientBrush**) override { return E_NOTIMPL; }
    STDMETHOD(CreateCompatibleRenderTarget)(const D2D1_SIZE_F*, const D2D1_SIZE_U*, const D2D1_PIXEL_FORMAT*, D2D1_COMPATIBLE_RENDER_TARGET_OPTIONS, ID2D1BitmapRenderTarget**) override { return E_NOTIMPL; }
    STDMETHOD(CreateLayer)(const D2D1_SIZE_F*, ID2D1Layer**) override { return E_NOTIMPL; }
    STDMETHOD(CreateMesh)(ID2D1Mesh**) override { return E_NOTIMPL; }

    // Shapes.
    STDMETHOD_(void, DrawLine)(D2D1_POINT_2F a, D2D1_POINT_2F b, ID2D1Brush* ink, FLOAT w, ID2D1StrokeStyle* st) override {
        PicShape s;
        if (!stroke(s, ink, w, st)) return;
        // A line that goes on where the last one ended makes one path with it: a trace stays one line.
        if (!p_.shapes.empty()) {
            PicShape& q = p_.shapes.back();
            if (!q.fill && q.colour == s.colour && q.width == s.width && q.roundCaps == s.roundCaps && q.dash == s.dash && q.clipped == s.clipped &&
                q.clip.x0 == s.clip.x0 && q.clip.y0 == s.clip.y0 && q.clip.x1 == s.clip.x1 && q.clip.y1 == s.clip.y1 &&
                q.ops.size() == q.pts.size() && q.ops.back() == 'L' && q.pts.back().x == a.x && q.pts.back().y == a.y) {
                q.ops += 'L';
                q.pts.push_back({ b.x, b.y });
                return;
            }
        }
        s.ops = "ML";
        s.pts = { { a.x, a.y }, { b.x, b.y } };
        p_.shapes.push_back(std::move(s));
    }
    STDMETHOD_(void, DrawRectangle)(const D2D1_RECT_F* r, ID2D1Brush* ink, FLOAT w, ID2D1StrokeStyle* st) override {
        PicShape s;
        if (stroke(s, ink, w, st)) rectangle(s, *r);
    }
    STDMETHOD_(void, FillRectangle)(const D2D1_RECT_F* r, ID2D1Brush* ink) override {
        PicShape s;
        if (filled(s, ink)) rectangle(s, *r);
    }
    STDMETHOD_(void, DrawRoundedRectangle)(const D2D1_ROUNDED_RECT* r, ID2D1Brush* ink, FLOAT w, ID2D1StrokeStyle* st) override { DrawGeometry(rounded(r).Get(), ink, w, st); }
    STDMETHOD_(void, FillRoundedRectangle)(const D2D1_ROUNDED_RECT* r, ID2D1Brush* ink) override { FillGeometry(rounded(r).Get(), ink, nullptr); }
    STDMETHOD_(void, DrawEllipse)(const D2D1_ELLIPSE* e, ID2D1Brush* ink, FLOAT w, ID2D1StrokeStyle* st) override { DrawGeometry(ellipse(e).Get(), ink, w, st); }
    STDMETHOD_(void, FillEllipse)(const D2D1_ELLIPSE* e, ID2D1Brush* ink) override { FillGeometry(ellipse(e).Get(), ink, nullptr); }
    STDMETHOD_(void, DrawGeometry)(ID2D1Geometry* g, ID2D1Brush* ink, FLOAT w, ID2D1StrokeStyle* st) override {
        PicShape s;
        if (g != nullptr && stroke(s, ink, w, st)) geometry(s, g);
    }
    STDMETHOD_(void, FillGeometry)(ID2D1Geometry* g, ID2D1Brush* ink, ID2D1Brush*) override {
        PicShape s;
        if (g != nullptr && filled(s, ink)) geometry(s, g);
    }
    STDMETHOD_(void, DrawTextLayout)(D2D1_POINT_2F at, IDWriteTextLayout* t, ID2D1Brush* ink, D2D1_DRAW_TEXT_OPTIONS) override {
        text_ = ink;
        if (t != nullptr) t->Draw(nullptr, this, at.x, at.y);
    }
    STDMETHOD_(void, PushAxisAlignedClip)(const D2D1_RECT_F* r, D2D1_ANTIALIAS_MODE) override {
        Rc c = { r->left, r->top, r->right, r->bottom };
        if (!clips_.empty()) {
            const Rc& o = clips_.back();
            c = { std::max(c.x0, o.x0), std::max(c.y0, o.y0), std::min(c.x1, o.x1), std::min(c.y1, o.y1) };
        }
        clips_.push_back(c);
    }
    STDMETHOD_(void, PopAxisAlignedClip)() override {
        if (!clips_.empty()) clips_.pop_back();
    }
    // Not used by what is recorded.
    STDMETHOD_(void, DrawText)(const WCHAR*, UINT32, IDWriteTextFormat*, const D2D1_RECT_F*, ID2D1Brush*, D2D1_DRAW_TEXT_OPTIONS, DWRITE_MEASURING_MODE) override {}
    STDMETHOD_(void, DrawGlyphRun)(D2D1_POINT_2F, const DWRITE_GLYPH_RUN*, ID2D1Brush*, DWRITE_MEASURING_MODE) override {}
    STDMETHOD_(void, FillMesh)(ID2D1Mesh*, ID2D1Brush*) override {}
    STDMETHOD_(void, FillOpacityMask)(ID2D1Bitmap*, ID2D1Brush*, D2D1_OPACITY_MASK_CONTENT, const D2D1_RECT_F*, const D2D1_RECT_F*) override {}
    STDMETHOD_(void, DrawBitmap)(ID2D1Bitmap*, const D2D1_RECT_F*, FLOAT, D2D1_BITMAP_INTERPOLATION_MODE, const D2D1_RECT_F*) override {}
    STDMETHOD_(void, SetTransform)(const D2D1_MATRIX_3X2_F*) override {}
    STDMETHOD_(void, GetTransform)(D2D1_MATRIX_3X2_F* m) const override { *m = D2D1::Matrix3x2F::Identity(); }
    STDMETHOD_(void, SetAntialiasMode)(D2D1_ANTIALIAS_MODE) override {}
    STDMETHOD_(D2D1_ANTIALIAS_MODE, GetAntialiasMode)() const override { return D2D1_ANTIALIAS_MODE_PER_PRIMITIVE; }
    STDMETHOD_(void, SetTextAntialiasMode)(D2D1_TEXT_ANTIALIAS_MODE) override {}
    STDMETHOD_(D2D1_TEXT_ANTIALIAS_MODE, GetTextAntialiasMode)() const override { return D2D1_TEXT_ANTIALIAS_MODE_DEFAULT; }
    STDMETHOD_(void, SetTextRenderingParams)(IDWriteRenderingParams*) override {}
    STDMETHOD_(void, GetTextRenderingParams)(IDWriteRenderingParams** out) const override { *out = nullptr; }
    STDMETHOD_(void, SetTags)(D2D1_TAG, D2D1_TAG) override {}
    STDMETHOD_(void, GetTags)(D2D1_TAG*, D2D1_TAG*) const override {}
    STDMETHOD_(void, PushLayer)(const D2D1_LAYER_PARAMETERS*, ID2D1Layer*) override {}
    STDMETHOD_(void, PopLayer)() override {}
    STDMETHOD(Flush)(D2D1_TAG*, D2D1_TAG*) override { return S_OK; }
    STDMETHOD_(void, SaveDrawingState)(ID2D1DrawingStateBlock*) const override {}
    STDMETHOD_(void, RestoreDrawingState)(ID2D1DrawingStateBlock*) override {}
    STDMETHOD_(void, Clear)(const D2D1_COLOR_F*) override {}
    STDMETHOD_(void, BeginDraw)() override {}
    STDMETHOD(EndDraw)(D2D1_TAG*, D2D1_TAG*) override { return S_OK; }
    STDMETHOD_(D2D1_PIXEL_FORMAT, GetPixelFormat)() const override { return real_.GetPixelFormat(); }
    STDMETHOD_(void, SetDpi)(FLOAT, FLOAT) override {}
    STDMETHOD_(void, GetDpi)(FLOAT* x, FLOAT* y) const override { *x = *y = 96; }
    STDMETHOD_(D2D1_SIZE_F, GetSize)() const override { return { p_.w, p_.h }; }
    STDMETHOD_(D2D1_SIZE_U, GetPixelSize)() const override { return { static_cast<UINT32>(p_.w), static_cast<UINT32>(p_.h) }; }
    STDMETHOD_(UINT32, GetMaximumBitmapSize)() const override { return 16384; }
    STDMETHOD_(BOOL, IsSupported)(const D2D1_RENDER_TARGET_PROPERTIES*) const override { return TRUE; }

    // IDWriteTextRenderer: the letters become shapes.
    STDMETHOD(IsPixelSnappingDisabled)(void*, BOOL* off) override { *off = TRUE; return S_OK; }
    STDMETHOD(GetCurrentTransform)(void*, DWRITE_MATRIX* m) override { *m = { 1, 0, 0, 1, 0, 0 }; return S_OK; }
    STDMETHOD(GetPixelsPerDip)(void*, FLOAT* v) override { *v = 1; return S_OK; }
    STDMETHOD(DrawGlyphRun)(void*, FLOAT x, FLOAT y, DWRITE_MEASURING_MODE, const DWRITE_GLYPH_RUN* r, const DWRITE_GLYPH_RUN_DESCRIPTION* d, IUnknown*) override {
        PicShape s;
        if (!filled(s, text_)) return S_OK;
        Outline o(s, x, y);
        r->fontFace->GetGlyphRunOutline(r->fontEmSize, r->glyphIndices, r->glyphAdvances, r->glyphOffsets, r->glyphCount, r->isSideways, (r->bidiLevel & 1) != 0, &o);
        if (!s.pts.empty()) p_.shapes.push_back(std::move(s));
        if (d != nullptr && d->string != nullptr) p_.texts.push_back({ x, y, r->fontEmSize, std::wstring(d->string, d->stringLength) });
        return S_OK;
    }
    STDMETHOD(DrawUnderline)(void*, FLOAT, FLOAT, const DWRITE_UNDERLINE*, IUnknown*) override { return S_OK; }
    STDMETHOD(DrawStrikethrough)(void*, FLOAT, FLOAT, const DWRITE_STRIKETHROUGH*, IUnknown*) override { return S_OK; }
    STDMETHOD(DrawInlineObject)(void*, FLOAT, FLOAT, IDWriteInlineObject*, BOOL, BOOL, IUnknown*) override { return S_OK; }

private:
    bool filled(PicShape& s, ID2D1Brush* ink) {
        ComPtr<ID2D1SolidColorBrush> solid;
        if (ink == nullptr || FAILED(ink->QueryInterface(IID_PPV_ARGS(&solid)))) return false;
        const D2D1_COLOR_F c = solid->GetColor();
        const auto part = [](float v) { return static_cast<uint32_t>(std::clamp(v, 0.0f, 1.0f) * 255 + 0.5f); };
        s.colour = part(c.a * solid->GetOpacity()) << 24 | part(c.r) << 16 | part(c.g) << 8 | part(c.b);
        if (!clips_.empty()) {
            s.clipped = true;
            s.clip = clips_.back();
            if (s.clip.w() <= 0 || s.clip.h() <= 0) return false;
        }
        return s.colour >> 24 != 0;
    }
    bool stroke(PicShape& s, ID2D1Brush* ink, float w, ID2D1StrokeStyle* st) {
        s.fill = false;
        s.width = w;
        if (st != nullptr) {
            s.roundCaps = st->GetStartCap() == D2D1_CAP_STYLE_ROUND;
            switch (st->GetDashStyle()) {
                case D2D1_DASH_STYLE_SOLID: break;
                case D2D1_DASH_STYLE_DOT: s.dash = { 0.1f, 2 }; break;
                case D2D1_DASH_STYLE_CUSTOM:
                    s.dash.resize(st->GetDashesCount());
                    st->GetDashes(s.dash.data(), st->GetDashesCount());
                    break;
                default: s.dash = { 2, 2 }; break;
            }
            for (float& d : s.dash) d *= w;
        }
        return w > 0 && filled(s, ink);
    }
    void rectangle(PicShape& s, const D2D1_RECT_F& r) {
        s.ops = "MLLLZ";
        s.pts = { { r.left, r.top }, { r.right, r.top }, { r.right, r.bottom }, { r.left, r.bottom } };
        p_.shapes.push_back(std::move(s));
    }
    void geometry(PicShape& s, ID2D1Geometry* g) {
        Outline o(s, 0, 0);
        g->Simplify(D2D1_GEOMETRY_SIMPLIFICATION_OPTION_CUBICS_AND_LINES, nullptr, 0.01f, &o);
        if (!s.pts.empty()) p_.shapes.push_back(std::move(s));
    }
    ComPtr<ID2D1Geometry> rounded(const D2D1_ROUNDED_RECT* r) {
        ComPtr<ID2D1Factory> f;
        ComPtr<ID2D1RoundedRectangleGeometry> g;
        real_.GetFactory(&f);
        f->CreateRoundedRectangleGeometry(r, &g);
        return g;
    }
    ComPtr<ID2D1Geometry> ellipse(const D2D1_ELLIPSE* e) {
        ComPtr<ID2D1Factory> f;
        ComPtr<ID2D1EllipseGeometry> g;
        real_.GetFactory(&f);
        f->CreateEllipseGeometry(e, &g);
        return g;
    }

    Picture& p_;
    ID2D1RenderTarget& real_;
    ID2D1Brush* text_ = nullptr;
    std::vector<Rc> clips_;
};

}  // namespace

bool record(Picture& p, const std::function<void(ID2D1RenderTarget&, StyleCache&)>& draw) {
    ComPtr<ID2D1Factory> f;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, f.GetAddressOf()))) return false;
    ComPtr<ID2D1DCRenderTarget> real;   // bound to nothing: it only makes the brushes
    const D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96, 96);
    if (FAILED(f->CreateDCRenderTarget(&props, &real))) return false;
    Recorder r(p, *real.Get());
    StyleCache sc;
    draw(r, sc);
    return true;
}

}  // namespace ohm
