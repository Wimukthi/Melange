// src/app/editor_fields.cpp - the properties of a part: fields, setField, stepField, toggleSwitch.
// Everything here is driven by the table of part types: the fields are the type's ParamDefs.
#include <cctype>
#include "editor_internal.h"
#include "../core/sim_expr.h"
#include "../core/sim_mcu.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace ohm {

namespace {

using Rule = ParamDef::Rule;
using Wheel = ParamDef::Wheel;

/// The value a parameter holds now: the params entry, or the ParamDef's default.
double valueOf(const Component& c, const ParamDef& pd) {
    const auto it = c.params.find(pd.name);
    return it == c.params.end() ? pd.def : it->second;
}

/// The ParamDef a component's type has under this name, or null.
const ParamDef* findParam(const Component& c, const std::string& name) {
    const TypeInfo* ti = findType(c.type);
    if (ti == nullptr) return nullptr;
    for (const ParamDef& pd : ti->params)
        if (pd.name == name) return &pd;
    return nullptr;
}

/// An X part's parameter, made from its definition in the document: its default is the definition's.  Null when the
/// definition or the parameter is missing.
const Subcircuit* findSubckt(const Schematic& doc, const Component& c) {
    std::string want = c.subckt;
    for (char& ch : want) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    for (const Subcircuit& s : doc.subckts)
        if (s.name == want) return &s;
    return nullptr;
}

const ParamDef* subcktParam(const Schematic& doc, const Component& c, const std::string& name, ParamDef& out) {
    const Subcircuit* s = findSubckt(doc, c);
    if (s == nullptr || s->params.count(name) == 0) return nullptr;
    out = ParamDef{};
    out.name = out.label = name;
    out.def = s->params.at(name);
    return &out;
}

/// True when a parameter is shown now: always, or while the parameter named onlyIf has one of
/// its onlyValues.
/// A V or I keeps PWL points only while its waveform is PWL, and gets a ramp up and down when it becomes one.
void fitPoints(Component& c) {
    if (c.type != "V" && c.type != "I") return;
    const bool pwl = c.get("wave") == static_cast<int>(Wave::Type::Pwl);
    if (!pwl) c.expr.clear();
    else if (c.expr.empty()) c.expr = "0 0 1m 1 2m 0";
}

bool isPwl(const Component& c) { return (c.type == "V" || c.type == "I") && c.get("wave") == static_cast<int>(Wave::Type::Pwl); }

bool shown(const Component& c, const ParamDef& pd) {
    if (pd.advanced) return false;   // model parameters: files and SPICE decks only, for now
    if (pd.onlyIf.empty()) return true;
    const ParamDef* other = findParam(c, pd.onlyIf);
    if (other == nullptr) return false;
    const int v = static_cast<int>(std::llround(valueOf(c, *other)));
    for (const int w : pd.onlyValues)
        if (v == w) return true;
    return false;
}

/// The option a Choice or Flag parameter points at, clamped to its options.
int optionIndex(const Component& c, const ParamDef& pd) {
    if (pd.choices.empty()) return 0;
    const int i = static_cast<int>(std::llround(valueOf(c, pd)));
    return std::clamp(i, 0, static_cast<int>(pd.choices.size()) - 1);
}

bool sameText(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    return true;
}

/// The E12 series; steps move from one value to the next, decade by decade.
double stepE12(double v, int steps) {
    static const double kSeries[12] = {1, 1.2, 1.5, 1.8, 2.2, 2.7, 3.3, 3.9, 4.7, 5.6, 6.8, 8.2};
    const int dir = steps > 0 ? 1 : -1;
    for (int s = 0; s < std::abs(steps); ++s) {
        if (!(v > 0)) break;
        const int d = static_cast<int>(std::floor(std::log10(v)));
        const double scale = std::pow(10.0, d);
        const double m = v / scale;  // in [1, 10)
        bool moved = false;
        if (dir > 0) {
            for (int i = 0; i < 12; ++i)
                if (kSeries[i] > m + 1e-6) {
                    v = kSeries[i] * scale;
                    moved = true;
                    break;
                }
            if (!moved) v = scale * 10;
        } else {
            for (int i = 11; i >= 0; --i)
                if (kSeries[i] < m - 1e-6) {
                    v = kSeries[i] * scale;
                    moved = true;
                    break;
                }
            if (!moved) v = scale / 10 * 8.2;
        }
    }
    return v;
}

/// A short sentence for a value the type's rule forbids: the label, the rule in words, in the
/// units the person sees.  Rules the sentence does not cover fall through to checkComponent.
std::string ruleError(const ParamDef& pd, const std::string& verdict) {
    if (pd.rule == Rule::Positive) return pd.label + " must be greater than 0";
    if (pd.rule == Rule::NonNegative) return pd.label + " must be 0 or more";
    if (pd.rule == Rule::Fraction)
        return pd.label + " must be between 0 and " + formatValue(pd.display) +
               (pd.unit.empty() ? std::string() : " " + pd.unit);
    return verdict;
}

Field makeField(const std::string& key, const std::string& label, const std::string& unit,
                const std::string& text, bool choice) {
    Field f;
    f.key = key;
    f.label = label;
    f.unit = unit;
    f.text = text;
    f.choice = choice;
    return f;
}

}  // namespace

