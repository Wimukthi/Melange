// src/app/render_scope.cpp - the oscilloscope (grid, filled curve bands, zero markers, readouts,
// the value at the mouse) and the Bode plot (gain solid, phase dashed, the -3 dB point).
#include "render_internal.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace ohm {

namespace {

using Microsoft::WRL::ComPtr;

/// Fills the triangle a-b-c with a path geometry (the render target has no polygon fill).
void fillTriangle(ID2D1RenderTarget& rt, const D2D1_POINT_2F& a, const D2D1_POINT_2F& b, const D2D1_POINT_2F& c,
                  ID2D1Brush* ink) {
    ComPtr<ID2D1Factory> fac;
    rt.GetFactory(fac.GetAddressOf());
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
    rt.FillGeometry(geo.Get(), ink);
}

/// The trace colour of a probe, in the document order of the probes.
uint32_t probeColor(const Editor& e, const std::string& id) {
    const std::vector<std::string> ids = e.probeIds();
    const auto it = std::find(ids.begin(), ids.end(), id);
    return theme::traceColor(it == ids.end() ? 0 : static_cast<int>(it - ids.begin()));
}

/// The voltage a curve shows at a position in divisions, interpolated.  NaN when there is none.
double valueAtDiv(const Curve& c, double xdiv) {
    if (c.points.empty()) return std::nan("");
    const auto mid = [](const Curve::Point& p) { return 0.5 * (p.lo + p.hi); };
    for (size_t i = 1; i < c.points.size(); ++i) {
        if (c.points[i].x >= xdiv) {
            const double span = c.points[i].x - c.points[i - 1].x;
            const double u = span > 0 ? (xdiv - c.points[i - 1].x) / span : 0.0;
            return mid(c.points[i - 1]) + u * (mid(c.points[i]) - mid(c.points[i - 1]));
        }
    }
    return mid(c.points.back());
}

}  // namespace

