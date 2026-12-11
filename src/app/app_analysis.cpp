// src/app/app_analysis.cpp - the Simulate menu and the Results tab: analyses run on the job pool with progress and
// cancel, and the properties panel's rows, which edit a part or the chosen analysis.
#include "app_internal.h"
#include "../core/sch_analysis.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

namespace ohm {

namespace {


std::string seconds(double s) {
    char buf[32];
    std::snprintf(buf, sizeof buf, s < 10 ? "%.2f s" : "%.0f s", s);
    return buf;
}

}  // namespace

void App::startEdit(int part, const std::string& key) {
    std::string text;
    bool have = false;
    const std::vector<Field> fs = part == kAnalysisEdit ? ed.analysisFields(ui.analysis) : ed.fields(part);
    for (const Field& f : fs)
        if (f.key == key) {
            text = f.text;
            have = true;
        }
    if (!have) return;
    const std::vector<Button> rows = sourcePart(ui, ed) >= 0 ? sourceGeom(ui, ed).buttons : layoutUi(ui, ed, eng).buttons;
    for (const Button& b : rows)
        if (b.act == Act::Field && b.key == key) {
            ui.editPart = part;
            ui.editKey = key;
            host_.showEdit(b.r, text);
            dirtyPicture_ = true;
            return;
        }
}

void App::editDone(const std::string& text) {
    if (ui.editPart < 0) return;
    const int part = ui.editPart;
    const std::string key = ui.editKey;
    ui.editPart = -1;
    ui.editKey.clear();
    host_.hideEdit();
    std::string error;
    if (part == kMathEdit) {
        std::string t = text;
        while (!t.empty() && std::isspace(static_cast<unsigned char>(t.back()))) t.pop_back();
        while (!t.empty() && std::isspace(static_cast<unsigned char>(t.front()))) t.erase(t.begin());
        if (!t.empty()) addMathTrace({ t, "", "", t, ui.view.panes.empty() ? YPart::Value : ui.view.panes[static_cast<size_t>(std::clamp(ui.view.active, 0, static_cast<int>(ui.view.panes.size()) - 1))].part });
        dirtyPicture_ = true;
        return;
    }
    if (part == kSettingEdit) {
        settingTyped(key, text);
        return;
    }
    if (part == kAnalysisEdit) {
        if (ed.setAnalysisField(ui.analysis, key, text, error)) dirtyPicture_ = true;
        else say(error, true);
        return;
    }
    if (ed.setField(part, key, text, error)) sync();
    else say(error, true);  // bad text: a red message, the old value stays
}

void App::editCancelled() {
    if (ui.editPart < 0) return;
    ui.editPart = -1;
    ui.editKey.clear();
    host_.hideEdit();
    dirtyPicture_ = true;
}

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
    ui.tab = Tab::Results;
    ed.clearSelection();   // the properties show the analysis
    runAnalysis(found);
}

void App::runAnalysis(int i) {
    if (i < 0 || i >= static_cast<int>(ed.doc().analyses.size())) return;
    const Analysis a = ed.doc().analyses[static_cast<size_t>(i)];
    SimRun r;
    r.id = ++nextRunId_;
    r.analysis = i;
    r.title = analysisSummary(a);
    r.type = a.type;
    Host* host = &host_;
    RunJob j;
    j.start = std::chrono::steady_clock::now();
    j.job = submit<Dataset>(jobs_, [doc = ed.whole(), a](const RunControl& rc) { return runSchematic(doc, a, rc); }, [host] { host->wake(); });
    // The oldest finished runs make room.
    for (size_t k = 0; runs.size() >= static_cast<size_t>(ui.prefs.runsKept) && k < runs.size();)
        if (!runs[k].running) {
            runs.erase(runs.begin() + static_cast<long>(k));
            runJobs_.erase(runJobs_.begin() + static_cast<long>(k));
        } else {
            ++k;
        }
    runs.push_back(std::move(r));
    runJobs_.push_back(std::move(j));
    ui.analysesRunning = true;
    say(runs.back().title + ": running", false);
    dirtyPicture_ = true;
}

void App::cancelAnalyses() {
    for (const RunJob& j : runJobs_) j.job.cancel();
}

bool App::takeRuns() {
    bool changed = false, any = false;
    for (size_t k = 0; k < runs.size(); ++k) {
        SimRun& r = runs[k];
        if (!r.running) continue;
        const Job<Dataset>& j = runJobs_[k].job;
        if (!j.done()) {
            any = true;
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
        if (r.cancelled) say(r.title + ": cancelled", false);
        else if (!r.error.empty()) note(LogEntry::Kind::Error, "Run", r.title + ": " + r.error);
        else say(r.title + ": done in " + seconds(r.seconds), false);
    }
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
            ui.tab = Tab::Results;
            if ((ui.analysis < 0 || ui.analysis >= n) && n > 0) ui.analysis = 0;
            break;
        case Act::RunAnalysis:
            if (ui.analysis >= 0 && ui.analysis < n) runAnalysis(ui.analysis);
            else say("Choose an analysis first: the Simulate menu adds one", true);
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
