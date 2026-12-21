// src/app/render_results.cpp - the Results tab: the list of the document's analyses and the newest result of the
// chosen one: progress while it runs, its error, a table of values (operating point, transfer function,
// sensitivity) or the waveform viewer (render_viewer.cpp) for sweeps and transients.
#include "render_internal.h"
#include "viewer_spread.h"
#include "../core/sch_analysis.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace ohm {

void drawResultTable(ID2D1RenderTarget& rt, StyleCache& sc, const Rc& r, const Dataset& d) {
    struct Row {
        std::string name;
        std::wstring value;
    };
    std::vector<Row> rows;
    for (int pass = 0; pass < 2; ++pass)   // the node voltages first, then the currents and the rest
        for (const Signal& s : d.signals)
            if (!s.re.empty() && (s.name.rfind("V(", 0) == 0) == (pass == 0)) rows.push_back({ s.name, num(s.re[0], s.unit.c_str()) });
    for (const auto& [name, v] : d.totals) {
        char buf[40];
        std::snprintf(buf, sizeof buf, "%.6g", v);
        rows.push_back({ name, wide(buf) });
    }
    const float rowH = 18, colW = 250;
    float x = r.x0, y = r.y0;
    for (const Row& row : rows) {
        if (y + rowH > r.y1) {
            y = r.y0;
            x += colW;
            if (x + colW > r.x1 + 40) break;   // the rest does not fit
        }
        drawText(rt, sc, wide(row.name), x, y, theme::kDim, theme::kFontSmall, colW * 0.55f);
        drawText(rt, sc, row.value, x + colW * 0.55f, y, theme::kText, theme::kFontSmall, colW * 0.42f);
        y += rowH;
    }
    if (rows.empty()) drawText(rt, sc, L"The analysis gave no values.", r.x0, r.y0, theme::kDim, theme::kFontSmall, r.w());
}

void drawAnalysisRow(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover) {
    const uint32_t bg = b.on ? theme::mix(theme::kPanel, theme::kAccent, 0.22) : theme::mix(theme::kPanel, theme::kText, hover ? 0.10f : 0.04f);
    rt.FillRectangle(D2D1::RectF(b.r.x0, b.r.y0, b.r.x1, b.r.y1), sc.brush(rt, bg));
    if (b.on) rt.DrawRectangle(D2D1::RectF(b.r.x0 + 0.5f, b.r.y0 + 0.5f, b.r.x1 - 0.5f, b.r.y1 - 0.5f), sc.brush(rt, theme::kAccent), 1.0f);
    drawText(rt, sc, wide(b.label), b.r.x0 + 6, b.r.y0 + 4, theme::kText, theme::kFontSmall, b.r.w() - 10);
}

void drawResultsPanel(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e,
                      const std::vector<SimRun>& runs) {
    drawText(rt, sc, L"Analyses", l.scope.x0 + 8, l.scope.y0 + 3, theme::kDim, theme::kFontSmall, 200);
    const Rc& r = l.plot;
    if (e.doc().analyses.empty()) {
        drawText(rt, sc, L"This circuit has no analyses yet.", r.x0, r.y0 + 4, theme::kText, theme::kFont, r.w());
        drawText(rt, sc, L"Choose one in the Simulate menu: it is added with settings that suit the circuit and runs at once.", r.x0,
                 r.y0 + 26, theme::kDim, theme::kFontSmall, r.w());
        return;
    }
    const SimRun* run = shownRun(s, runs);
    const Analysis* a = s.analysis >= 0 && s.analysis < static_cast<int>(e.doc().analyses.size()) ? &e.doc().analyses[static_cast<size_t>(s.analysis)] : nullptr;
    if (run == nullptr) {
        drawText(rt, sc, a == nullptr ? L"Choose an analysis on the left." : L"Not run yet: press Run (F5). Its settings are in the properties.", r.x0,
                 r.y0 + 4, theme::kDim, theme::kFontSmall, r.w());
        return;
    }
    if (run->running) {
        const float bw = std::min(r.w(), 320.0f);
        drawText(rt, sc, wide(run->title) + L": running", r.x0, r.y0 + 4, theme::kText, theme::kFont, r.w());
        rt.DrawRectangle(D2D1::RectF(r.x0 + 0.5f, r.y0 + 28.5f, r.x0 + bw - 0.5f, r.y0 + 40.5f), sc.brush(rt, theme::kLine), 1.0f);
        rt.FillRectangle(D2D1::RectF(r.x0 + 2, r.y0 + 30, r.x0 + 2 + (bw - 4) * static_cast<float>(std::clamp(run->progress, 0.0, 1.0)), r.y0 + 39),
                         sc.brush(rt, theme::kAccent));
        drawText(rt, sc, std::to_wstring(static_cast<int>(run->progress * 100)) + L" %   Cancel stops it", r.x0, r.y0 + 46, theme::kDim, theme::kFontSmall, r.w());
        return;
    }
    if (!run->error.empty()) {
        drawText(rt, sc, wide(run->title), r.x0, r.y0 + 4, theme::kText, theme::kFont, r.w());
        drawText(rt, sc, wide(run->error), r.x0, r.y0 + 26, run->cancelled ? theme::kDim : theme::kError, theme::kFontSmall, r.w());
        return;
    }
    char took[48];
    std::snprintf(took, sizeof took, "   %zu point%s, %.3g s", run->data.x.size(), run->data.x.size() == 1 ? "" : "s", run->seconds);
    drawText(rt, sc, wide(run->title + took), l.list.x1 + 8, l.scope.y0 + 3, theme::kDim, theme::kFontSmall, l.scope.x1 - l.list.x1 - 300);
    if (!plotsRun(run)) {
        if (isSpread(run->data)) drawSpreadTable(rt, sc, r, run->data);
        else drawResultTable(rt, sc, r, run->data);
        return;
    }
    Viewer v = s.view;   // normally in step already; a copy that is, in case it is not
    if (e.prefix().empty()) syncViewer(v, run, e.doc());
    else syncViewer(v, run, e.whole());
    drawViewer(rt, sc, v, r, run->data, static_cast<float>(s.prefs.traceWidth));
    if (l.signals.h() > 0) drawText(rt, sc, L"Signals (click: show in the chosen pane)", l.signals.x0 + 2, l.signals.y0 - 17, theme::kDim, theme::kFontTiny, l.signals.w());
}

}  // namespace ohm
