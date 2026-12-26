// src/app/app_settings.cpp - the Settings and About dialogs: what a press, a drag and typing do.
#include "app_internal.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace ohm {

void App::openSettings(const std::string& page) {
    FrameDesk::showDialog(*this, Surface::Settings);
    ui.settings.open = true;
    ui.settings.top = 0;
    FrameDesk::aiReady(*this);
    const std::vector<std::string>& pages = settingPages();
    const auto it = std::find(pages.begin(), pages.end(), page);
    if (it != pages.end()) ui.settings.page = static_cast<int>(it - pages.begin());
    chooseColour(ui.settings.colour);
}

void App::openAbout() {
    FrameDesk::showDialog(*this, Surface::About);
    ui.aboutOpen = true;
    dirtyPicture_ = true;
}

/// Every setting as it is now, into the picture and - with `tell` - to the window, which writes the file.
void App::settingsApplied(bool tell) {
    applyTheme(ui.prefs);
    dirtyPicture_ = true;
    if (tell) host_.settingsChanged();
}

void App::chooseColour(const std::string& key) {
    ui.settings.colour = key;
    for (const ColourDef& c : colourDefs())
        if (key == c.key) ui.settings.hue = toHsv(*c.value).h;
    dirtyPicture_ = true;
}

/// The mouse in the colour square (drag 1) or the hue strip (2).
void App::dragColour(float x, float y) {
    if (FrameDesk::formMove(*this, x, y, false)) return;
    const SettingsGeom g = settingsGeom(ui);
    SettingsDialog& d = ui.settings;
    const Rc& r = d.drag == 1 ? g.square : g.hue;
    if (!(r.w() > 0)) return;
    const float u = std::clamp((x - r.x0) / r.w(), 0.0f, 1.0f), v = std::clamp((y - r.y0) / r.h(), 0.0f, 1.0f);
    Hsv c{ d.hue, u, 1 - v };
    if (d.drag == 2) {
        d.hue = std::min(u, 0.9999f);
        for (const ColourDef& def : colourDefs())
            if (d.colour == def.key) c = toHsv(*def.value);
        c.h = d.hue;
    }
    ui.prefs.colours[d.colour] = fromHsv(c);
    settingsApplied(false);
}

bool App::colourDragged() {
    if (ui.settings.drag == 0) return false;
    if (FrameDesk::formMove(*this, 0, 0, true)) return true;
    ui.settings.drag = 0;
    host_.settingsChanged();
    return true;
}

void App::editSetting(const Button& b) {
    std::string text;
    if (b.key == "hex") {
        for (const ColourDef& c : colourDefs())
            if (ui.settings.colour == c.key) text = colourText(*c.value);
    } else if (b.key != "savescheme") {
        text = settingText(ui.prefs, b.key);
    }
    openEdit(kSettingEdit, b.key, b.r, text, settingHelp(b.key));
}

void App::settingTyped(const std::string& key, const std::string& textIn) {
    if (key.rfind("comp:", 0) == 0) {   // the component editor's
        FrameDesk::formTyped(*this, key.substr(5), textIn);
        return;
    }
    std::string text = textIn, error;
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.pop_back();
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) text.erase(text.begin());
    if (FrameDesk::aiTyped(*this, key, text)) return;
    if (key.rfind("page:", 0) == 0) {   // the right panel's page
        FrameDesk::typed(*this, key, text);
    } else if (key == "hex") {
        uint32_t c = 0;
        if (!parseColour(text, c)) {
            say("A colour is six digits 0 to 9 and A to F, two each for red, green and blue", true);
            return;
        }
        ui.prefs.colours[ui.settings.colour] = c;
        applyTheme(ui.prefs);
        chooseColour(ui.settings.colour);
    } else if (key == "savelayout") {
        if (!text.empty()) FrameDesk::layoutNamed(*this, text);
        dirtyPicture_ = true;
        return;
    } else if (key == "savescheme") {
        dirtyPicture_ = true;
        if (text.empty()) return;
        if (text.size() > 40 || text.find_first_of("\\/:*?\"<>|.[]=;#") != std::string::npos) {
            say("A scheme's name cannot have \\ / : * ? \" < > | . [ ] = ; or # in it", true);
            return;
        }
        if (!host_.saveScheme(text, schemeText(text))) {
            say("Cannot save the scheme " + text, true);
            return;
        }
        Scheme s;
        s.name = text;
        for (const ColourDef& c : colourDefs()) s.colours[c.key] = *c.value;
        addScheme(s);
        ui.prefs.scheme = text;
        ui.prefs.colours.clear();
        say("Saved the scheme " + text, false);
    } else if (!setSetting(ui.prefs, key, text, error)) {
        say(error.empty() ? "Cannot read " + text : error, true);
        return;
    }
    settingsApplied(true);
}