std::vector<Field> Editor::fields(int part) const {
    std::vector<Field> out;
    if (part < 0 || part >= static_cast<int>(p->doc.parts.size())) return out;
    const Part& q = p->doc.parts[part];
    if (q.type == Part::Type::Note) return ed::annotationFields(q);
    out.push_back(makeField("id", "Name", "", q.comp.id, false));
    if (q.type == Part::Type::Label || q.type == Part::Type::Probe) {
        for (const Field& f : q.type == Part::Type::Probe ? ed::probeFields(q) : ed::annotationFields(q)) out.push_back(f);
        return out;
    }
    if (q.type != Part::Type::Component) return out;
    const Component& c = q.comp;
    if (isBlock(c)) {
        out.push_back(makeField("sheet", "Sheet", "", c.subckt, false));
        return out;
    }
    if (ed::hasModel(c)) out.push_back(makeField("model", "Model", "", ed::modelText(c), false));
    if (p->doc.real && hasRealKinds(c.type) && !ratingsOnly(c.type)) out.push_back(ed::realKindField(p->doc, p->lib, c));
    const TypeInfo* ti = findType(c.type);
    if (ti == nullptr) return out;
    if (c.type == "X") {   // the parameters of its definition
        if (const Subcircuit* s = findSubckt(p->doc, c))
            for (const auto& [name, def] : s->params) {
                const auto it = c.params.find(name);
                out.push_back(makeField(name, name, "", formatValue(it == c.params.end() ? def : it->second), false));
            }
        return out;
    }
    if (ti->expression) out.push_back(makeField("expr", "Expression", "", c.expr, false));   // B
    if (ti->program) out.push_back(makeField("expr", "Program", "", c.expr, false));         // MCU
    if (isPwl(c)) out.push_back(makeField("expr", "Points", "", c.expr, false));
    for (size_t k = 0; k < ti->refs.size(); ++k)   // F H K: the parts it names, as text
        out.push_back(makeField("ref" + std::to_string(k + 1), ti->refs[k], "", k < c.refs.size() ? c.refs[k] : std::string(), false));
    for (const ParamDef& pd : ti->params) {
        if (!shown(c, pd)) continue;
        if (pd.rule == Rule::Choice || pd.rule == Rule::Flag)
            out.push_back(makeField(pd.name, pd.label, pd.unit,
                                    pd.choices.empty() ? std::string()
                                                       : pd.choices[static_cast<size_t>(optionIndex(c, pd))],
                                    true));
        else
            out.push_back(makeField(pd.name, pd.label, pd.unit, formatValue(valueOf(c, pd) * pd.display), false));
    }
    return out;
}