void drawScopePanel(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e,
                    const Engine& g) {
    (void)e;  // the readout rows take their names from the curves
    const Rc& panel = l.scope;
    const Rc& plot = l.plot;
    // The time base in the header, and PAUSED while the scope is paused.
    const std::wstring tbText = num(g.secondsPerDiv(), "s") + L"/div";
    float tbW = 0, tbH = 0;
    textSize(sc, tbText, theme::kFontSmall, DWRITE_FONT_WEIGHT_NORMAL, tbW, tbH);
    drawText(rt, sc, L"Time base  ", panel.x0 + 8, panel.y0 + 3, theme::kDim, theme::kFontSmall, 200.0f);
    drawText(rt, sc, tbText, panel.x0 + 86, panel.y0 + 3, theme::kText, theme::kFontSmall, 300.0f);
    if (s.scopePaused)
        drawText(rt, sc, L"PAUSED", panel.x0 + 86 + tbW + 14, panel.y0 + 3, theme::kAccent, theme::kFontSmall,
                 200.0f);

    // The plot background and the 10 x 8 grid.
    rt.FillRectangle(D2D1::RectF(plot.x0, plot.y0, plot.x1, plot.y1), sc.brush(rt, theme::kPlot));
    const float divW = plot.w() / 10.0f, divH = plot.h() / 8.0f;
    ID2D1SolidColorBrush* gridInk = sc.brush(rt, theme::kPlotGrid);
    ID2D1SolidColorBrush* midInk = sc.brush(rt, theme::kPlotAxis);
    for (int i = 0; i <= 10; ++i) {
        const float x = plot.x0 + i * divW;
        rt.DrawLine({x, plot.y0}, {x, plot.y1}, i == 5 ? midInk : gridInk, 1.0f);
    }
    for (int i = 0; i <= 8; ++i) {
        const float y = plot.y0 + i * divH;
        rt.DrawLine({plot.x0, y}, {plot.x1, y}, i == 4 ? midInk : gridInk, 1.0f);
    }
    rt.DrawRectangle(D2D1::RectF(plot.x0 + 0.5f, plot.y0 + 0.5f, plot.x1 - 0.5f, plot.y1 - 0.5f), gridInk, 1.0f);

    const std::vector<Curve>& curves = s.scopePaused ? s.frozen : g.scope();
    bool any = false;
    for (const Curve& c : curves)
        if (!c.points.empty()) any = true;
    if (!any) {
        drawText(rt, sc, L"No signal yet.  Place a probe with T, then press Run.", plot.x0 + 12,
                 plot.y0 + plot.h() / 2 - 8, theme::kPlotText, theme::kFontSmall, plot.w() - 24);
        return;
    }

    // Every curve is a polygon: the points connected with straight lines, the area between the hi
    // line and the lo line filled in one path geometry, its outline stroked 1.5 wide with round
    // joins, all clipped to the plot rectangle.
    rt.PushAxisAlignedClip(D2D1::RectF(plot.x0, plot.y0, plot.x1, plot.y1), D2D1_ANTIALIAS_MODE_ALIASED);
    {
        ComPtr<ID2D1Factory> fac;
        rt.GetFactory(fac.GetAddressOf());
        ComPtr<ID2D1StrokeStyle> stroke;
        const D2D1_STROKE_STYLE_PROPERTIES sp = D2D1::StrokeStyleProperties(
            D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND, 10.0f,
            D2D1_DASH_STYLE_SOLID, 0.0f);
        if (fac && FAILED(fac->CreateStrokeStyle(&sp, nullptr, 0, &stroke))) stroke.Reset();
        for (size_t k = 0; k < curves.size(); ++k) {
            const Curve& c = curves[k];
            if (c.points.empty() || !fac) continue;
            const double vpd = c.voltsPerDiv > 0 ? c.voltsPerDiv : 1.0;
            const auto xFor = [&](const Curve::Point& p) {
                return plot.x0 + static_cast<float>(p.x) * divW;
            };
            const auto yFor = [&](double v) {
                return plot.y0 + plot.h() / 2 - static_cast<float>((v - c.centre) / vpd * (plot.h() / 8.0));
            };
            ID2D1SolidColorBrush* ink = sc.brush(rt, theme::traceColor(static_cast<int>(k)));
            ComPtr<ID2D1PathGeometry> geo;
            if (FAILED(fac->CreatePathGeometry(&geo))) continue;
            ComPtr<ID2D1GeometrySink> sink;
            if (FAILED(geo->Open(&sink))) continue;
            sink->SetFillMode(D2D1_FILL_MODE_WINDING);
            sink->BeginFigure({xFor(c.points.front()), yFor(c.points.front().hi)}, D2D1_FIGURE_BEGIN_FILLED);
            for (size_t i = 1; i < c.points.size(); ++i) sink->AddLine({xFor(c.points[i]), yFor(c.points[i].hi)});
            for (size_t i = c.points.size(); i-- > 0;) sink->AddLine({xFor(c.points[i]), yFor(c.points[i].lo)});
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            rt.FillGeometry(geo.Get(), ink);
            const float width = static_cast<float>(s.prefs.traceWidth);
            if (stroke && s.prefs.glow != 0)
                for (const float spread : { 9.0f, 5.0f }) rt.DrawGeometry(geo.Get(), sc.brush(rt, (theme::traceColor(static_cast<int>(k)) & 0x00FFFFFFu) | 0x26000000u), width + spread, stroke.Get());
            if (stroke) rt.DrawGeometry(geo.Get(), ink, width, stroke.Get());
            // The zero marker at the left edge, in the trace colour.
            const float zy = yFor(0.0);
            if (zy >= plot.y0 && zy <= plot.y1)
                fillTriangle(rt, {plot.x0, zy - 4}, {plot.x0 + 7, zy}, {plot.x0, zy + 4}, ink);
        }
    }
    rt.PopAxisAlignedClip();

    // One block per probe: the name and the volts per division in the trace colour, then the
    // measurements in kText.  When the blocks do not fit into the height, one line per probe with
    // the name, the volts per division and the peak-to-peak.
    const float colAll = theme::scopeReadoutWidth(panel.w());
    const float colX = panel.x1 - colAll + 8;
    const float colW = colAll - 16;
    const float lineH = 15.0f;
    const float blockH = 3 * lineH + 6;
    const bool compact = curves.size() * blockH > plot.h();
    float ry = plot.y0 + 4;
    for (size_t k = 0; k < curves.size(); ++k) {
        const Curve& c = curves[k];
        const uint32_t col = theme::traceColor(static_cast<int>(k));
        const double pp = c.m.max - c.m.min;
        const double noise = std::max(1e-9, 1e-5 * pp);
        const auto shown = [&](double v) { return std::abs(v) < noise ? 0.0 : v; };
        if (compact) {
            drawText(rt, sc, wide(c.probe) + L"   " + num(c.voltsPerDiv, "V") + L"/div   p-p " + num(pp, "V"),
                     colX, ry, col, theme::kFontSmall, colW);
            ry += lineH;
            continue;
        }
        drawText(rt, sc, wide(c.probe) + L"   " + num(c.voltsPerDiv, "V") + L"/div" +
                             (c.m.hasFreq ? L"   " + num(c.m.freq, "Hz") : std::wstring()),
                 colX, ry, col, theme::kFontSmall, colW);
        const std::wstring l2 = L"min " + num(shown(c.m.min), "V") + L"   max " + num(shown(c.m.max), "V");
        const std::wstring l3 = L"p-p " + num(pp, "V") + L"   mean " + num(shown(c.m.mean), "V");
        drawText(rt, sc, l2, colX, ry + lineH, theme::kText, theme::kFontSmall, colW);
        drawText(rt, sc, l3, colX, ry + 2 * lineH, theme::kText, theme::kFontSmall, colW);
        ry += blockH;
    }

    // The values at the mouse.
    if (s.mouseX >= plot.x0 && s.mouseX < plot.x1 && s.mouseY >= plot.y0 && s.mouseY < plot.y1) {
        const float xd = s.mouseX;
        rt.DrawLine({xd, plot.y0}, {xd, plot.y1}, sc.brush(rt, theme::mix(theme::kPlotText, theme::kPlot, 0.4f)), 1.0f);
        const double div = (xd - plot.x0) / divW;
        std::wstring head = num(div, "") + L" div";
        std::vector<std::wstring> rows;
        rows.reserve(curves.size());
        for (size_t k = 0; k < curves.size(); ++k) {
            const double v = valueAtDiv(curves[k], div);
            rows.push_back(wide(curves[k].probe) + L"  " + (v == v ? num(showV(v), "V") : std::wstring(L"--")));
        }
        float maxW = 60;
        float hh = 0;
        for (const std::wstring& r : rows) {
            float w = 0, h = 0;
            textSize(sc, r, theme::kFontTiny, DWRITE_FONT_WEIGHT_NORMAL, w, h);
            maxW = std::max(maxW, w);
            hh = std::max(hh, h);
        }
        float tx = xd + 12, ty = s.mouseY + 12;
        if (tx + maxW + 12 > panel.x1) tx = xd - maxW - 16;
        if (ty + hh * static_cast<float>(rows.size() + 1) + 10 > panel.y1) ty = s.mouseY - hh * static_cast<float>(rows.size() + 1) - 10;
        rt.FillRectangle(D2D1::RectF(tx - 5, ty - 3, tx + maxW + 8, ty + hh * static_cast<float>(rows.size() + 1) + 6),
                         sc.brush(rt, theme::mix(theme::kPlot, theme::kPlotText, 0.12)));
        drawText(rt, sc, head, tx, ty, theme::kPlotText, theme::kFontTiny, maxW + 10);
        for (size_t k = 0; k < rows.size(); ++k)
            drawText(rt, sc, rows[k], tx, ty + hh * static_cast<float>(k + 1),
                     theme::traceColor(static_cast<int>(k)), theme::kFontTiny, maxW + 10);
    }
}

