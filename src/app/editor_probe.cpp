// src/app/editor_probe.cpp - a probe's scope channel as fields of the properties panel: shown, volts per division,
// position, coupling, invert (schematic.h probeSettingError).  Only what differs from the default is kept.
#include "editor_internal.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>

#include "engine_channels.h"

namespace ohm::ed {

namespace {

Field field(const std::string& key, const std::string& label, const std::string& unit, const std::string& text, bool choice) {
    Field f;
    f.key = key;
    f.label = label;
    f.unit = unit;
    f.text = text;
    f.choice = choice;
    return f;
}

const char* const kCouplings[] = {"DC", "AC", "Ground"};

double defaultOf(const std::string& key) { return key == "show" ? 1.0 : 0.0; }

/// Sets one setting; the default removes it.  `changed` when it differs from before.
void put(Part& p, const std::string& key, double v, bool& changed) {
    auto& params = p.comp.params;
    const auto it = params.find(key);
    const double old = it == params.end() ? defaultOf(key) : it->second;
    if (old == v) return;
    if (v == defaultOf(key)) params.erase(key);
    else params[key] = v;
    changed = true;
}

std::string lower(std::string t) {
    for (char& c : t) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    t.erase(std::remove(t.begin(), t.end(), ' '), t.end());
    return t;
}

}  // namespace

std::vector<Field> probeFields(const Part& p) {
    const Channel c = channelOf(p);
    return { field("show", "Shown", "", c.shown ? "Yes" : "No", true),
             field("vdiv", "Volts/div", c.vdiv > 0 ? "V" : "", c.vdiv > 0 ? formatValue(c.vdiv) : "Auto", false),
             field("pos", "Position", "div", formatValue(c.pos), false),
             field("coupling", "Coupling", "", kCouplings[static_cast<int>(c.coupling)], true),
             field("invert", "Inverted", "", c.invert ? "Yes" : "No", true) };
}

bool setProbeField(Part& p, const std::string& key, const std::string& text, std::string& error, bool& changed) {
    const std::string t = lower(text);
    double v = 0;
    if (key == "show" || key == "invert") {
        if (t == "yes" || t == "1" || t == "on") v = 1;
        else if (t == "no" || t == "0" || t == "off") v = 0;
        else { error = "Type yes or no"; return false; }
    } else if (key == "coupling") {
        if (t == "dc") v = 0;
        else if (t == "ac") v = 1;
        else if (t == "ground" || t == "gnd") v = 2;
        else { error = "The coupling is DC, AC or Ground"; return false; }
    } else if (key == "vdiv" || key == "pos") {
        if (key == "vdiv" && (t.empty() || t == "auto")) {
            v = 0;
        } else {
            double x = 0;
            if (!parseValue(text, x)) { error = "Cannot read \"" + text + "\" as a number"; return false; }
            v = x;
        }
    } else {
        error = "A probe has no field named " + key;
        return false;
    }
    if (const std::string why = probeSettingError(key, v); !why.empty()) {
        error = why;
        error[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(error[0])));
        return false;
    }
    put(p, key, v, changed);
    return true;
}

bool stepProbeField(Part& p, const std::string& key, int steps) {
    const Channel c = channelOf(p);
    bool changed = false;
    if (key == "show") put(p, key, (steps % 2 != 0) != c.shown ? 1.0 : 0.0, changed);
    else if (key == "invert") put(p, key, (steps % 2 != 0) != c.invert ? 1.0 : 0.0, changed);
    else if (key == "coupling") put(p, key, static_cast<double>(((static_cast<int>(c.coupling) + steps) % 3 + 3) % 3), changed);
    else if (key == "pos") put(p, key, std::clamp(std::round((c.pos + 0.2 * steps) * 10) / 10, -8.0, 8.0), changed);
    else if (key == "vdiv") {
        double v = c.vdiv > 0 ? c.vdiv : 1.0;
        for (int k = 0; k < std::abs(steps); ++k) v = stepVdiv(v, steps);
        put(p, key, v, changed);
    }
    return changed;
}

}  // namespace ohm::ed