bool Editor::setField(int part, const std::string& key, const std::string& text, std::string& error) {
    Impl& I = *p;
    if (part < 0 || part >= static_cast<int>(I.doc.parts.size())) {
        error = "There is no part " + std::to_string(part);
        return false;
    }
    Part& q = I.doc.parts[part];
    if (key == "id") {
        if (text.empty()) {
            error = "The name is empty";
            return false;
        }
        for (const Part& other : I.doc.parts)
            if (&other != &q && other.comp.id == text) {
                error = "Another part is already named " + text;
                return false;
            }
        if (q.comp.id == text) return true;  // nothing changes
        I.preEdit = I.doc;
        for (Part& other : I.doc.parts) {   // the parts that name this one follow the new name, current probes too
            for (std::string& r : other.comp.refs)
                if (r == q.comp.id) r = text;
            if (other.type == Part::Type::Probe && other.comp.model == q.comp.id) other.comp.model = text;
        }
        q.comp.id = text;
        ++I.structureRev;  // node names are built from ids, so the simulation must restart
        I.pushUndo();
        return true;
    }
    if (q.type == Part::Type::Label || q.type == Part::Type::Note || q.type == Part::Type::Probe) {
        Part changedPart = q;
        bool changed = false;
        const bool probe = q.type == Part::Type::Probe;
        if (!(probe ? ed::setProbeField(I.doc, changedPart, key, text, error, changed)
                    : ed::setAnnotationField(changedPart, key, text, error, changed))) return false;
        if (!changed) return true;
        I.preEdit = I.doc;
        q = std::move(changedPart);
        ++(probe && key != "of" ? I.valueRev : I.structureRev);   // a net's name or a probe's part changes the netlist, a channel only the scope
        I.pushUndo();
        return true;
    }
    if (q.type != Part::Type::Component) {
        error = "This part has no field named " + key;
        return false;
    }
    Component& c = q.comp;
    if (key == "sheet" && isBlock(c)) return renameSheet(std::string(c.subckt), text, error);
    if (key == "kind" && hasRealKinds(c.type) && !ratingsOnly(c.type)) {
        Component k = c;
        bool changed = false;
        if (!ed::setRealKind(I.doc, I.lib, k, text, error, changed)) return false;
        if (!changed) return true;
        I.preEdit = I.doc;
        c = std::move(k);
        ++I.structureRev;
        I.pushUndo();
        return true;
    }
    if (key == "model" && ed::hasModel(c)) {
        Schematic before = I.doc;
        ed::Change change = ed::Change::None;
        if (!ed::setModel(I.doc, I.lib, part, text, error, change)) return false;
        if (change == ed::Change::None) return true;
        I.preEdit = std::move(before);
        ++(change == ed::Change::Structure ? I.structureRev : I.valueRev);
        I.pushUndo();
        return true;
    }
    if (key == "expr" && isPwl(c)) {   // a PWL source's points: checked before they are kept
        try {
            (void) parsePwl(text);
        } catch (const CircuitError& e) {
            error = std::string("The points: ") + e.what();
            return false;
        }
        if (c.expr == text) return true;
        I.preEdit = I.doc;
        c.expr = text;
        ++I.structureRev;
        I.pushUndo();
        return true;
    }
    const TypeInfo* ti = findType(c.type);
    if (key == "expr" && ti != nullptr && (ti->expression || ti->program)) {   // B, MCU: checked before it is kept
        try {
            if (ti->program) {
                const sim::McuProgram program(text);
            } else {
                const sim::Expression e(text);
            }
        } catch (const CircuitError& e) {
            error = std::string("The ") + (e.what() + 4);   // "the expression ...", "the program ..." -> "The ..."
            return false;
        }
        if (c.expr == text) return true;
        I.preEdit = I.doc;
        c.expr = text;
        ++I.structureRev;   // its unknowns may change, so the simulation is built again
        I.pushUndo();
        return true;
    }
    if (key.size() == 4 && key.compare(0, 3, "ref") == 0 && key[3] >= '1' && key[3] <= '9') {   // a part this one names
        const size_t k = static_cast<size_t>(key[3] - '1');
        if (k >= c.refs.size()) {
            error = "This part has no field named " + key;
            return false;
        }
        if (text.empty()) {
            error = "The name is empty";
            return false;
        }
        if (c.refs[k] == text) return true;
        I.preEdit = I.doc;
        c.refs[k] = text;
        ++I.structureRev;   // the simulation must be built again
        I.pushUndo();
        return true;
    }
    ParamDef xdef;
    const ParamDef* pd = c.type == "X" ? subcktParam(I.doc, c, key, xdef) : findParam(c, key);
    if (pd == nullptr) {
        error = "This part has no field named " + key;
        return false;
    }
    const bool choice = pd->rule == Rule::Choice || pd->rule == Rule::Flag;
    const double old = valueOf(c, *pd);
    double v = old;
    if (choice) {
        const int n = static_cast<int>(pd->choices.size());
        if (text.empty()) {
            if (n == 0) return true;
            v = (static_cast<int>(std::llround(old)) + 1) % n;  // steps to the next option
        } else {
            bool found = false;
            for (int i = 0; i < n; ++i)
                if (sameText(text, pd->choices[static_cast<size_t>(i)])) {
                    v = i;
                    found = true;
                    break;
                }
            if (!found) {
                double idx = 0;
                if (!parseValue(text, idx)) {
                    error = "Unknown " + pd->label + ": " + text;
                    return false;
                }
                v = idx;
            }
        }
    } else {
        // Numbers are typed in display units; text equal to the shown text changes nothing.
        if (text == formatValue(old * pd->display)) return true;
        if (!parseValue(text, v)) {
            error = "Not a value: " + text;
            return false;
        }
        v /= pd->display;
    }
    if (v == old) return true;  // nothing changes
    I.preEdit = I.doc;
    const Component backup = c;
    c.params[pd->name] = v;
    fitPoints(c);
    // The very check the simulator makes on every component, on a copy first.
    Component trial = c;
    trial.nodes.assign(static_cast<size_t>(ed::pinCount(q)), "x");
    const std::string verdict = checkComponent(trial);
    if (!verdict.empty()) {
        c = backup;
        error = choice ? verdict : ruleError(*pd, verdict);
        return false;
    }
    if (c.type == "X") ++I.structureRev;   // its parts are made again from the definition
    else ++I.valueRev;
    if (c.type != "X") c.model.clear();      // its own values: no longer the library's model
    I.pushUndo();
    return true;
}