void drawBodePanel(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e,
                   const BodeData& b) {
    const Rc& panel = l.scope;
    const Rc& plot = l.plot;
    drawText(rt, sc, L"Bode plot", panel.x0 + 8, panel.y0 + 3, theme::kDim, theme::kFontSmall, 200.0f);
    if (!b.source.empty())
        drawText(rt, sc, L"sweep " + wide(b.source), panel.x0 + 84, panel.y0 + 3, theme::kText, theme::kFontSmall,
                 300.0f);

    if (!b.error.empty() || b.freqs.size() < 2) {
        const std::wstring msg = !b.error.empty() ? wide(b.error)
                                 : b.computing    ? L"Computing..."
                                                  : L"Nothing to measure: the circuit has no AC source.";
        drawText(rt, sc, msg, plot.x0 + 12, plot.y0 + plot.h() / 2 - 8,
                 !b.error.empty() ? theme::kError : theme::kDim, theme::kFontSmall, plot.w() - 24);
        return;
    }

    // The ranges: decades on x, dB on the left, degrees on the right.
    double fLo = 1e30, fHi = -1e30;
    for (double f : b.freqs) {
        fLo = std::min(fLo, f);
        fHi = std::max(fHi, f);
    }
    const double lLo = std::log10(fLo), lHi = std::log10(fHi);
    double dbLo = 1e30, dbHi = -1e30, phLo = 1e30, phHi = -1e30;
    for (const auto& kv : b.db)
        for (double v : kv.second) {
            dbLo = std::min(dbLo, v);
            dbHi = std::max(dbHi, v);
        }
    for (const auto& kv : b.phaseDeg)
        for (double v : kv.second) {
            phLo = std::min(phLo, v);
            phHi = std::max(phHi, v);
        }
    if (dbHi - dbLo < 20) {
        const double m = (dbHi + dbLo) / 2;
        dbLo = m - 10;
        dbHi = m + 10;
    }
    dbLo = std::floor((dbLo - 4) / 10) * 10;
    dbHi = std::ceil((dbHi + 4) / 10) * 10;
    if (phHi - phLo < 90) {
        const double m = (phHi + phLo) / 2;
        phLo = m - 45;
        phHi = m + 45;
    }
    phLo = std::floor((phLo - 10) / 45) * 45;
    phHi = std::ceil((phHi + 10) / 45) * 45;

    const auto xFor = [&](double f) {
        return plot.x0 + static_cast<float>((std::log10(f) - lLo) / (lHi - lLo) * plot.w());
    };
    const auto yDb = [&](double v) {
        return plot.y1 - static_cast<float>((v - dbLo) / (dbHi - dbLo) * plot.h());
    };
    const auto yDeg = [&](double v) {
        return plot.y1 - static_cast<float>((v - phLo) / (phHi - phLo) * plot.h());
    };

    // The grid and the axis labels.
    rt.FillRectangle(D2D1::RectF(plot.x0, plot.y0, plot.x1, plot.y1), sc.brush(rt, theme::kPlot));
    ID2D1SolidColorBrush* gridInk = sc.brush(rt, theme::kPlotGrid);
    for (int dec = static_cast<int>(std::ceil(lLo)); dec <= static_cast<int>(std::floor(lHi)); ++dec) {
        const float x = xFor(std::pow(10.0, dec));
        rt.DrawLine({x, plot.y0}, {x, plot.y1}, gridInk, 1.0f);
        const std::wstring lab = dec == static_cast<int>(std::ceil(lLo)) ? num(std::pow(10.0, dec)) + L" Hz"
                                                                          : num(std::pow(10.0, dec));
        float w = 0, h = 0;
        textSize(sc, lab, theme::kFontTiny, DWRITE_FONT_WEIGHT_NORMAL, w, h);
        drawText(rt, sc, lab, x - w / 2, plot.y1 + 3, theme::kDim, theme::kFontTiny, 80.0f);
    }
    const double dbStep = dbHi - dbLo > 80 ? 20.0 : 10.0;
    for (double v = std::ceil(dbLo / dbStep) * dbStep; v <= dbHi + 0.01; v += dbStep) {
        const float y = yDb(v);
        rt.DrawLine({plot.x0, y}, {plot.x1, y}, gridInk, 1.0f);
        const std::wstring lab = num(v, "") + L" dB";
        float w = 0, h = 0;
        textSize(sc, lab, theme::kFontTiny, DWRITE_FONT_WEIGHT_NORMAL, w, h);
        drawText(rt, sc, lab, plot.x0 - w - 5, y - h / 2, theme::kDim, theme::kFontTiny, 40.0f);
    }
    for (double v = phLo; v <= phHi + 0.01; v += 45.0) {
        const float y = yDeg(v);
        const std::wstring lab = num(v, "") + L"\u00B0";
        float w = 0, h = 0;
        textSize(sc, lab, theme::kFontTiny, DWRITE_FONT_WEIGHT_NORMAL, w, h);
        drawText(rt, sc, lab, plot.x1 + 5, y - h / 2, theme::kDim, theme::kFontTiny, 40.0f);
    }
    rt.DrawRectangle(D2D1::RectF(plot.x0 + 0.5f, plot.y0 + 0.5f, plot.x1 - 0.5f, plot.y1 - 0.5f), gridInk, 1.0f);

    // The dashed stroke for the phase curves.
    ComPtr<ID2D1Factory> fac;
    rt.GetFactory(fac.GetAddressOf());
    ComPtr<ID2D1StrokeStyle> dash;
    const D2D1_STROKE_STYLE_PROPERTIES sp = D2D1::StrokeStyleProperties(
        D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND, 10.0f,
        D2D1_DASH_STYLE_DASH, 0.0f);
    if (fac && FAILED(fac->CreateStrokeStyle(&sp, nullptr, 0, &dash))) dash.Reset();

    // Gain solid, phase dashed, and the -3 dB point when there is one.
    for (const auto& kv : b.db) {
        const uint32_t col = probeColor(e, kv.first);
        const std::vector<double>& db = kv.second;
        std::vector<D2D1_POINT_2F> pts;
        pts.reserve(db.size());
        for (size_t i = 0; i < db.size() && i < b.freqs.size(); ++i) pts.push_back({xFor(b.freqs[i]), yDb(db[i])});
        ID2D1SolidColorBrush* gainInk = sc.brush(rt, col);
        for (size_t i = 0; i + 1 < pts.size(); ++i) rt.DrawLine(pts[i], pts[i + 1], gainInk, 0.5f + static_cast<float>(s.prefs.traceWidth));

        const auto it = b.phaseDeg.find(kv.first);
        if (it != b.phaseDeg.end() && it->second.size() >= 2 && dash) {
            std::vector<D2D1_POINT_2F> ph;
            ph.reserve(it->second.size());
            for (size_t i = 0; i < it->second.size() && i < b.freqs.size(); ++i)
                ph.push_back({xFor(b.freqs[i]), yDeg(it->second[i])});
            ID2D1SolidColorBrush* phInk = sc.brush(rt, theme::mix(col, theme::kPlot, 0.45f));
            for (size_t i = 0; i + 1 < ph.size(); ++i) rt.DrawLine(ph[i], ph[i + 1], phInk, 1.6f, dash.Get());
        }

        // The -3 dB point: the first falling crossing of 3 dB below the largest gain.
        double ref = -1e30;
        for (double v : db) ref = std::max(ref, v);
        for (size_t i = 1; i < db.size(); ++i) {
            if (db[i] <= ref - 3.0 && db[i - 1] > ref - 3.0) {
                const double u = (ref - 3.0 - db[i - 1]) / (db[i] - db[i - 1]);
                const double f = b.freqs[i - 1] + u * (b.freqs[i] - b.freqs[i - 1]);
                const float mx = xFor(f), my = yDb(ref - 3.0);
                ID2D1SolidColorBrush* ink = sc.brush(rt, col);
                rt.DrawEllipse(D2D1::Ellipse({mx, my}, 4.5f, 4.5f), ink, 1.6f);
                const std::wstring lab = num(f, "Hz");
                drawText(rt, sc, lab, std::min(mx + 8, plot.x1 - 60), my - 16, col, theme::kFontTiny, 90.0f);
                break;
            }
        }
    }
}

}  // namespace ohm