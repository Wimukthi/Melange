// src/app/component_kind.cpp - the component editor's left side while a component is made from its datasheet: where
// the kinds, the values and their columns are; the model made of them, and each value measured on it.
#include "component_geom.h"

#include <algorithm>

namespace ohm {

namespace {

constexpr float kValueRow = 27;

Button made(const Rc& r, const char* kind, const std::string& key, const std::string& label, const std::string& tip, bool on = false) {
    Button b;
    b.act = Act::Dialog;
    b.r = r;
    b.kind = kind;
    b.key = key;
    b.label = label;
    b.tip = tip;
    b.on = on;
    return b;
}

ComponentDraft withNote(const ComponentForm& f) {
    ComponentDraft d = f.d;
    if (const ComponentKind* k = f.values ? findKind(d.kind) : nullptr; k != nullptr && d.note.empty()) d.note = kindNote(*k, d);
    return d;
}

}  // namespace

std::string savedText(const ComponentForm& f) { return writeComponent(withNote(f)); }

void valuesGeom(const UiState& s, ComponentGeom& g, float x0, float x1, float y, float bottom) {
    const ComponentForm& f = s.component;
    const std::vector<ComponentKind>& kinds = componentKinds();
    g.status = { x0, bottom - 18, x1, bottom };
    g.help = { x0, g.status.y0 - 56, x1, g.status.y0 - 6 };
    const ComponentKind* k = findKind(f.d.kind);
    if (k == nullptr) {   // what is it?
        const int cols = kinds.size() > 14 ? 3 : 2, rows = (static_cast<int>(kinds.size()) + cols - 1) / cols;
        const float w = (x1 - x0 - 8 * static_cast<float>(cols - 1)) / static_cast<float>(cols), h = std::min(44.0f, (g.help.y0 - 8 - y - 24) / static_cast<float>(std::max(rows, 1)));
        for (size_t i = 0; i < kinds.size(); ++i) {
            const float bx = x0 + (w + 8) * static_cast<float>(static_cast<int>(i) / rows), by = y + 24 + h * static_cast<float>(static_cast<int>(i) % rows);
            g.buttons.push_back(made({ bx, by, bx + w, by + h - 6 }, "comp", "kind:" + std::to_string(i), kinds[i].name, kinds[i].about));
        }
        return;
    }
    g.buttons.push_back(made({ x0, y, x0 + (x1 - x0) * 0.42f, y + 28 }, "comp", "kinds", k->name + "   \xE2\x96\xBE", "What it is: click to choose another. Values both have stay"));
    if (!k->examples.empty())
        g.buttons.push_back(made({ x0 + (x1 - x0) * 0.42f + 8, y, x0 + (x1 - x0) * 0.42f + 178, y + 28 }, "comp", "examples", "Start from an example   \xE2\x96\xBE", "Fills in the pins, what it does and its table; the other values stay"));
    const float w = x1 - x0 - 10, first = y + 54, vx = x0 + w * 0.43f;
    g.unitX = x0 + w * 0.60f;
    g.pageX = x0 + w * 0.715f;
    g.modelX = x0 + w * 0.83f;
    const int n = static_cast<int>(k->values.size());
    const auto high = [&](int i) { return kValueRow + 16 * static_cast<float>(k->values[static_cast<size_t>(i)].lines - 1); };
    const auto fits = [&](int from) {
        float sum = 0;
        int m = 0;
        for (int i = from; i < n && (sum += high(i)) <= g.help.y0 - 6 - first; ++i) ++m;
        return std::max(1, m);
    };
    while (g.valueLast + fits(g.valueLast) < n) ++g.valueLast;
    g.valueTop = std::clamp(f.valueTop, 0, g.valueLast);
    g.valueCapacity = fits(g.valueTop);
    float ry = first;
    for (int i = g.valueTop; i < std::min(n, g.valueTop + g.valueCapacity); ++i) {
        const KindValue& q = k->values[static_cast<size_t>(i)];
        const float rh = high(i);
        g.values.push_back({ { x0, ry, x1 - 10, ry + rh - 1 }, i });
        if (!q.text.empty()) {   // words: as wide as it goes, no page
            g.buttons.push_back(made({ vx, ry, g.modelX - 10, ry + rh - 3 }, "box", "value:" + q.key, "", ""));
            ry += rh;
            continue;
        }
        if (!q.choices.empty()) {
            const auto it = f.d.given.find(q.key);
            g.buttons.push_back(made({ vx, ry, g.pageX - 8, ry + kValueRow - 3 }, "comp", "choice:" + q.key, (it == f.d.given.end() ? q.typical : it->second.text) + "   \xE2\x96\xBE", ""));
        } else {
            g.buttons.push_back(made({ vx, ry, g.unitX - 6, ry + kValueRow - 3 }, "box", "value:" + q.key, "", ""));
        }
        g.buttons.push_back(made({ g.pageX, ry, g.modelX - 10, ry + kValueRow - 3 }, "box", "page:" + q.key, "", ""));
        ry += rh;
    }
}

Rc roomToType(const ComponentGeom& g, const Rc& r) {
    const float y1 = std::max(r.y1, std::min(r.y0 + 260, g.help.y0 - 2));
    return { r.x0, std::max(std::min(r.y0, y1 - 180), g.values.empty() ? r.y0 : std::min(r.y0, g.values[0].first.y0)), g.help.x1, y1 };
}

void makeFromValues(ComponentForm& f) {
    const ComponentKind* k = findKind(f.d.kind);
    if (k == nullptr) return;
    const std::string name = f.d.name, note = f.d.note;
    f.d.text = kindText(*k, f.d);
    f.d.chosen = 0;
    readComponent(f.d);
    f.d.name = name;
    f.d.note = note;
    if (const std::string wrong = kindWrong(*k, f.d.given); !wrong.empty()) f.d.error = wrong;
}

void checkValues(ComponentForm& f, JobPool* pool) {
    for (const FormCheck& c : f.checks) c.job.cancel();
    f.checks.clear();
    f.seen = 0;
    const ComponentKind* k = f.values ? findKind(f.d.kind) : nullptr;
    if (k == nullptr || !f.d.ready()) return;
    const std::string name = f.d.name.empty() ? "PART" : f.d.name;
    JobPool own(1);
    for (const KindValue& q : k->values) {
        const KindCheck* c = k->check(q.key);
        if (c == nullptr) continue;
        // Copies: the form may change or close meanwhile.
        f.checks.push_back({ q.key, submit<KindResult>(pool != nullptr ? *pool : own, [kind = *k, check = *c, text = f.d.text, name, given = f.d.given](const RunControl& control) {
                                return runKindCheck(kind, check, text, name, given, control);
                            }) });
    }
    if (pool == nullptr)
        for (const FormCheck& c : f.checks) c.job.wait();
}

void recognizeValues(ComponentForm& f) {
    ComponentForm v;
    if (!readKindText(f.d.text, v.d.kind, v.d.given)) return;
    v.d.name = f.d.name;
    v.d.pins = f.d.pins;
    v.d.drawing = f.d.drawing;
    makeFromValues(v);
    v.d.note = f.d.note;
    if (tidySpiceText(writeComponent(v.d)) == tidySpiceText(f.d.text)) {
        if (const ComponentKind* k = findKind(v.d.kind); k != nullptr && tidySpiceText(v.d.note) == tidySpiceText(kindNote(*k, v.d))) v.d.note.clear();   // goes on following the values
        f.d = v.d;
        f.values = true;
    } else {   // changed by hand, or the kind has a better model now: the text counts, the values are a click away
        f.d.kind = v.d.kind;
        f.d.given = v.d.given;
    }
}

}  // namespace ohm
