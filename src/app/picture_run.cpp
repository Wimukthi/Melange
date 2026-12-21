// src/app/picture_run.cpp - the analysis behind a picture of the Results tab (picture.h pictureRun).
#include "overview.h"
#include "picture.h"
#include "viewer_spread.h"
#include "../core/sch_analysis.h"

#include <cstdlib>

namespace ohm {

bool pictureRun(UiState& ui, Editor& ed, std::string simulate, bool cursors, std::vector<SimRun>& runs) {
    Schematic withRun = ed.doc();
    int chosen = withRun.analyses.empty() ? -1 : 0, histogram = -1;
    if (const size_t colon = simulate.find(':'); colon != std::string::npos) {
        histogram = std::atoi(simulate.c_str() + colon + 1);
        simulate.resize(colon);
    }
    const bool fft = simulate == "spectrum";
    if (fft) simulate = "tran";
    if (!simulate.empty()) {
        chosen = -1;
        for (Analysis::Type t : { Analysis::Type::OP, Analysis::Type::DC, Analysis::Type::AC, Analysis::Type::Tran, Analysis::Type::Noise, Analysis::Type::TF,
                                  Analysis::Type::Sens })
            if (simulate == analysisKeyword(t)) {
                for (size_t k = 0; k < withRun.analyses.size() && chosen < 0; ++k)
                    if (withRun.analyses[k].type == t) chosen = static_cast<int>(k);
                if (chosen < 0) {
                    withRun.analyses.push_back(defaultAnalysis(t, withRun));
                    chosen = static_cast<int>(withRun.analyses.size()) - 1;
                }
            }
        if (chosen < 0) return false;
        ed.load(withRun);
    }
    ui.analysis = chosen;
    if (chosen < 0) return true;
    const Analysis& a = withRun.analyses[static_cast<size_t>(chosen)];
    SimRun r;
    r.id = 1;
    r.analysis = chosen;
    r.title = analysisSummary(a);
    r.type = a.type;
    r.running = false;
    try {
        r.data = runSchematic(withRun, a);
        if (fft) r.data = transientSpectrum(r.data), r.type = Analysis::Type::AC, r.title = "Spectrum of " + r.title;
        if (histogram >= 0) {
            const std::vector<SpreadFigure> all = histogramChoices(Viewer{}, r.data, withRun);
            if (static_cast<size_t>(histogram) >= all.size()) return false;
            const SpreadFigure& f = all[static_cast<size_t>(histogram)];
            r.data = histogramOf(f), r.type = Analysis::Type::DC, r.title = "Histogram of " + figureTitle(f) + ": " + r.title;
        }
    } catch (const CircuitError& e) {
        r.error = e.what();
    }
    runs.push_back(std::move(r));
    syncViewer(ui.view, &runs.back(), withRun);
    updateFacts(ui, runs, withRun);
    if (cursors && viewerShown(ui.view)) setCursors(ui.view, runs.back().data, true);
    return true;
}

}  // namespace ohm
