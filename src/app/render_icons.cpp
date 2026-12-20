// src/app/render_icons.cpp - the icons of the toolbar's buttons: drawn with lines in a 16 x 16 box, so they are sharp
// at every DPI and take the theme's colours.
#include "render_internal.h"

#include <algorithm>
#include <initializer_list>

namespace ohm {

namespace {

struct Pen {
    ID2D1RenderTarget& rt;
    ID2D1Brush* ink;
    float x, y;   ///< the box's top left
    void path(std::initializer_list<D2D1_POINT_2F> pts, float w = 1.5f) const {
        const D2D1_POINT_2F* last = nullptr;
        for (const D2D1_POINT_2F& p : pts) {
            if (last != nullptr) rt.DrawLine({ x + last->x, y + last->y }, { x + p.x, y + p.y }, ink, w);
            last = &p;
        }
    }
    /// Part of a circle, angles in degrees clockwise from the right.
    void arc(float cx, float cy, float r, float from, float to) const {
        constexpr int kParts = 24;
        for (int i = 0; i < kParts; ++i) {
            const float a = (from + (to - from) * static_cast<float>(i) / kParts) * 0.0174533f;
            const float b = (from + (to - from) * static_cast<float>(i + 1) / kParts) * 0.0174533f;
            rt.DrawLine({ x + cx + r * std::cos(a), y + cy + r * std::sin(a) }, { x + cx + r * std::cos(b), y + cy + r * std::sin(b) }, ink, 1.5f);
        }
    }
    /// A filled triangle.
    void fill(D2D1_POINT_2F a, D2D1_POINT_2F b, D2D1_POINT_2F c) const {
        Microsoft::WRL::ComPtr<ID2D1Factory> f;
        rt.GetFactory(&f);
        Microsoft::WRL::ComPtr<ID2D1PathGeometry> g;
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> s;
        if (FAILED(f->CreatePathGeometry(&g)) || FAILED(g->Open(&s))) return;
        s->BeginFigure({ x + a.x, y + a.y }, D2D1_FIGURE_BEGIN_FILLED);
        s->AddLine({ x + b.x, y + b.y });
        s->AddLine({ x + c.x, y + c.y });
        s->EndFigure(D2D1_FIGURE_END_CLOSED);
        if (SUCCEEDED(s->Close())) rt.FillGeometry(g.Get(), ink);
    }
};

}  // namespace

void drawIcon(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, float x, float y, uint32_t color) {
    const auto brush = [&](uint32_t c) { return sc.brush(rt, b.enabled ? c : color); };
    const Pen p{ rt, sc.brush(rt, color), x, y };
    switch (b.act) {
        case Act::New:   // a sheet with a folded corner
            p.path({ { 9.5f, 1.5f }, { 3, 1.5f }, { 3, 14.5f }, { 13, 14.5f }, { 13, 5 }, { 9.5f, 1.5f }, { 9.5f, 5 }, { 13, 5 } });
            break;
        case Act::Open:   // an open folder
            p.path({ { 2, 13.5f }, { 2, 3 }, { 6, 3 }, { 7.5f, 5 }, { 13, 5 }, { 13, 7.5f } });
            p.path({ { 2, 13.5f }, { 4.5f, 7.5f }, { 15, 7.5f }, { 12.5f, 13.5f }, { 2, 13.5f } });
            break;
        case Act::Save:   // a floppy disk
            p.path({ { 2, 2 }, { 11.5f, 2 }, { 14, 4.5f }, { 14, 14 }, { 2, 14 }, { 2, 2 } });
            p.path({ { 5, 2 }, { 5, 5.5f }, { 10, 5.5f }, { 10, 2 } });
            p.path({ { 4.5f, 14 }, { 4.5f, 9 }, { 11.5f, 9 }, { 11.5f, 14 } });
            break;
        case Act::Undo:   // an arrow bent to the left, and to the right
            p.path({ { 2.5f, 6 }, { 10, 6 } });
            p.arc(10, 9.75f, 3.75f, -90, 90);
            p.path({ { 10, 13.5f }, { 6, 13.5f } });
            p.path({ { 6, 2.5f }, { 2.5f, 6 }, { 6, 9.5f } });
            break;
        case Act::Redo:
            p.path({ { 13.5f, 6 }, { 6, 6 } });
            p.arc(6, 9.75f, 3.75f, 90, 270);
            p.path({ { 6, 13.5f }, { 10, 13.5f } });
            p.path({ { 10, 2.5f }, { 13.5f, 6 }, { 10, 9.5f } });
            break;
        case Act::Run:
            if (b.on) {   // running: the square of Stop
                rt.FillRectangle(D2D1::RectF(x + 3.5f, y + 3.5f, x + 12.5f, y + 12.5f), brush(theme::kError));
            } else {
                Pen{ rt, brush(theme::kWirePos), x, y }.fill({ 4, 2 }, { 13.5f, 8 }, { 4, 14 });
            }
            break;
        case Act::Restart:   // a round arrow
            p.arc(8, 8.5f, 5.5f, -20, 265);
            p.fill({ 7, -0.2f }, { 12, 2.8f }, { 7, 6 });
            break;
        case Act::Fit:   // four corners
            p.path({ { 2, 5.5f }, { 2, 2 }, { 5.5f, 2 } });
            p.path({ { 10.5f, 2 }, { 14, 2 }, { 14, 5.5f } });
            p.path({ { 14, 10.5f }, { 14, 14 }, { 10.5f, 14 } });
            p.path({ { 5.5f, 14 }, { 2, 14 }, { 2, 10.5f } });
            rt.DrawRectangle(D2D1::RectF(x + 5.5f, y + 5.5f, x + 10.5f, y + 10.5f), p.ink, 1.3f);
            break;
        case Act::RealMode:   // a resistor's zigzag, with a coil after it when real
            if (b.on) p.path({ { 1, 8 }, { 3, 8 }, { 4, 5 }, { 6, 11 }, { 8, 5 }, { 9, 8 } });
            else p.path({ { 1, 8 }, { 3, 8 }, { 4.5f, 4.5f }, { 7.5f, 11.5f }, { 10.5f, 4.5f }, { 13.5f, 11.5f }, { 15, 8 } });
            if (b.on) {
                p.arc(11, 8, 1.8f, 180, 360);
                p.arc(14, 8, 1.8f, 180, 360);
            }
            break;
        case Act::Math:   // Analyze: a plot's axes with a response peaking and falling away
            p.path({ { 2, 1.5f }, { 2, 14 }, { 15, 14 } }, 1.3f);
            p.path({ { 3.5f, 11 }, { 6, 9.5f }, { 8, 5 }, { 9.5f, 3.5f }, { 11, 6 }, { 12.5f, 10 }, { 14.5f, 12 } });
            break;
        case Act::FindPart:   // a magnifying glass
            p.arc(6.75f, 6.75f, 4.5f, 0, 360);
            p.path({ { 10, 10 }, { 14.5f, 14.5f } }, 2.0f);
            break;
        default:
            break;
    }
}

}  // namespace ohm
