// src/app/app_analysis.cpp - the Simulate menu, the toolbar's Analyze menu and the Results tab: analyses run on the
// job pool with progress and cancel; the chosen analysis runs again by itself once its settings change (AutoRun), a
// shown AC sweep (the Bode plot) also after every change of the circuit (SimRun::live); the
// spectrum (FFT) of a transient run is a run of its own; the properties panel's rows edit a part or the analysis.
#include "app_internal.h"
#include "../core/sch_analysis.h"
#include "viewer_spread.h"


#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

namespace ohm {

namespace {


bool isSpectrum(const SimRun& r) { return r.title.rfind("Spectrum of ", 0) == 0; }

/// What the chosen analysis is: its type and every field, with how many analyses there are.
std::string signature(const Editor& ed, int i) {
    std::string s = std::to_string(static_cast<int>(ed.doc().analyses[static_cast<size_t>(i)].type));
    for (const Field& f : ed.analysisFields(i)) s += "|" + f.key + "=" + f.text;
    return s;
}

std::string seconds(double s) {
    char buf[32];
    std::snprintf(buf, sizeof buf, s < 10 ? "%.2f s" : "%.0f s", s);
    return buf;
}

}  // namespace

void App::pressField(const std::string& key) {
    const PanelTarget t = panelTarget(ui, ed);
    if (t.part >= 0 && key == "model") {
        openFinder(t.part);
        return;
    }
    for (const Field& f : panelFields(ui, ed)) {
        if (f.key != key) continue;
        if (!f.choice) {
            startEdit(t.part >= 0 ? t.part : kAnalysisEdit, key);
        } else if (t.part >= 0) {
            ed.stepField(t.part, key, 1);   // a choice field steps instead of typing
            sync();
        } else {
            std::string error;
            if (!ed.setAnalysisField(t.analysis, key, "", error)) say(error, true);
        }
        dirtyPicture_ = true;
        return;
    }
}

void App::simulate(Analysis::Type t) {
    int found = -1;
    for (size_t k = 0; k < ed.doc().analyses.size() && found < 0; ++k)
        if (ed.doc().analyses[k].type == t) found = static_cast<int>(k);
    if (found < 0) found = ed.addAnalysis(defaultAnalysis(t, ed.whole()));
    ui.analysis = found;
    showTab(Tab::Results);
    ed.clearSelection();   // the properties show the analysis
    runAnalysis(found);
}

void App::stepPart(const std::string& id) {
    if (ui.analysis < 0 || ui.analysis >= static_cast<int>(ed.doc().analyses.size()))
        ui.analysis = !ed.doc().analyses.empty() ? 0 : ed.addAnalysis(defaultAnalysis(Analysis::Type::Tran, ed.whole()));
    showTab(Tab::Results);
    ed.clearSelection();   // the properties show the analysis
    dirtyPicture_ = true;
    if (id.empty()) {
        startEdit(kAnalysisEdit, "step");
        return;
    }
    std::string error;
    if (!ed.setAnalysisField(ui.analysis, "step", id, error)) say(error, true);
    else runAnalysis(ui.analysis);
}

void App::runAnalysis(int i, bool live) {
    if (i < 0 || i >= static_cast<int>(ed.doc().analyses.size())) return;
    const Analysis a = ed.doc().analyses[static_cast<size_t>(i)];
    SimRun r;
    r.id = ++nextRunId_;
    r.analysis = i;
    r.title = analysisSummary(a);
    r.type = a.type;
    r.circuit = circuit_;
    r.live = live;
    ui.autoRun = {i, ed.doc().analyses.size(), signature(ed, i), ui.autoRun.spectrum};
    Host* host = &host_;
    RunJob j;
    j.start = std::chrono::steady_clock::now();
    j.job = submit<Dataset>(jobs_, [doc = ed.whole(), a](const RunControl& rc) {
        Dataset d = runSchematic(doc, a, rc);
        prepareSpread(d, doc);
        return d;
    }, [host] { host->wake(); });
    // The oldest finished runs make room.
    for (size_t k = 0; !live && runs.size() >= static_cast<size_t>(ui.prefs.runsKept) && k < runs.size();)
        if (!runs[k].running) {
            runs.erase(runs.begin() + static_cast<long>(k));
            runJobs_.erase(runJobs_.begin() + static_cast<long>(k));
        } else {
            ++k;
        }
    runs.push_back(std::move(r));
    runJobs_.push_back(std::move(j));
    if (live) return;   // quietly: what is shown stays until it is done
    ui.analysesRunning = true;
    say(runs.back().title + ": running", false);
    dirtyPicture_ = true;
}

void App::cancelAnalyses() {
    for (const RunJob& j : runJobs_) j.job.cancel();
}

void App::runSpectrum() {
    const SimRun* from = nullptr;   // the shown transient run, else the last one that worked
    if (const SimRun* s = shownRun(ui, runs); s != nullptr && s->type == Analysis::Type::Tran && !s->running && s->error.empty()) from = s;
    for (auto it = runs.rbegin(); it != runs.rend() && from == nullptr; ++it)
        if (it->type == Analysis::Type::Tran && !it->running && it->error.empty() && !it->cancelled) from = &*it;
    if (from == nullptr) {   // none yet: a transient run first, its spectrum when it is done
        ui.autoRun.spectrum = true;
        simulate(Analysis::Type::Tran);
        return;
    }
    SimRun r;
    r.id = ++nextRunId_;
    r.analysis = from->analysis;
    r.title = "Spectrum of " + from->title;
    r.circuit = from->circuit;
    r.type = Analysis::Type::AC;
    ui.analysis = from->analysis;
    Host* host = &host_;
    RunJob j;
    j.start = std::chrono::steady_clock::now();
    j.job = submit<Dataset>(jobs_, [t = from->data, doc = ed.whole()](const RunControl&) {
        Dataset d = transientSpectrum(t);
        prepareSpread(d, doc);
        return d;
    }, [host] { host->wake(); });
    runs.push_back(std::move(r));
    runJobs_.push_back(std::move(j));
    ui.view = {};   // its own axes: frequency
    ui.analysesRunning = true;
    showTab(Tab::Results);
    ed.clearSelection();
    say(runs.back().title + ": running", false);
    dirtyPicture_ = true;
}

void App::infoPress(const std::string& key) {
    if (key.rfind("do:hist", 0) == 0) {   // the menu of figures, or one of them
        const SimRun* from = shownRun(ui, runs);
        const bool shown = from != nullptr && isSpread(from->data);
        for (const SimRun& r : runs)
            if (!shown && r.analysis == ui.analysis && isSpread(r.data)) from = &r;   // the curves the shown histogram came from
        if (from == nullptr) return;
        const std::vector<SpreadFigure> all = histogramChoices(shown ? ui.view : Viewer{}, from->data, ed.whole());
        if (key == "do:hist") {
            ui.menu = ContextMenu{};
            ui.menu.x = ui.mouseX, ui.menu.y = ui.mouseY;
            for (size_t k = 0; k < all.size() && k < 24; ++k) {
                MenuItem it;
                it.label = figureTitle(all[k]);
                it.cmd = "do:hist" + std::to_string(k);
                ui.menu.items.push_back(it);
            }
            ui.menu.open = !ui.menu.items.empty();
            if (!ui.menu.open) say("Put a probe on the circuit first: the histogram is of what it reads", true);
        } else if (const size_t k = static_cast<size_t>(std::atoi(key.c_str() + 7)); k < all.size()) {
            SimRun r;
            r.id = ++nextRunId_;
            r.analysis = from->analysis;
            r.circuit = from->circuit;
            r.title = "Histogram of " + figureTitle(all[k]) + ": " + from->title;
            r.type = Analysis::Type::DC;
            r.running = false;
            r.data = histogramOf(all[k]);
            runs.push_back(std::move(r));
            runJobs_.emplace_back();
            ui.view = {};   // its own axes
            showTab(Tab::Results);
            syncView();
        }
        dirtyPicture_ = true;
    } else if (key == "do:mc") {
        stepPart("tolerance");
    } else if (key == "do:reseed") {
        std::string error;
        const int seed = ed.doc().analyses[static_cast<size_t>(ui.analysis)].step.seed;
        if (ed.setAnalysisField(ui.analysis, "tolSeed", std::to_string(seed % 999999 + 1), error)) runAnalysis(ui.analysis);
    } else if (key == "do:run") {
        if (ui.facts.spectrum || ui.facts.histogram) ui.view = {};   // back to time: its own axes
        analysisCommand(Act::RunAnalysis);
    } else if (key == "do:step") {
        stepPart("");
    } else if (key == "do:unstep") {
        std::string error;
        (void) ed.setAnalysisField(ui.analysis, "step", "", error);   // it runs again by itself
    } else if (key == "do:cancel") {
        analysisCommand(Act::CancelAnalysis);
    } else if (key == "do:spectrum") {
        runSpectrum();
    } else {
        viewCommand(key == "do:csv" ? Act::ExportCsv : Act::ViewFit, "");
    }
}

void App::analyzeMenu(float x, float y) {
    ui.menu = ContextMenu{};
    ui.menu.x = x;
    ui.menu.y = y;
    const auto add = [&](const char* label, const char* what, const std::string& cmd, bool checked = false) {
        MenuItem it;
        it.label = label;
        it.shortcut = what;
        it.cmd = cmd;
        it.checked = checked;
        ui.menu.items.push_back(it);
    };
    const auto type = [](Analysis::Type t) { return "an:" + std::to_string(static_cast<int>(t)); };
    add("Transient", "voltages and currents over time", type(Analysis::Type::Tran));
    add("AC sweep (Bode plot)", "gain and phase; follows every change", type(Analysis::Type::AC));
    add("DC sweep", "a source stepped: transfer curves", type(Analysis::Type::DC));
    add("Operating point", "the DC voltages and currents", type(Analysis::Type::OP));
    add("Spectrum (FFT)", "the frequencies in a transient run", "an:spectrum");
    add("Noise", "the noise at the output, by frequency", type(Analysis::Type::Noise));
    add("Transfer function", "gain, input and output resistance", type(Analysis::Type::TF));
    add("Sensitivity", "which parts matter most", type(Analysis::Type::Sens));
    ui.menu.items.push_back({});
    add("Step a part\xE2\x80\xA6", "a curve for each of several values", "an:step");
    add("Tolerances (Monte Carlo)", "the spread of real builds; worst case", "do:mc");
    add("Live spectrum on the scope", "FFT of the first probe, as it runs", "an:fft", std::any_of(ui.maths.begin(), ui.maths.end(), [](const ScopeMath& m) { return m.op == ScopeMath::Op::FFT; }));
    const int n = static_cast<int>(ed.doc().analyses.size());
    if (ui.analysis >= 0 && ui.analysis < n) {
        ui.menu.items.push_back({});
        MenuItem again;
        again.label = "Run " + analysisSummary(ed.doc().analyses[static_cast<size_t>(ui.analysis)]) + " again";
        again.shortcut = "F5";
        again.cmd = "an:again";
        ui.menu.items.push_back(again);
    }
    ui.menu.open = true;
    ui.menu.hot = -1;
    dirtyPicture_ = true;
}

void App::followCircuit() {
    const int i = ui.analysis;
    if (i < 0 || i >= static_cast<int>(ed.doc().analyses.size()) || ed.doc().analyses[static_cast<size_t>(i)].type != Analysis::Type::AC ||
        !tabShown(ui, Tab::Results)) return;
    const auto last = std::find_if(runs.rbegin(), runs.rend(), [i](const SimRun& r) { return r.analysis == i; });
    if (last == runs.rend() || last->circuit == circuit_ || last->cancelled || (last->running && !last->live)) return;
    for (size_t k = 0; k < runs.size(); ++k)
        if (runs[k].analysis == i && runs[k].running) runJobs_[k].job.cancel();   // of the circuit before the last change
    runAnalysis(i, true);
}

void App::replaceFollowed(int i) {
    size_t keep = runs.size();   // the newest finished sweep that was not cancelled; the ones before it go
    for (size_t k = 0; k < runs.size(); ++k)
        if (runs[k].analysis == i && !runs[k].running && !(runs[k].live && runs[k].cancelled)) keep = k;
    int stopped = 0;
    for (size_t k = runs.size(); k-- > 0;) {
        if (runs[k].analysis != i || runs[k].running || k == keep) continue;
        if (runs[k].live && runs[k].cancelled) stopped = std::max(stopped, runs[k].circuit);
        runs.erase(runs.begin() + static_cast<long>(k));
        runJobs_.erase(runJobs_.begin() + static_cast<long>(k));
        if (k < keep) --keep;
    }
    if (keep < runs.size() && stopped == circuit_) runs[keep].circuit = circuit_;   // cancelled by the person: not again until the next change
}

bool App::takeRuns() {
    // The chosen analysis's settings changed after it ran: it runs again (a run of it still going is cancelled).
    if (const int i = ui.analysis; i >= 0 && i < static_cast<int>(ed.doc().analyses.size())) {
        const std::string sig = signature(ed, i);
        const size_t count = ed.doc().analyses.size();
        if (ui.autoRun.analysis != i || ui.autoRun.count != count) {
            ui.autoRun.analysis = i, ui.autoRun.count = count, ui.autoRun.sig = sig;
        } else if (sig != ui.autoRun.sig) {
            ui.autoRun.sig = sig;
            if (shownRun(ui, runs) != nullptr) {
                for (size_t k = 0; k < runs.size(); ++k)
                    if (runs[k].analysis == i && runs[k].running) runJobs_[k].job.cancel();
                runAnalysis(i);
            }
        }
    }
    followCircuit();
    bool changed = false, any = false, spectrumNow = false;
    int followed = -1;   // the analysis whose sweep after a change is done
    for (size_t k = 0; k < runs.size(); ++k) {
        SimRun& r = runs[k];
        if (!r.running) continue;
        const Job<Dataset>& j = runJobs_[k].job;
        if (!j.done()) {
            any = any || !r.live || std::chrono::steady_clock::now() - runJobs_[k].start > std::chrono::milliseconds(500);
            const double p = j.progress();
            if (p != r.progress) {
                r.progress = p;
                changed = true;
            }
            continue;
        }
        r.running = false;
        r.progress = 1;
        r.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - runJobs_[k].start).count();
        if (j.ok()) r.data = std::move(j.result());
        else r.error = j.error();
        r.cancelled = j.cancelled();
        runJobs_[k].job = {};
        changed = true;
        if (r.live) {   // no message: it comes after every change
            followed = r.analysis;
            continue;
        }
        if (r.cancelled) say(r.title + ": cancelled", false);
        else if (!r.error.empty()) note(LogEntry::Kind::Error, "Run", r.title + ": " + r.error);
        else say(r.title + ": done in " + seconds(r.seconds), false);
        if (r.type == Analysis::Type::Tran && ui.autoRun.spectrum && !isSpectrum(r)) {
            ui.autoRun.spectrum = false;
            spectrumNow = r.error.empty() && !r.cancelled;
        }
    }
    if (followed >= 0) replaceFollowed(followed);
    if (spectrumNow) runSpectrum();
    if (ui.analysesRunning != any) {
        ui.analysesRunning = any;
        changed = true;
    }
    return changed;
}

void App::analysisCommand(Act a) {
    const int n = static_cast<int>(ed.doc().analyses.size());
    switch (a) {
        case Act::TabResults:
            showTab(Tab::Results);
            if ((ui.analysis < 0 || ui.analysis >= n) && n > 0) ui.analysis = 0;
            break;
        case Act::RunAnalysis:
            if (ui.analysis >= 0 && ui.analysis < n) runAnalysis(ui.analysis);
            else say("Choose an analysis first: + Analysis adds one", true);
            break;
        case Act::CancelAnalysis:
            cancelAnalyses();
            break;
        case Act::RemoveAnalysis: {
            const int i = ui.analysis;
            if (i < 0 || i >= n) break;
            ed.removeAnalysis(i);
            for (SimRun& r : runs) {   // the runs of later analyses move up with them
                if (r.analysis == i) r.analysis = -1;
                else if (r.analysis > i) --r.analysis;
            }
            ui.analysis = std::min(i, n - 2);
            break;
        }
        default:
            break;
    }
    syncView();
    dirtyPicture_ = true;
}

}  // namespace ohm
