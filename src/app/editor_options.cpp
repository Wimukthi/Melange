// src/app/editor_options.cpp - what the list under a choice field offers: the texts that setField and
// setAnalysisField take, in the order the mouse wheel goes through them.
#include "editor_internal.h"
#include "../core/sch_analysis.h"

namespace ohm {

namespace {

const ParamDef* choiceOf(const Component& c, const std::string& key) {
    const TypeInfo* ti = findType(c.type);
    if (ti == nullptr) return nullptr;
    for (const ParamDef& pd : ti->params)
        if (pd.name == key && !pd.choices.empty()) return &pd;
    return nullptr;
}

}  // namespace

std::vector<std::string> Editor::fieldOptions(int part, const std::string& key) const {
    std::vector<std::string> out;
    if (part < 0 || part >= static_cast<int>(p->doc.parts.size())) return out;
    const Part& q = p->doc.parts[static_cast<size_t>(part)];
    if (q.type == Part::Type::Probe) {
        if (key == "of") {
            out.push_back("Voltage");
            for (const std::string& id : ed::currentParts(p->doc)) out.push_back("Current of " + id);
        } else if (key == "coupling") {
            out = { "DC", "AC", "Ground" };
        } else if (key == "show" || key == "invert") {
            out = { "Yes", "No" };
        }
        return out;
    }
    if (q.type != Part::Type::Component) return out;
    if (key == "kind" && hasRealKinds(q.comp.type) && !ratingsOnly(q.comp.type)) {
        out = ed::realKindNames(p->doc, p->lib, q.comp.type);
        out.insert(out.begin(), "Auto");
        return out;
    }
    if (const ParamDef* pd = choiceOf(q.comp, key)) out.assign(pd->choices.begin(), pd->choices.end());
    return out;
}

std::string Editor::fieldOption(int part, const std::string& key) const {
    for (const Field& f : fields(part))
        if (f.key == key) return f.text.rfind("Auto: ", 0) == 0 ? "Auto" : f.text;
    return std::string();
}

std::vector<std::string> Editor::analysisOptions(int i, const std::string& key) const {
    std::vector<std::string> out;
    if (i < 0 || i >= static_cast<int>(p->doc.analyses.size())) return out;
    for (const AnalysisParam& ap : analysisParams(p->doc.analyses[static_cast<size_t>(i)]))
        if (ap.key == key && ap.kind == AnalysisParam::Kind::Choice) out.assign(ap.choices.begin(), ap.choices.end());
    return out;
}

}  // namespace ohm
