// src/app/settings.cpp - the settings: their table, their text, their file.
#include "settings.h"

#include "../core/circuit.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace ohm {

namespace {

using K = SettingDef::Kind;

std::string trimmed(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string number(double v) {
    std::ostringstream o;
    o.precision(12);
    o << v;
    return o.str();
}

}  // namespace

const std::vector<SettingDef>& settingDefs() {
    static const std::vector<SettingDef> defs = {
        { "grid", "Drawing", "Grid", "What marks the grid of the drawing", K::Choice, { "Dots", "Lines", "Crosses", "None" }, 0, 3, 1, "", &Settings::grid },
        { "wireWidth", "Drawing", "Wire thickness", "The thickness of the wires, in pixels", K::Number, {}, 1, 6, 0.5, "", &Settings::wireWidth },
        { "traceWidth", "Drawing", "Trace thickness", "The thickness of the traces of every graph, in pixels", K::Number, {}, 0.5, 5, 0.25, "", &Settings::traceWidth },
        { "glow", "Drawing", "Glowing traces", "A soft glow around the scope's traces, as on a real screen", K::Toggle, {}, 0, 1, 1, "", &Settings::glow },
        { "afterglow", "Drawing", "Scope afterglow", "Earlier screens of the scope fade out behind the newest, as on an analog scope: jitter, noise and rare glitches show", K::Choice, { "Off", "Short (0.3 s)", "Medium (1 s)", "Long (3 s)", "Very long (10 s)" }, 0, 4, 1, "", &Settings::afterglow },
        { "voltageColours", "Drawing", "Wires show their voltage", "While the circuit runs, a wire's colour says how high its voltage is", K::Toggle, {}, 0, 1, 1, "", &Settings::voltageColours },
        { "dots", "Drawing", "Moving current dots", "While the circuit runs, dots move with the current", K::Toggle, {}, 0, 1, 1, "", &Settings::dots },
        { "dotSpeed", "Drawing", "Speed of the dots", "1 is the usual speed", K::Number, {}, 0.1, 5, 0.1, "", &Settings::dotSpeed },
        { "showNames", "Drawing", "Names of parts", "R1, C2, ... beside the parts", K::Toggle, {}, 0, 1, 1, "", &Settings::showNames },
        { "showValues", "Drawing", "Values of parts", "10 kOhm, 100 nF, ... beside the parts", K::Toggle, {}, 0, 1, 1, "", &Settings::showValues },
        { "paletteSize", "Drawing", "Palette size", "How big the parts on the left are: Compact fits more of them, Icons only fits most of them at once and names the one under the mouse in the status bar", K::Choice, { "Normal", "Compact", "Icons only" }, 0, 2, 1, "", &Settings::paletteSize },
        { "exportColours", "Drawing", "Exports and prints", "The colours of exported and printed pictures", K::Choice, { "For paper", "As on the screen" }, 0, 1, 1, "", &Settings::exportColours },
        { "startWith", "Editing", "At the start", "What the program opens with", K::Choice, { "An example", "The last circuit", "An empty sheet" }, 0, 2, 1, "", &Settings::startWith },
        { "placeOnce", "Editing", "One part at a time", "Back to Select after a part is placed; off, the same part can be placed again and again", K::Toggle, {}, 0, 1, 1, "", &Settings::placeOnce },
        { "helpLevel", "Editing", "Help while drawing", "Learning explains every tip, Normal is brief, Quiet marks real mistakes only. It works without an AI", K::Choice, { "Learning", "Normal", "Quiet" }, 0, 2, 1, "", &Settings::helpLevel },
        { "wheelZoom", "Editing", "Zoom per wheel notch", "How much one notch of the mouse wheel magnifies", K::Number, {}, 1.02, 2, 0.01, "", &Settings::wheelZoom },
        { "backup", "Editing", "Keep a backup", "Saving keeps the file before it as NAME.ohm.bak", K::Toggle, {}, 0, 1, 1, "", &Settings::backup },
        { "libraries", "Editing", "Library folders", "More folders of .lib files, with ; between them", K::Text, {}, 0, 0, 0, "", nullptr, &Settings::libraries },
        { "runOnOpen", "Simulation", "Run at once", "A circuit runs as soon as it is opened", K::Toggle, {}, 0, 1, 1, "", &Settings::runOnOpen },
        { "newStep", "Simulation", "Time step of a new circuit", "The step a new circuit's live simulation takes", K::Number, {}, 1e-10, 1e-2, 0, "s", &Settings::newStep },
        { "newDiv", "Simulation", "Time base of a new circuit", "The time per division a new circuit's scope starts with", K::Number, {}, 1e-7, 1, 0, "s", &Settings::newDiv },
        { "scopeValues", "Simulation", "Numbers of every trace", "Under the scope: the minimum, maximum, peak to peak, mean and frequency of each trace", K::Toggle, {}, 0, 1, 1, "", &Settings::scopeValues },
        { "runsKept", "Simulation", "Results kept", "How many runs of analyses are kept", K::Number, {}, 1, 200, 1, "", &Settings::runsKept },
        { "aiProvider", "AI", "Provider", "Whose AI Melange may ask", K::Text, {}, 0, 0, 0, "", nullptr, &Settings::aiProvider },
        { "aiAddress", "AI", "Address", "Where the service is", K::Text, {}, 0, 0, 0, "", nullptr, &Settings::aiAddress },
        { "aiModel", "AI", "Model", "The model that answers", K::Text, {}, 0, 0, 0, "", nullptr, &Settings::aiModel },
        { "checkUpdates", "Updates", "Look for updates", "Asks GitHub now and then whether there is a newer version", K::Toggle, {}, 0, 1, 1, "", &Settings::checkUpdates },
        { "updateDays", "Updates", "Days between looks", "How many days pass before the next look", K::Number, {}, 1, 90, 1, "", &Settings::updateDays },
        { "repository", "Updates", "From", "The GitHub repository whose releases are the updates", K::Text, {}, 0, 0, 0, "", nullptr, &Settings::repository },
        { "lastFile", "State", "", "", K::Text, {}, 0, 0, 0, "", nullptr, &Settings::lastFile, true },
        { "paletteFolded", "State", "", "", K::Text, {}, 0, 0, 0, "", nullptr, &Settings::paletteFolded, true },
        { "recentParts", "State", "", "", K::Text, {}, 0, 0, 0, "", nullptr, &Settings::recentParts, true },
        { "tipsTaken", "State", "", "", K::Text, {}, 0, 0, 0, "", nullptr, &Settings::tipsTaken, true },
        { "tipsOff", "State", "", "", K::Text, {}, 0, 0, 0, "", nullptr, &Settings::tipsOff, true },
        { "aiByHand", "State", "", "", K::Toggle, {}, 0, 1, 1, "", &Settings::aiByHand, nullptr, true },
        { "updateLast", "State", "", "", K::Number, {}, 0, 1e12, 1, "", &Settings::updateLast, nullptr, true },
        { "scheme", "Colours", "", "", K::Text, {}, 0, 0, 0, "", nullptr, &Settings::scheme, true },
    };
    return defs;
}

const SettingDef* settingDef(const std::string& key) {
    for (const SettingDef& d : settingDefs())
        if (key == d.key) return &d;
    return nullptr;
}

std::string settingText(const Settings& s, const std::string& key) {
    const SettingDef* d = settingDef(key);
    if (d == nullptr) return {};
    if (d->text != nullptr) return s.*d->text;
    const double v = s.*d->num;
    if (d->kind == K::Toggle) return v != 0 ? "on" : "off";
    if (d->kind == K::Choice) return d->choices[static_cast<size_t>(std::clamp<double>(v, 0, static_cast<double>(d->choices.size()) - 1))];
    return *d->unit != 0 ? formatValue(v, d->unit) : number(v);
}

bool setSetting(Settings& s, const std::string& key, const std::string& textIn, std::string& error) {
    const SettingDef* d = settingDef(key);
    if (d == nullptr) return false;
    const std::string text = trimmed(textIn);
    if (d->text != nullptr) {
        s.*d->text = text;
        return true;
    }
    double v = 0;
    if (d->kind == K::Toggle) {
        const std::string t = lower(text);
        v = t == "on" || t == "1" || t == "yes" || t == "true";
        if (v == 0 && t != "off" && t != "0" && t != "no" && t != "false") return false;
    } else if (d->kind == K::Choice) {
        v = -1;
        for (size_t k = 0; k < d->choices.size(); ++k)
            if (lower(text) == lower(d->choices[k])) v = static_cast<double>(k);
        if (v < 0) return false;
    } else {
        std::string t = text;
        const std::string unit = d->unit;
        if (!unit.empty() && t.size() > unit.size() && t.compare(t.size() - unit.size(), unit.size(), unit) == 0) t = trimmed(t.substr(0, t.size() - unit.size()));
        if (!parseValue(t, v) || !(v >= d->lo * (1 - 1e-9) && v <= d->hi * (1 + 1e-9))) {
            error = std::string(d->label) + ": a number from " + formatValue(d->lo, unit) + " to " + formatValue(d->hi, unit);
            return false;
        }
    }
    s.*d->num = v;
    return true;
}

void stepSetting(Settings& s, const std::string& key, int steps) {
    const SettingDef* d = settingDef(key);
    if (d == nullptr || d->num == nullptr || steps == 0) return;
    double& v = s.*d->num;
    if (d->kind == K::Toggle) {
        v = v != 0 ? 0 : 1;
    } else if (d->kind == K::Choice) {
        const int n = static_cast<int>(d->choices.size());
        v = ((static_cast<int>(v) + steps) % n + n) % n;
    } else if (d->step > 0) {
        v = std::clamp(std::round((v + d->step * steps) / d->step) * d->step, d->lo, d->hi);
    } else {
        v = std::clamp(v * std::pow(2.0, steps), d->lo, d->hi);
    }
}

Ini parseIni(const std::string& text) {
    Ini ini;
    std::istringstream in(text);
    std::string line, section;
    while (std::getline(in, line)) {
        if (line.rfind("\xEF\xBB\xBF", 0) == 0) line.erase(0, 3);   // Notepad's mark
        line = trimmed(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[' && line.back() == ']') {
            section = lower(trimmed(line.substr(1, line.size() - 2)));
            continue;
        }
        const size_t eq = line.find('=');
        if (eq != std::string::npos) ini[section][trimmed(line.substr(0, eq))] = trimmed(line.substr(eq + 1));
    }
    return ini;
}

std::string formatIni(const Ini& ini) {
    std::string out;
    for (const auto& [name, section] : ini) {
        if (section.empty()) continue;
        out += (out.empty() ? "[" : "\n[") + name + "]\n";
        for (const auto& [key, value] : section) out += key + "=" + value + "\n";
    }
    return out;
}

Ini settingsIni(const Settings& s) {
    Ini ini;
    for (const SettingDef& d : settingDefs()) ini[lower(d.page)][d.key] = d.kind == K::Number ? number(s.*d.num) : settingText(s, d.key);
    for (const auto& [key, c] : s.colours) ini["colours"][key] = colourText(c);
    return ini;
}

void readSettings(const Ini& ini, Settings& s) {
    std::string error;
    for (const SettingDef& d : settingDefs()) {
        const auto sec = ini.find(lower(d.page));
        if (sec == ini.end()) continue;
        const auto it = sec->second.find(d.key);
        if (it != sec->second.end()) setSetting(s, d.key, it->second, error);
    }
    if (const auto sec = ini.find("colours"); sec != ini.end())
        for (const ColourDef& c : colourDefs())
            if (const auto it = sec->second.find(c.key); it != sec->second.end())
                if (uint32_t v = 0; parseColour(it->second, v)) s.colours[c.key] = v;
}

const std::vector<std::string>& settingPages() {
    static const std::vector<std::string> pages = { "Schemes", "Colours", "Drawing", "Editing", "Simulation", "AI", "Updates" };
    return pages;
}

}  // namespace ohm

namespace ohm {

bool setSettingLine(Settings& s, const std::u8string& line) {
    const std::string t(line.begin(), line.end());
    const size_t eq = t.find('=');
    std::string error;
    return eq != std::string::npos && setSetting(s, t.substr(0, eq), t.substr(eq + 1), error);
}

}  // namespace ohm
