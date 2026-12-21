// src/app/render_measure.cpp - the scope's measurement table under the channel bar: per measurement its channel's colour
// and name, the value on the screen shown, then the statistics since it was added: mean, minimum, maximum, standard
// deviation and how many screens.
#include "render_internal.h"

#include "engine_channels.h"
#include "engine_measure.h"
#include "scope_math.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace ohm {

void drawMeasures(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Engine& g, const Editor& e,
                  const std::vector<Curve>& curves, const std::vector<Channel>& chans) {
    if (s.measures.empty()) return;
    const float y0 = l.plot.y1 + theme::kChannelBarH, x0 = l.plot.x0, x1 = l.scope.x1 - 112;
    const float rowH = theme::kMeasureRowH;
    rt.FillRectangle(D2D1::RectF(x0, y0, l.scope.x1 - 6, y0 + measureTableH(s) - 4), sc.brush(rt, theme::mix(theme::kPanel, theme::kPlot, 0.5f)));
    // The columns: the name takes 30 %, the six numbers share the rest.
    const float nameW = (x1 - x0) * 0.30f, numW = (x1 - x0 - nameW) / 6;
    const wchar_t* heads[] = {L"Value", L"Mean", L"Min", L"Max", L"Std dev", L"Count"};
    drawText(rt, sc, L"Measurement", x0 + 6, y0 + 1, theme::kDim, theme::kFontTiny, nameW);
    for (int c = 0; c < 6; ++c) drawText(rt, sc, heads[c], x0 + nameW + numW * static_cast<float>(c), y0 + 1, theme::kDim, theme::kFontTiny, numW);
    // The value on the screen shown: a paused scope's window measures as shown.
    const double perDiv = shownPerDiv(s, g);
    const std::vector<std::string> ids = traceIds(s, e.probeIds());
    const Schematic whole = e.whole();
    for (size_t i = 0; i < s.measures.size(); ++i) {
        const ScopeMeasure& m = s.measures[i];
        const MeasureInfo* info = measureInfo(m.kind);
        if (info == nullptr) continue;
        const float y = y0 + rowH * static_cast<float>(i + 1);
        const auto at = std::find(ids.begin(), ids.end(), m.probe);
        const uint32_t col = at == ids.end() ? theme::kDim : theme::traceColor(static_cast<int>(at - ids.begin()));
        rt.FillEllipse(D2D1::Ellipse({x0 + 10, y + rowH / 2}, 3.5f, 3.5f), sc.brush(rt, col));
        std::string name = m.probe + " " + info->label;
        if (info->two) name = std::string(info->label) + " " + m.probe + " \xE2\x86\x92 " + m.probe2;
        drawText(rt, sc, wide(name), x0 + 18, y + 1, theme::kText, theme::kFontSmall, nameW - 18);
        const size_t k = static_cast<size_t>(std::find_if(curves.begin(), curves.end(), [&](const Curve& c) { return c.probe == m.probe; }) - curves.begin());
        const Channel ch = k < chans.size() ? chans[k] : scopeChannel(s, whole, m.probe);   // a math trace's unit comes with its curve
        const char* unit = unitOf(ch);
        const ScopeStats st = i < s.measureStats.size() ? s.measureStats[i] : ScopeStats{};
        const double nan = std::numeric_limits<double>::quiet_NaN();
        const double vals[] = {measureNow(m, curves, perDiv), st.n > 0 ? st.mean : nan, st.n > 0 ? st.min : nan, st.n > 0 ? st.max : nan,
                               st.n > 1 ? st.sdev() : nan};
        for (int c = 0; c < 5; ++c) {
            const MeasureUnit u = c == 4 && info->unit == MeasureUnit::Degrees ? MeasureUnit::Degrees : info->unit;
            drawText(rt, sc, wide(measureText(vals[c], u, unit)), x0 + nameW + numW * static_cast<float>(c), y + 1, c == 0 ? col : theme::kText,
                     theme::kFontSmall, numW - 4, c == 0 ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL);
        }
        drawText(rt, sc, std::to_wstring(st.n), x0 + nameW + numW * 5, y + 1, theme::kDim, theme::kFontSmall, numW);
    }
}

}  // namespace ohm
