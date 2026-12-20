// src/app/render_bode.cpp - the Bode plot: gain solid, phase dashed, the -3 dB point.
#include "render_internal.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace ohm {

namespace {

using Microsoft::WRL::ComPtr;

/// The trace colour of a probe, in the document order of the probes.
uint32_t probeColor(const Editor& e, const std::string& id) {
    const std::vector<std::string> ids = e.probeIds();
    const auto it = std::find(ids.begin(), ids.end(), id);
    return theme::traceColor(it == ids.end() ? 0 : static_cast<int>(it - ids.begin()));
}

}  // namespace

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
    // Only finite values count: a probe the source cannot reach (a multiplier at rest, say) is -infinity dB.
    for (const auto& kv : b.db)
        for (double v : kv.second)
            if (std::isfinite(v)) dbLo = std::min(dbLo, v), dbHi = std::max(dbHi, v);
    for (const auto& kv : b.phaseDeg)
        for (double v : kv.second)
            if (std::isfinite(v)) phLo = std::min(phLo, v), phHi = std::max(phHi, v);
    if (!(dbHi >= dbLo) || !std::isfinite(lLo) || !std::isfinite(lHi) || lHi <= lLo) {
        drawText(rt, sc, L"No signal from " + wide(b.source) + L" reaches the probes in a small-signal sweep around the operating point "
                         L"(a multiplier or a switch at rest blocks it). The scope shows what the circuit does.",
                 plot.x0 + 12, plot.y0 + plot.h() / 2 - 8, theme::kDim, theme::kFontSmall, plot.w() - 24);
        return;
    }
    dbLo = std::max(dbLo, dbHi - 240);   // the plot's depth: 240 dB at most
    if (!(phHi >= phLo)) phLo = -180, phHi = 180;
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
        v = std::isfinite(v) ? std::clamp(v, dbLo, dbHi) : dbLo;
        return plot.y1 - static_cast<float>((v - dbLo) / (dbHi - dbLo) * plot.h());
    };
    const auto yDeg = [&](double v) {
        v = std::isfinite(v) ? std::clamp(v, phLo, phHi) : (phLo + phHi) / 2;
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

    // Gain solid, phase dashed, and the -3 dB point when there is one.  A probe no signal reaches is not drawn: it is
    // named in the corner instead.
    std::wstring dead;
    for (const auto& kv : b.db) {
        const uint32_t col = probeColor(e, kv.first);
        const std::vector<double>& db = kv.second;
        if (std::none_of(db.begin(), db.end(), [](double v) { return std::isfinite(v); })) {
            dead += (dead.empty() ? L"" : L", ") + wide(kv.first);
            continue;
        }
        std::vector<D2D1_POINT_2F> pts;
        pts.reserve(db.size());
        for (size_t i = 0; i < db.size() && i < b.freqs.size(); ++i) pts.push_back({xFor(b.freqs[i]), yDb(db[i])});
        ID2D1SolidColorBrush* gainInk = sc.brush(rt, col);
        for (size_t i = 0; i + 1 < pts.size(); ++i)
            if (std::isfinite(db[i]) && std::isfinite(db[i + 1])) rt.DrawLine(pts[i], pts[i + 1], gainInk, 0.5f + static_cast<float>(s.prefs.traceWidth));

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
    if (!dead.empty())
        drawText(rt, sc, L"No signal from " + wide(b.source) + L" reaches " + dead + L" (a multiplier or a switch at rest blocks it)",
                 plot.x0 + 10, plot.y0 + 6, theme::kDim, theme::kFontSmall, plot.w() - 20);
}

}  // namespace ohm