void Editor::stepField(int part, const std::string& key, int steps) {
    Impl& I = *p;
    if (steps == 0 || part < 0 || part >= static_cast<int>(I.doc.parts.size())) return;
    Part& q = I.doc.parts[part];
    if (q.type == Part::Type::Probe) {
        const Schematic before = I.doc;
        if (!ed::stepProbeField(I.doc, q, key, steps)) return;
        I.preEdit = before;
        ++(key == "of" ? I.structureRev : I.valueRev);
        I.pushUndo();
        return;
    }
    if (q.type != Part::Type::Component) return;
    Component& c = q.comp;
    if (key == "kind" && hasRealKinds(c.type) && !ratingsOnly(c.type)) {
        const Schematic before = I.doc;
        if (!ed::stepRealKind(I.doc, I.lib, c, steps)) return;
        I.preEdit = before;
        ++I.structureRev;
        I.pushUndo();
        return;
    }
    if (key == "model" && ed::hasModel(c)) {
        Schematic before = I.doc;
        const ed::Change change = ed::stepModel(I.doc, I.lib, part, steps);
        if (change == ed::Change::None) return;
        I.preEdit = std::move(before);
        ++(change == ed::Change::Structure ? I.structureRev : I.valueRev);
        I.pushUndo();
        return;
    }
    ParamDef xdef;
    const ParamDef* pd = c.type == "X" ? subcktParam(I.doc, c, key, xdef) : findParam(c, key);
    if (pd == nullptr) return;
    const double old = valueOf(c, *pd);
    double v = old;
    switch (pd->wheel) {
        case Wheel::Percent:
            v = old * std::pow(1.1, steps);  // by 10 % per step
            break;
        case Wheel::E12:
            v = stepE12(old, steps);
            break;
        case Wheel::Add:
            v = old + pd->wheelStep * steps;
            if (pd->rule == Rule::Fraction) v = std::clamp(v, 0.0, 1.0);
            break;
        case Wheel::Next: {
            const int n = static_cast<int>(pd->choices.size());
            if (n == 0) return;
            const int i = static_cast<int>(std::llround(old));
            v = ((i + steps) % n + n) % n;  // to the next option, wrapping
            break;
        }
    }
    if (v == old) return;  // nothing changed
    I.preEdit = I.doc;
    c.params[pd->name] = v;
    fitPoints(c);
    if (c.type == "X") ++I.structureRev;
    else ++I.valueRev;
    if (c.type != "X" && pd->rule != Rule::Choice && pd->rule != Rule::Flag) c.model.clear();
    I.pushUndo();
}

void Editor::toggleSwitch(int part) {
    Impl& I = *p;
    if (part < 0 || part >= static_cast<int>(I.doc.parts.size())) return;
    Part& q = I.doc.parts[part];
    if (q.type != Part::Type::Component || q.comp.type != "Switch") return;
    I.preEdit = I.doc;
    const auto it = q.comp.params.find("closed");
    const double closed = it == q.comp.params.end() ? 0 : it->second;
    q.comp.params["closed"] = closed == 0 ? 1 : 0;
    ++I.valueRev;
    I.pushUndo();
}

}  // namespace ohm