void App::settingsPress(MouseButton b, float x, float y) {
    const Surface at = surfaceAt(ui, x, y);     // the settings or About
    const SettingsGeom g = at == Surface::About ? aboutGeom(ui) : settingsGeom(ui);
    for (const Button& bt : g.buttons) {
        if (!bt.r.has(x, y)) continue;
        if (ui.editPart >= 0 && ui.editKey == bt.key) return;   // the edit box has it
        if (ui.editPart >= 0) editCancelled();
        if (b != MouseButton::Left || !bt.enabled) return;
        if (bt.kind == "close") {
            FrameDesk::closeDialog(*this, at);
        } else if (bt.kind == "page") {
            ui.settings.page = std::atoi(bt.key.c_str());
            ui.settings.top = 0;
        } else if (FrameDesk::aiSetupPress(*this, bt)) {
            return;
        } else if (bt.kind == "scheme") {
            ui.prefs.scheme = bt.key;
            ui.prefs.colours.clear();
            settingsApplied(true);
        } else if (bt.kind == "colour") {
            chooseColour(bt.key);
        } else if (bt.kind == "set") {
            const SettingDef* d = settingDef(bt.key);
            if (d == nullptr || d->kind == SettingDef::Kind::Number || d->kind == SettingDef::Kind::Text) {
                editSetting(bt);
            } else if (d->kind == SettingDef::Kind::Choice) {
                FrameDesk::listSetting(*this, bt);
            } else {
                stepSetting(ui.prefs, bt.key, 1);
                settingsApplied(true);
            }
        } else if (bt.key == "resetcolour" || bt.key == "resetall") {
            if (bt.key == "resetall") ui.prefs.colours.clear();
            else ui.prefs.colours.erase(ui.settings.colour);
            settingsApplied(true);
            chooseColour(ui.settings.colour);
        } else if (bt.key == "tips") {
            (void)FrameDesk::assistCommand(*this, "hint:all");
        } else if (bt.key == "check") {
            host_.checkUpdates();
        } else if (bt.key == "install") {
            host_.installUpdate();
        } else if (bt.key == "updates") {
            FrameDesk::closeDialog(*this, Surface::About);
            openSettings("Updates");
        } else if (bt.key == "github") {
            host_.openLink("https://github.com/" + ui.prefs.repository);
        }
        return;
    }
    if (ui.editPart >= 0) editCancelled();
    if (b != MouseButton::Left || at != Surface::Settings) return;
    if (g.square.has(x, y) || g.hue.has(x, y)) {
        ui.settings.drag = g.square.has(x, y) ? 1 : 2;
        dragColour(x, y);
    }
}

void App::settingsWheel(float x, float y, int steps) {
    if (ui.editPart >= 0 || surfaceAt(ui, x, y) != Surface::Settings) return;
    const SettingsGeom g = settingsGeom(ui);
    if (g.total > g.capacity && (g.list.w() <= 0 || g.list.has(x, y))) {
        ui.settings.top = std::clamp(g.top - steps * (g.list.w() > 0 ? 3 : 1), 0, g.total - g.capacity);
        return;
    }
    for (const Button& b : g.buttons)
        if (b.kind == "set" && b.r.has(x, y) && settingDef(b.key) != nullptr) {
            stepSetting(ui.prefs, b.key, steps);
            settingsApplied(true);
            return;
        }
}

}  // namespace ohm
