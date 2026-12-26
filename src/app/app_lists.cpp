// src/app/app_lists.cpp - the lists under the boxes with a small arrow: a part's or an analysis's choice, a setting's, what
// a plot shows.  A list opens under its box with the present choice ticked; a click or Enter takes one, the arrow keys
// and the mouse wheel move through it, Escape or a click beside it leaves everything as it was.
#include "app_internal.h"
#include "component_geom.h"
#include "viewer.h"

#include <algorithm>
#include <cstdlib>

namespace ohm {

namespace {

using Items = std::vector<std::pair<std::string, std::string>>;

/// Where the box of a field is: in the waveform editor when that is open, else in the properties.
Rc fieldBox(const UiState& ui, const Editor& ed, const Engine& eng, const std::string& key) {
    const std::vector<Button> in = ui.dialogs.active == Surface::Source && sourcePart(ui, ed) >= 0 ? sourceGeom(ui, ed).buttons : layoutUi(ui, ed, eng).buttons;
    for (const Button& b : in)
        if (b.act == Act::Field && b.key == key) return valueBox(b.r);
    return Rc{ ui.mouseX, ui.mouseY, ui.mouseX, ui.mouseY };
}

}  // namespace

void listAt(UiState& ui, const Rc& above, const Items& items, const std::string& now, const std::string& before) {
    ContextMenu m;
    m.x = above.x0;
    m.y = above.y1;
    m.under = above;
    for (const auto& [label, cmd] : items) {
        MenuItem it;
        it.label = label;
        it.cmd = before + cmd;
        it.checked = label == now;
        if (it.checked) m.hot = static_cast<int>(m.items.size());
        m.items.push_back(it);
    }
    m.open = !m.items.empty();
    ui.menu = std::move(m);
    menuReveal(ui, ui.menu.hot);
}

void listField(UiState& ui, const Editor& ed, const Engine& eng, const std::string& key) {
    const PanelTarget t = panelTarget(ui, ed);
    std::string now;
    if (t.part >= 0) {
        now = ed.fieldOption(t.part, key);
    } else {
        for (const Field& f : ed.analysisFields(t.analysis))
            if (f.key == key) now = f.text;
    }
    Items items;
    for (const std::string& o : t.part >= 0 ? ed.fieldOptions(t.part, key) : ed.analysisOptions(t.analysis, key)) items.push_back({ o, key + "|" + o });
    listAt(ui, fieldBox(ui, ed, eng, key), items, now, "pick:");
}

void FrameDesk::listField(App& a, const std::string& key) { ohm::listField(a.ui, a.ed, a.eng, key); }

void FrameDesk::listSetting(App& a, const Button& b) {
    const SettingDef* d = settingDef(b.key);
    if (d == nullptr) return;
    Items items;
    for (size_t k = 0; k < d->choices.size(); ++k) items.push_back({ d->choices[k], b.key + "|" + std::to_string(k) });
    listAt(a.ui, valueBox(b.r), items, settingText(a.ui.prefs, b.key), "pickset:");
}

void FrameDesk::listShown(App& a) {
    const float x = a.ui.mouseX, y = a.ui.mouseY;
    Rc box{ x, y, x, y };   // the button under the mouse; from the plot's own menu, where that was pressed
    for (const Button& b : layoutUi(a.ui, a.ed, a.eng).buttons)
        if (b.act == Act::ViewPart && b.r.has(x, y)) box = b.r;
    const Viewer& v = a.ui.view;
    if (v.panes.empty()) return;
    const Pane& p = v.panes[static_cast<size_t>(std::clamp(v.active, 0, static_cast<int>(v.panes.size()) - 1))];
    Items items;
    for (int k = 0; k < 5; ++k) items.push_back({ partName(kShownParts[k]), std::to_string(k) });
    listAt(a.ui, box, items, partName(p.part == YPart::Value ? YPart::Db : p.part), "pickshown:");
}

bool FrameDesk::listCommand(App& a, const std::string& c) {
    const auto rest = [&](const char* lead) { return c.substr(std::char_traits<char>::length(lead)); };
    if (c.rfind("pickshown:", 0) == 0) {
        a.viewCommand(Act::ViewPart, rest("pickshown:"));
        return true;
    }
    const size_t bar = c.find('|');
    if (bar == std::string::npos) return false;
    const std::string value = c.substr(bar + 1);
    if (c.rfind("pickset:", 0) == 0) {
        const SettingDef* d = settingDef(c.substr(8, bar - 8));
        if (d == nullptr || d->num == nullptr) return true;
        a.ui.prefs.*d->num = std::atoi(value.c_str());
        a.settingsApplied(true);
        return true;
    }
    if (c.rfind("pick:", 0) != 0) return false;
    const std::string key = c.substr(5, bar - 5);
    const PanelTarget t = panelTarget(a.ui, a.ed);
    std::string error;
    if (!(t.part >= 0 ? a.ed.setField(t.part, key, value, error) : a.ed.setAnalysisField(t.analysis, key, value, error))) a.say(error, true);
    else if (t.part >= 0) a.sync();
    a.dirtyPicture_ = true;
    return true;
}

bool FrameDesk::menuKey(App& a, int k) {
    UiState& ui = a.ui;
    a.dirtyPicture_ = true;
    if (k == App::kEscape) {
        ui.menu.open = false;
    } else if (k == App::kUp || k == App::kDown) {
        ui.menu.hot = menuStep(ui.menu, ui.menu.hot, k == App::kDown ? 1 : -1);
        menuReveal(ui, ui.menu.hot);
    } else if (k == App::kEnter) {
        a.runMenu(ui.menu.hot);
    } else {
        return false;
    }
    return true;
}

void FrameDesk::menuWheel(App& a, float x, float y, int steps) {
    ContextMenu& m = a.ui.menu;
    const MenuGeom g = menuGeom(a.ui);
    if (g.above || g.below) {   // a list longer than its box scrolls, three a notch
        m.top = std::clamp(m.top - 3 * steps, 0, g.last);
        m.hot = menuItemAt(a.ui, x, y);
    } else if (!g.box.has(x, y)) {
        m.open = false;
    }
    a.dirtyPicture_ = true;
}

}  // namespace ohm
