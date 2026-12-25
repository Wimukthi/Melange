// src/app/symbols_internal.h - the drawing context of the symbols (symbols*.cpp).
#pragma once
#include "symbols.h"

#include <d2d1.h>
#include <d2d1helper.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace ohm::symbols {

using Microsoft::WRL::ComPtr;

/// The drawing context: the transform from grid offsets to screen points and the primitives.
struct Ctx {
    ID2D1RenderTarget* rt;
    ID2D1Factory* fac;
    const SymbolSpec& d;
    ID2D1Brush* ink;

    /// The round-join stroke style for the stroked path geometries, created on first use, so that
    /// sharp corners do not grow miter spikes.
    mutable ComPtr<ID2D1StrokeStyle> roundStroke;

    ID2D1StrokeStyle* roundJoin() const {
        if (roundStroke) return roundStroke.Get();
        if (!fac) return nullptr;
        const D2D1_STROKE_STYLE_PROPERTIES sp = D2D1::StrokeStyleProperties(
            D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND, 10.0f,
            D2D1_DASH_STYLE_SOLID, 0.0f);
        if (FAILED(fac->CreateStrokeStyle(&sp, nullptr, 0, &roundStroke))) roundStroke.Reset();
        return roundStroke.Get();
    }

    /// A grid offset (relative to the part's centre) as a screen point, rotation applied.
    D2D1_POINT_2F pt(double gx, double gy) const {
        double x = d.rot & 4 ? -gx : gx, y = gy;
        const int k = d.rot & 3;
        for (int i = 0; i < k; ++i) {
            const double t = -y;
            y = x;
            x = t;
        }
        return {static_cast<float>(d.cx + x * d.scale), static_cast<float>(d.cy + y * d.scale)};
    }

    /// A grid offset as a screen point WITHOUT the rotation: what the waveform inside a source
    /// uses, so that it stays upright whatever the rotation.
    D2D1_POINT_2F upright(double gx, double gy) const {
        return {static_cast<float>(d.cx + gx * d.scale), static_cast<float>(d.cy + gy * d.scale)};
    }

    void line(double ax, double ay, double bx, double by) const {
        rt->DrawLine(pt(ax, ay), pt(bx, by), ink, d.width);
    }

    void poly(const std::vector<std::pair<double, double>>& pts) const {
        std::vector<D2D1_POINT_2F> sp;
        sp.reserve(pts.size());
        for (const auto& p : pts) sp.push_back(pt(p.first, p.second));
        for (size_t i = 0; i + 1 < sp.size(); ++i) rt->DrawLine(sp[i], sp[i + 1], ink, d.width);
    }

    void upoly(const std::vector<std::pair<double, double>>& pts) const {
        std::vector<D2D1_POINT_2F> sp;
        sp.reserve(pts.size());
        for (const auto& p : pts) sp.push_back(upright(p.first, p.second));
        for (size_t i = 0; i + 1 < sp.size(); ++i) rt->DrawLine(sp[i], sp[i + 1], ink, d.width);
    }

    /// A filled triangle through three screen points; `with` another brush than the ink.
    void fillTri(const D2D1_POINT_2F& a, const D2D1_POINT_2F& b, const D2D1_POINT_2F& c, ID2D1Brush* with = nullptr) const {
        if (!fac) return;
        ComPtr<ID2D1PathGeometry> geo;
        if (FAILED(fac->CreatePathGeometry(&geo))) return;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(geo->Open(&sink))) return;
        sink->SetFillMode(D2D1_FILL_MODE_WINDING);
        sink->BeginFigure(a, D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLine(b);
        sink->AddLine(c);
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        sink->Close();
        rt->FillGeometry(geo.Get(), with != nullptr ? with : ink);
    }

    /// The outline of a closed triangle through three screen points.
    void strokeTri(const D2D1_POINT_2F& a, const D2D1_POINT_2F& b, const D2D1_POINT_2F& c) const {
        if (!fac) return;
        ComPtr<ID2D1PathGeometry> geo;
        if (FAILED(fac->CreatePathGeometry(&geo))) return;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(geo->Open(&sink))) return;
        sink->BeginFigure(a, D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLine(b);
        sink->AddLine(c);
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        sink->Close();
        rt->DrawGeometry(geo.Get(), ink, d.width, roundJoin());
    }

    /// A filled triangle with its tip at (tip) and its base L behind it, direction dir (grid units).
    void arrowTip(double tipX, double tipY, double dirX, double dirY, double len) const {
        const double n = std::sqrt(dirX * dirX + dirY * dirY);
        if (n <= 0) return;
        dirX /= n;
        dirY /= n;
        const double bx = tipX - dirX * len, by = tipY - dirY * len;
        const double px = -dirY * len * 0.45, py = dirX * len * 0.45;
        fillTri(pt(tipX, tipY), pt(bx + px, by + py), pt(bx - px, by - py));
    }

    void circle(double gx, double gy, double r) const {
        const D2D1_POINT_2F c = pt(gx, gy);
        rt->DrawEllipse(D2D1::Ellipse(c, static_cast<float>(r * d.scale), static_cast<float>(r * d.scale)),
                        ink, d.width);
    }

    void dot(double gx, double gy, double r) const {
        const D2D1_POINT_2F c = pt(gx, gy);
        rt->FillEllipse(D2D1::Ellipse(c, static_cast<float>(r * d.scale), static_cast<float>(r * d.scale)), ink);
    }

    /// A "+" or "-" glyph, upright on screen, centred at a grid position.
    void sign(double gx, double gy, bool plus) const {
        const D2D1_POINT_2F c = pt(gx, gy);
        const float a = static_cast<float>(0.3 * d.scale);
        rt->DrawLine({c.x - a, c.y}, {c.x + a, c.y}, ink, d.width);
        if (plus) rt->DrawLine({c.x, c.y - a}, {c.x, c.y + a}, ink, d.width);
    }
};

/// The digital parts (symbols_logic.cpp).
void gate(const Ctx& c);
void inverter(const Ctx& c);
void flipFlop(const Ctx& c, bool jk);
void clock(const Ctx& c);
void pwm(const Ctx& c);
void mcu(const Ctx& c);

}  // namespace ohm::symbols
