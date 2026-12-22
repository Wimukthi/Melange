// src/app/app_kind.cpp - the component editor filled in from a datasheet: the kind chosen, values and their pages
// typed; after each the model is made anew and measured in the background.
#include "app_internal.h"
#include "component_geom.h"
#include "help_text.h"

#include <algorithm>
#include <cstdlib>

namespace ohm {

void FrameDesk::formMade(App& a) {
    ComponentForm& f = a.ui.component;
    makeFromValues(f);
    checkValues(f, &a.jobs_);
    formSays(a);
    a.dirtyPicture_ = true;
}

void FrameDesk::formTick(App& a) {
    ComponentForm& f = a.ui.component;
    if (f.open && f.ask) aiReady(a);
    if (!f.open || f.checks.empty()) return;
    const size_t done = static_cast<size_t>(std::count_if(f.checks.begin(), f.checks.end(), [](const FormCheck& c) { return c.job.done(); }));
    if (done != f.seen) a.dirtyPicture_ = true;
    f.seen = done;
}

void listAt(UiState& ui, const Rc& above, const std::vector<std::pair<std::string, std::string>>& items, const std::string& now, const std::string& before) {
    ui.menu = ContextMenu{};
    ui.menu.x = above.x0, ui.menu.y = above.y1;
    for (const auto& [label, cmd] : items) {
        MenuItem it;
        it.label = label;
        it.cmd = before + cmd;
        it.checked = label == now;
        ui.menu.items.push_back(it);
    }
    ui.menu.hot = -1;
    ui.menu.open = true;
}

void listBelow(UiState& ui, const std::string& key, const std::vector<std::pair<std::string, std::string>>& items, const std::string& now) {
    Rc r{};
    for (const Button& b : componentGeom(ui).buttons)
        if (b.key == key) r = b.r;
    listAt(ui, r, items, now, "form:");
}

bool FrameDesk::formKind(App& a, const std::string& key) {
    ComponentForm& f = a.ui.component;
    ComponentDraft& d = f.d;
    const ComponentKind* k = findKind(d.kind);
    const std::vector<ComponentKind>& kinds = componentKinds();
    if (key == "values") {
        if (f.values) return true;
        f.hand = d.text;
        f.values = true;
        f.drawing = false;
        if (k == nullptr) {   // nothing of the text says what the values are
            const std::string name = d.name;
            d = ComponentDraft{};
            d.name = name;
            f.checks.clear();
        } else {
            formMade(a);
        }
    } else if (key == "spice") {
        if (!f.values) return f.drawing = false, true;
        f.values = f.drawing = false;
        if (!f.hand.empty()) d.text = f.hand;
        f.hand.clear();
        d.chosen = 0;
        readComponent(d);
        checkValues(f, nullptr);   // none here: those running stop
    } else if (key == "kinds") {
        std::vector<std::pair<std::string, std::string>> items;
        for (size_t i = 0; i < kinds.size(); ++i) items.push_back({ kinds[i].name, "kind:" + std::to_string(i) });
        listBelow(a.ui, key, items, d.kind);
    } else if (key.rfind("kind:", 0) == 0) {
        const size_t i = static_cast<size_t>(std::atoi(key.c_str() + 5));
        if (i >= kinds.size()) return true;
        std::erase_if(d.given, [&](const auto& g) { return k == nullptr || k->value(g.first) == nullptr || kinds[i].value(g.first) == nullptr || k->value(g.first)->ask != kinds[i].value(g.first)->ask; });
        if (kinds[i].name != d.kind) d.pins.clear(), d.drawing = ChipDrawing{};
        d.kind = kinds[i].name;
        f.valueTop = f.top = 0;
        formMade(a);
    } else if (key == "examples") {
        std::vector<std::pair<std::string, std::string>> items;
        for (size_t i = 0; k != nullptr && i < k->examples.size(); ++i) items.push_back({ k->examples[i].name, "like:" + std::to_string(i) });
        listBelow(a.ui, key, items, "");
    } else if (key.rfind("like:", 0) == 0) {
        const size_t i = static_cast<size_t>(std::atoi(key.c_str() + 5));
        if (k == nullptr || i >= k->examples.size()) return true;
        for (const auto& [value, text] : k->examples[i].values) d.given[value].text = text;
        f.hand.clear();
        formMade(a);
    } else if (key.rfind("choice:", 0) == 0) {
        const KindValue* q = k == nullptr ? nullptr : k->value(key.substr(7));
        if (q == nullptr) return true;
        std::vector<std::pair<std::string, std::string>> items;
        for (const KindChoice& c : q->choices) items.push_back({ c.label, "set:" + q->key + ":" + c.label });
        listBelow(a.ui, key, items, d.given.count(q->key) != 0 ? d.given[q->key].text : q->typical);
    } else if (key.rfind("set:", 0) == 0) {
        const size_t colon = key.find(':', 4);
        formValue(a, "value:" + key.substr(4, colon - 4), key.substr(colon + 1));
    } else {
        return false;
    }
    return true;
}

void FrameDesk::formValue(App& a, const std::string& key, const std::string& text) {
    ComponentForm& f = a.ui.component;
    const ComponentKind* k = findKind(f.d.kind);
    const KindValue* q = k == nullptr ? nullptr : k->value(key.substr(key.find(':') + 1));
    if (q == nullptr) return;
    const bool page = key[0] == 'p';
    GivenValue g = f.d.given.count(q->key) != 0 ? f.d.given[q->key] : GivenValue{};
    const GivenValue was = g;
    if (page) {
        if (g.text.empty() && !text.empty()) return a.say("Enter the value first, then the page it is on", true);
        g.page.clear();
        for (const char c : text.substr(0, 24))
            if (c != ';' && static_cast<unsigned char>(c) >= 32) g.page += c;
    } else if (text.empty()) {
        g = GivenValue{};   // back to the typical one
    } else if (!q->text.empty()) {   // many lines are kept as typed, with what is wrong shown under them
        std::string words;
        const std::string wrong = readKindWords(*q, text, words);
        if (!wrong.empty() && q->text == "names") return a.say(wrong, true);
        g.text = wrong.empty() ? words : text;
    } else {
        double v = 0;
        if (const std::string wrong = readKindValue(*q, text, v); !wrong.empty()) return a.say(wrong, true);
        g.text = q->choices.empty() ? keptNumber(v) : text;
    }
    if (!page && g.page == "guess" && g.text != was.text) g.page.clear();   // now it is the person's
    if (g.text == was.text && g.page == was.page) return;
    f.hand.clear();
    if (g.text.empty()) f.d.given.erase(q->key);
    else f.d.given[q->key] = g;
    if (page) makeFromValues(f);   // the same model
    else formMade(a);
}

bool FrameDesk::formValueEdit(App& a, const Button& b) {
    const bool page = b.key.rfind("page:", 0) == 0;
    if (!page && b.key.rfind("value:", 0) != 0) return false;
    const ComponentForm& f = a.ui.component;
    const ComponentKind* k = findKind(f.d.kind);
    const KindValue* q = k == nullptr ? nullptr : k->value(b.key.substr(b.key.find(':') + 1));
    if (q == nullptr) return true;
    const auto it = f.d.given.find(q->key);
    const std::string now = it == f.d.given.end() ? "" : page ? it->second.page : it->second.text;
    if (q->lines > 1) {
        a.ui.editPart = kSettingEdit;
        a.ui.editKey = "comp:" + b.key;
        a.ui.edit = EditHelp{};
        a.ui.edit.anchor = a.ui.edit.input = roomToType(componentGeom(a.ui), b.r);
        a.host_.showText(a.ui.edit.input, now.empty() ? q->typical : now);
        a.dirtyPicture_ = true;
        return true;
    }
    EditHelp h;
    if (page) {
        h.title = "Where it is in the datasheet";
        h.hint = "The page, or a figure or table, so that you or others can look it up. It may stay empty.";
        h.examples = { { "4", "" }, { "Fig. 12", "" } };
    } else {
        h.title = q->ask + (q->unit.empty() ? "" : ", in " + q->unit);
        h.hint = q->look;
        h.examples = { { q->typical, "typical; used when it stays empty" } };
    }
    a.openEdit(kSettingEdit, "comp:" + b.key, b.r, now, h);
    a.ui.edit.input = b.r;
    a.host_.showEdit(b.r, now);
    return true;
}

/// The box Tab goes to: the name, the note, then each pin's label and number.
std::string FrameDesk::formNext(const App& a, const std::string& key, int step) {
    std::vector<std::string> keys;
    if (const ComponentKind* k = a.ui.component.values && !a.ui.component.ask ? findKind(a.ui.component.d.kind) : nullptr; k != nullptr) {
        const bool pages = key.rfind("comp:page:", 0) == 0;   // down the column of pages, or the values and then all else
        for (const KindValue& q : k->values)
            if (q.choices.empty() && !(pages && !q.text.empty())) keys.push_back((pages ? "comp:page:" : "comp:value:") + q.key);
        if (pages) keys.push_back("");
    }
    keys.insert(keys.end(), { "comp:name", "comp:note" });
    for (size_t k = 0; k < a.ui.component.d.drawing.pins.size(); ++k)
        for (const char* what : { "comp:label:", "comp:number:" }) keys.push_back(what + std::to_string(k));
    const auto it = std::find(keys.begin(), keys.end(), key);
    if (it == keys.end()) return {};
    const int n = static_cast<int>(keys.size());
    return keys[static_cast<size_t>((static_cast<int>(it - keys.begin()) + step + n) % n)];
}

void FrameDesk::formTab(App& a, const std::string& key, int step) {
    const std::string next = formNext(a, key, step);
    if (next.empty()) return;
    const size_t colon = next.find(':', 5);
    if (const ComponentKind* kind = findKind(a.ui.component.d.kind); kind != nullptr && colon != std::string::npos && kind->value(next.substr(colon + 1)) != nullptr) {
        ComponentForm& f = a.ui.component;
        const int row = static_cast<int>(kind->value(next.substr(colon + 1)) - kind->values.data());
        f.valueTop = std::min(f.valueTop, row);
        for (ComponentGeom g = componentGeom(a.ui); g.valueTop + g.valueCapacity <= row && f.valueTop < row; g = componentGeom(a.ui)) ++f.valueTop;
    } else if (colon != std::string::npos) {   // a pin's row into view
        ComponentForm& f = a.ui.component;
        const int k = std::atoi(next.c_str() + colon + 1), rows = componentGeom(a.ui).capacity;
        f.top = std::clamp(f.top, std::max(0, k - rows + 1), k);
    }
    formEdit(a, next.substr(5));
}

}  // namespace ohm
