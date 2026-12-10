// src/app/editor_analysis.cpp - the analyses of the document as fields of the properties panel: adding, removing,
// typing and stepping their settings.  Each change is one undo step and touches neither revision.
#include "editor_internal.h"
#include "../core/sch_analysis.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace ohm {

namespace {

bool validIndex(const Schematic& d, int i) { return i >= 0 && i < static_cast<int>(d.analyses.size()); }

const AnalysisParam* paramOf(const std::vector<AnalysisParam>& ps, const std::string& key) {
    for (const AnalysisParam& p : ps)
        if (p.key == key) return &p;
    return nullptr;
}

}  // namespace

int Editor::addAnalysis(const Analysis& a) {
    Impl& I = *p;
    I.preEdit = I.doc;
    I.doc.analyses.push_back(a);
    I.pushUndo();
    return static_cast<int>(I.doc.analyses.size()) - 1;
}

void Editor::removeAnalysis(int i) {
    Impl& I = *p;
    if (!validIndex(I.doc, i)) return;
    I.preEdit = I.doc;
    I.doc.analyses.erase(I.doc.analyses.begin() + i);
    I.pushUndo();
}

std::vector<Field> Editor::analysisFields(int i) const {
    std::vector<Field> out;
    if (!validIndex(p->doc, i)) return out;
    const Analysis& a = p->doc.analyses[static_cast<size_t>(i)];
    for (const AnalysisParam& ap : analysisParams(a)) {
        Field f;
        f.key = ap.key;
        f.label = ap.label;
        f.unit = ap.unit;
        const std::string raw = analysisText(a, ap.key);
        switch (ap.kind) {
            case AnalysisParam::Kind::Number: f.text = formatValue(std::stod(raw), ""); break;
            case AnalysisParam::Kind::Count:
            case AnalysisParam::Kind::Text: f.text = raw; break;
            case AnalysisParam::Kind::Choice:
                f.text = ap.choices.at(static_cast<size_t>(std::stoi(raw)));
                f.choice = true;
                break;
        }
        out.push_back(f);
    }
    return out;
}

bool Editor::setAnalysisField(int i, const std::string& key, const std::string& text, std::string& error) {
    Impl& I = *p;
    if (!validIndex(I.doc, i)) {
        error = "There is no analysis " + std::to_string(i);
        return false;
    }
    Analysis a = I.doc.analyses[static_cast<size_t>(i)];
    const std::vector<AnalysisParam> ps = analysisParams(a);
    const AnalysisParam* ap = paramOf(ps, key);
    if (ap == nullptr) {
        error = "This analysis has no setting named " + key;
        return false;
    }
    std::string value = text;
    if (ap->kind == AnalysisParam::Kind::Choice && text.empty()) {   // "" steps to the next option
        const int k = std::stoi(analysisText(a, key));
        value = ap->choices[static_cast<size_t>(k + 1) % ap->choices.size()];
    }
    try {
        setAnalysisText(a, key, value);
        checkAnalysis(a);
    } catch (const CircuitError& e) {
        error = e.what();
        return false;
    }
    if (formatAnalysis(a) == formatAnalysis(I.doc.analyses[static_cast<size_t>(i)])) return true;   // nothing changes
    I.preEdit = I.doc;
    I.doc.analyses[static_cast<size_t>(i)] = a;
    I.pushUndo();
    return true;
}

void Editor::stepAnalysisField(int i, const std::string& key, int steps) {
    Impl& I = *p;
    if (steps == 0 || !validIndex(I.doc, i)) return;
    const Analysis& a = I.doc.analyses[static_cast<size_t>(i)];
    const std::vector<AnalysisParam> ps = analysisParams(a);
    const AnalysisParam* ap = paramOf(ps, key);
    if (ap == nullptr || ap->kind == AnalysisParam::Kind::Text) return;
    std::string text;
    const double old = std::stod(analysisText(a, key));
    if (ap->kind == AnalysisParam::Kind::Choice) {
        const int n = static_cast<int>(ap->choices.size());
        text = std::to_string(((static_cast<int>(old) + steps) % n + n) % n);
    } else if (ap->kind == AnalysisParam::Kind::Count) {
        long n = std::max(1L, std::lround(old * std::pow(1.25, steps)));
        if (n == static_cast<long>(old)) n = std::max(1L, static_cast<long>(old) + steps);   // small counts move by one
        text = std::to_string(n);
    } else {
        const double v = old == 0 ? (steps > 0 ? 1e-3 : 0.0) : old * std::pow(1.25, steps);
        char buf[40];
        std::snprintf(buf, sizeof buf, "%.17g", v);
        text = buf;
    }
    std::string error;
    (void) setAnalysisField(i, key, text, error);   // a step the rules refuse changes nothing
}

}  // namespace ohm
