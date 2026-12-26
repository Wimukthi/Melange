// src/app/app_edit.cpp - typing into a text box: opening it with the card that explains it, and what its text does.
#include "app_internal.h"
#include "help_text.h"
#include "viewer.h"
#include "../core/sch_analysis.h"

#include <algorithm>
#include <cctype>

namespace ohm {

void App::openEdit(int part, const std::string& key, const Rc& at, const std::string& text, EditHelp help) {
    ui.editPart = part;
    ui.editKey = key;
    ui.edit = std::move(help);
    ui.edit.anchor = at;
    if (part >= 0) FrameDesk::assistTyping(*this, text);
    ui.edit.input = editCardGeom(ui).input;
    host_.showEdit(ui.edit.input, text);
    dirtyPicture_ = true;
}

void App::startEdit(int part, const std::string& key) {
    const std::vector<Field> fs = part == kAnalysisEdit ? ed.analysisFields(ui.analysis) : ed.fields(part);
    const auto f = std::find_if(fs.begin(), fs.end(), [&](const Field& x) { return x.key == key; });
    if (f == fs.end()) return;
    std::string type;
    if (part == kAnalysisEdit) type = analysisKeyword(ed.doc().analyses[static_cast<size_t>(ui.analysis)].type);
    else if (ed.doc().parts[static_cast<size_t>(part)].type == Part::Type::Component) type = ed.doc().parts[static_cast<size_t>(part)].comp.type;
    const std::vector<Button> rows = ui.dialogs.active == Surface::Source && sourcePart(ui, ed) >= 0 ? sourceGeom(ui, ed).buttons : layoutUi(ui, ed, eng).buttons;
    for (const Button& b : rows)
        if (b.act == Act::Field && b.key == key) {
            openEdit(part, key, b.r, f->text, fieldHelp(*f, type, ed.doc(), part == kAnalysisEdit ? &ed.doc().analyses[static_cast<size_t>(ui.analysis)] : nullptr));
            return;
        }
}

void App::startMath() {
    for (const Button& b : layoutUi(ui, ed, eng).buttons)
        if (b.act == Act::Math && b.key == "add") {
            openEdit(kMathEdit, "math", b.r, "", mathHelp(ui.view, ui.maths));
            return;
        }
}

void App::editDone(const std::string& text, bool stay) {
    if (ui.editPart < 0) return;
    const int part = ui.editPart;
    const std::string key = ui.editKey;
    ui.editPart = -1;
    ui.editKey.clear();
    host_.hideEdit();
    dirtyPicture_ = true;
    ui.edit.entered = stay;
    if (editTake(part, key, text) || !stay) return;
    // Enter with something that cannot be read: the box stays open, the card says what is wrong.
    ui.editPart = part;
    ui.editKey = key;
    ui.edit.error = ui.message;
    if (key.rfind("comp:", 0) != 0) ui.edit.input = editCardGeom(ui).input;
    host_.showEdit(ui.edit.input, text);
}

/// What was typed, into its place.  False: it cannot be used, and a red message says why.
bool App::editTake(int part, const std::string& key, const std::string& text) {
    ui.message.clear();
    ui.messageIsError = false;
    if (part == kMathEdit) {
        std::string t = text;
        while (!t.empty() && std::isspace(static_cast<unsigned char>(t.back()))) t.pop_back();
        while (!t.empty() && std::isspace(static_cast<unsigned char>(t.front()))) t.erase(t.begin());
        if (t.empty()) return true;
        if (key.rfind("live:", 0) == 0) return FrameDesk::formula(*this, key.substr(5), t);   // the scope's
        const std::vector<Pane>& panes = ui.view.panes;
        addMathTrace({ t, "", "", t, panes.empty() ? YPart::Value : panes[static_cast<size_t>(std::clamp(ui.view.active, 0, static_cast<int>(panes.size()) - 1))].part });
        return !ui.messageIsError;
    }
    if (part == kSettingEdit) {
        settingTyped(key, text);
        return !ui.messageIsError;
    }
    std::string error;
    if (part == kAnalysisEdit) {
        if (ed.setAnalysisField(ui.analysis, key, text, error)) return true;
    } else if (ed.setField(part, key, text, error)) {
        sync();
        return true;
    }
    say(error, true);   // the old value stays
    return false;
}

void App::editCancelled() {
    if (ui.editPart < 0) return;
    ui.editPart = -1;
    ui.editKey.clear();
    host_.hideEdit();
    dirtyPicture_ = true;
}

void App::editTab(const std::string& text, int step) {
    const int part = ui.editPart;
    const std::string key = ui.editKey;
    editDone(text, true);
    if (ui.editPart < 0 && part == kSettingEdit && key.rfind("comp:", 0) == 0) return FrameDesk::formTab(*this, key, step);
    if (ui.editPart >= 0 || part == kMathEdit || part == kSettingEdit) return;   // it stayed open, or has no neighbours
    std::vector<std::string> keys;
    const bool dialog = ui.dialogs.active == Surface::Source && sourcePart(ui, ed) >= 0;
    for (const Field& f : panelFields(ui, ed))
        if (f.key == key || (!f.choice && f.key != "model" && !(dialog && f.key == "id"))) keys.push_back(f.key);
    const auto it = std::find(keys.begin(), keys.end(), key);
    if (it == keys.end() || keys.size() < 2) return;
    const int n = static_cast<int>(keys.size());
    startEdit(part, keys[static_cast<size_t>((static_cast<int>(it - keys.begin()) + step + n) % n)]);
}

bool App::cardPress(MouseButton b, float x, float y) {
    if (!onEditCard(ui, x, y)) return false;
    if (b != MouseButton::Left) return true;
    const EditCardGeom g = editCardGeom(ui);
    for (size_t k = 0; k < g.rows.size(); ++k)
        if (g.rows[k].has(x, y)) host_.typeEdit(ui.edit.examples[k].text, true);
    for (size_t k = 0; k < g.chips.size(); ++k)
        if (g.chips[k].has(x, y)) host_.typeEdit(ui.edit.names[k], false);
    if (g.cancel.has(x, y)) editCancelled();
    else if (g.ok.has(x, y)) host_.endEdit();
    dirtyPicture_ = true;
    return true;
}

}  // namespace ohm
