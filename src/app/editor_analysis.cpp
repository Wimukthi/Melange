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

/// A list about to become a range: from its first value to its last, as many runs.
void rangeOfList(StepOver& s) {
    const std::vector<double> v = stepOverValues(s);
    if (v.size() < 2) return;
    s.from = v.front();
    s.to = v.back();
    s.runs = static_cast<int>(v.size());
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
        if (ap.key == "tolR" || ap.key == "tolC" || ap.key == "tolL") {   // not where nothing takes it: each part's real kind has its own, or there is no such part
            const std::string type = ap.key.substr(3);
            const auto has = [&](const std::vector<Part>& all) { return std::any_of(all.begin(), all.end(), [&](const Part& q) { return q.type == Part::Type::Component && q.comp.type == type; }); };
            if (p->doc.real || !(has(p->doc.parts) || std::any_of(p->doc.sheets.begin(), p->doc.sheets.end(), [&](const auto& s) { return has(s.parts); }))) continue;
        }
        if (ap.key == "outputRef" && a.type == Analysis::Type::AC && a.output.empty() && a.outputRef.empty()) continue;   // of no port
        Field f;
        f.key = ap.key;
        f.label = ap.label;
        f.unit = ap.unit;
        const std::string raw = analysisText(a, ap.key);
        switch (ap.kind) {
            case AnalysisParam::Kind::Number: f.text = ap.unit == "%" ? raw : formatValue(std::stod(raw), ""); break;
            case AnalysisParam::Kind::Count:
            case AnalysisParam::Kind::Text: f.text = raw; break;
            case AnalysisParam::Kind::Choice:
                f.text = ap.choices.at(static_cast<size_t>(std::stoi(raw)));
                f.choice = true;
                break;
        }
        if (ap.key == "stepParam" && f.text.empty())   // the main one, by its name
            for (const Part& q : p->doc.parts)
                if (q.type == Part::Type::Component && q.comp.id == a.step.part)
                    if (const std::vector<const ParamDef*> all = stepParams(q.comp); !all.empty()) f.text = all.front()->label;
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
    if (ap == nullptr && key != "tolSeed") {   // the seed has no field: Other random builds changes it
        error = "This analysis has no setting named " + key;
        return false;
    }
    if (key == "stepParam" && !text.empty())
        for (const Field& f : analysisFields(i))
            if (f.key == key && f.text == text) return true;   // as it stands: the values stay
    std::string value = text;
    if (ap != nullptr && ap->kind == AnalysisParam::Kind::Choice && text.empty()) {   // "" steps to the next option
        const int k = std::stoi(analysisText(a, key));
        value = ap->choices[static_cast<size_t>(k + 1) % ap->choices.size()];
    }
    try {
        if (key == "step" || key == "stepParam") {   // a part of the circuit, with values that suit it
            const std::string part = key == "step" ? value : a.step.part;
            if (part.find_first_not_of(' ') == std::string::npos) a.step = {};
            else if (part != a.step.part || key == "stepParam") setStepPart(a, buildNetlist(whole()).circuit, part, key == "step" ? "" : value);
        } else {
            if (key == "stepValues" && a.step.values == StepOver::Values::List) rangeOfList(a.step);
            setAnalysisText(a, key, value);
        }
        checkAnalysis(a);
        if (key == "tolOwn") (void) spreadParts(whole(), buildNetlist(whole()).circuit, a.step);   // its parts exist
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
    } else if (ap->unit == "%") {   // the tolerances parts are sold with
        static constexpr double kSold[] = { 0, 0.1, 0.5, 1, 2, 5, 10, 20, 50 };
        int k = 0;
        while (k < 8 && kSold[k] < old) ++k;
        if (steps < 0 || kSold[k] == old) k += steps;
        else k += steps - 1;
        text = formatValue(kSold[std::clamp(k, 0, 8)], "");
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
