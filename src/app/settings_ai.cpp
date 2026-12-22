// src/app/settings_ai.cpp - where everything on the page AI of the settings is, and what its rows say.
#include "component_geom.h"

#include <algorithm>

namespace ohm {

void aiSettingsGeom(const UiState& s, SettingsGeom& g) {
    const Rc& c = g.page;
    const AiSetup& t = s.ai;
    const AiService q = chosenAi(s);
    float y = c.y0;
    const auto row = [&](const char* key, const char* label, const char* tip) {
        g.buttons.push_back(dialogButton({ c.x0, y, c.x1, y + 32 }, "set", key, label, tip));
        y += 38;
    };
    row("aiProvider", "Provider", "Whose AI Melange may ask, or a program on this computer");
    if (q.name.empty()) {
        g.text = { c.x0, y + 10, c.x1, c.y1 };
        return;
    }
    row("aiAddress", "Address", "Where the service is; it is filled in for those in the list");
    row("aiModel", "Model", "The model that answers");
    row("aiKey", q.keyNeeded ? "Your key" : "Key, if it wants one", "Windows keeps it, not a file of Melange's");
    y += 4;
    float x = c.x0;
    const auto button = [&](const char* key, const char* label, const char* tip, bool on, float w) {
        g.buttons.push_back(dialogButton({ x, y, x + w, y + 32 }, "act", key, label, tip, on));
        x += w + 8;
    };
    const bool ready = serviceMissing(q, t.keyKept).empty();
    if (t.run != 0) {
        button("aistop", "Stop", "Breaks it off", false, 120);
    } else {
        button("aitest", "Test it", serviceLocal(q.url) ? "Asks it for one word" : "Asks it for one word, which costs less than a cent", ready, 120);
        button("aimodels", "Show its models", "Asks the service which models it has", !ready && (t.keyKept || !q.keyNeeded) && !q.url.empty(), 150);
    }
    if (t.keyKept) button("aiforget", "Forget the key", "Windows forgets it", false, 140);
    y += 42;
    g.text = { c.x0, y, c.x1, y + 54 };
    y += 58;
    if (t.models.empty()) {
        g.text.y1 = c.y1;
        return;
    }
    // Its models, those with what is looked for in their names.
    constexpr float kRow = 24;
    const auto plain = [](std::string w) {
        std::transform(w.begin(), w.end(), w.begin(), [](char ch) { return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch + 32) : ch; });
        return w;
    };
    if (static_cast<float>(t.models.size()) * kRow > c.y1 - y) row("aiFind", "Show only those with", "A part of a model's name");
    std::vector<const std::string*> some;
    for (const std::string& m : t.models)
        if (plain(m).find(plain(t.find)) != std::string::npos) some.push_back(&m);
    g.list = { c.x0, y, c.x1, c.y1 };
    g.capacity = std::max(1, static_cast<int>(g.list.h() / kRow));
    g.total = static_cast<int>(some.size());
    g.top = std::clamp(s.settings.top, 0, std::max(0, g.total - g.capacity));
    for (int k = g.top; k < std::min(g.total, g.top + g.capacity); ++k) {
        const float ry = y + static_cast<float>(k - g.top) * kRow;
        const std::string& m = *some[static_cast<size_t>(k)];
        g.buttons.push_back(dialogButton({ c.x0, ry, c.x1 - 10, ry + kRow - 1 }, "model", m, m, "", m == s.prefs.aiModel));
    }
}

std::string aiSettingValue(const UiState& s, const std::string& key, bool& dim) {
    const AiService q = chosenAi(s);
    dim = false;
    if (key == "aiProvider") return q.name.empty() ? "None" : q.name;
    if (key == "aiAddress" && !q.url.empty()) return q.url;
    if (key == "aiModel" && !q.model.name.empty()) return q.model.name;
    if (key == "aiFind" && !s.ai.find.empty()) return s.ai.find;
    dim = true;
    if (key == "aiAddress") return "click to enter it";
    if (key == "aiModel") return serviceLocal(q.url) ? "the first it has" : "click to enter it";
    if (key == "aiKey") return s.ai.keyKept ? "kept by Windows" : q.keyNeeded ? "click to enter it" : "none";
    return "";
}

std::string aiSettingSays(const UiState& s, bool& bad) {
    const AiSetup& t = s.ai;
    const AiService q = chosenAi(s);
    bad = t.bad && t.run == 0;
    if (q.name.empty())
        return "With an AI set up here, Melange can ask it by itself, for example to fill in a new component from a datasheet. Choose a provider you have a key for, or a program "
               "that runs a model on this PC. Without one everything else works just the same, and you can still use any AI chat by copy and paste. "
               "Nothing is sent before you ask for it.";
    if (t.run != 0) return t.listing ? "Asking for its models\xE2\x80\xA6" : "Asking it for one word\xE2\x80\xA6";
    if (!t.says.empty()) return t.says;
    const std::string wrong = serviceMissing(q, t.keyKept);
    std::string out = wrong.empty() ? "Ready. " : wrong + ". ";
    if (q.keyNeeded && !t.keyKept && !q.keys.empty()) out += "You get one at " + q.keys + ". ";
    return out + q.about;
}

}  // namespace ohm
