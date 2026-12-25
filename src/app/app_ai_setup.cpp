// src/app/app_ai_setup.cpp - the page AI of the settings: the provider, its address, the model and the key, tried out from
// there.  Whatever wants an AI asks the one set up here (chosenAi).
#include "app_internal.h"
#include "component_geom.h"

#include <algorithm>

namespace ohm {

AiService chosenAi(const UiState& ui) { return configuredService(ui.ai.providers, ui.prefs.aiProvider, ui.prefs.aiAddress, ui.prefs.aiModel); }

namespace {

/// Another service or model than before: what was said of the last one goes.
void changed(App& a, Host& host) {
    AiSetup& t = a.ui.ai;
    if (t.run != 0) host.stopAi();
    t.run = 0;
    t.says.clear();
    t.bad = false;
    t.keyKept = host.keyKept(serviceHost(chosenAi(a.ui).url));
}

void newService(App& a, Host& host) {
    a.ui.ai.models.clear();
    a.ui.ai.find.clear();
    a.ui.settings.top = 0;
    changed(a, host);
}

void says(App& a, const std::string& text, bool bad) {
    a.ui.ai.says = text;
    a.ui.ai.bad = bad;
}

}  // namespace

void FrameDesk::aiReady(App& a) {
    AiSetup& t = a.ui.ai;
    if (t.looked) return;
    t.looked = true;
    std::vector<std::string> warnings;
    t.providers = readServices(a.host_.modelText(Host::ModelFrom::Services, ""), warnings);
    for (const std::string& w : warnings) a.note(LogEntry::Kind::Warning, "File", w);
    t.keyKept = a.host_.keyKept(serviceHost(chosenAi(a.ui).url));
}

/// The provider of that name, "" for none.
void FrameDesk::aiProvider(App& a, const std::string& name) {
    Settings& p = a.ui.prefs;
    const AiService s = configuredService(a.ui.ai.providers, name, "", "");
    p.aiProvider = s.name;
    p.aiAddress = s.url;
    p.aiModel = s.models.empty() ? "" : s.models[0].name;
    p.aiByHand = 0;
    newService(a, a.host_);
    a.settingsApplied(true);
}

bool FrameDesk::aiSetupPress(App& a, const Button& b) {
    AiSetup& t = a.ui.ai;
    const AiService s = chosenAi(a.ui);
    a.dirtyPicture_ = true;
    if (b.key == "aiProvider") {
        std::vector<std::pair<std::string, std::string>> items;
        for (const AiService& q : t.providers) items.push_back({ q.name, q.name });
        items.push_back({ "None", "" });
        listAt(a.ui, valueBox(b.r), items, s.name.empty() ? "None" : s.name, "aiset:");
    } else if (b.key == "aiAddress" || b.key == "aiModel" || b.key == "aiKey" || b.key == "aiFind") {
        EditHelp h;
        std::string now;
        if (b.key == "aiKey") {   // never shown again
            const std::string host = serviceHost(s.url);
            if (host.empty()) return says(a, "Enter the address first: the key belongs to it", true), true;
            h.title = "Your key for " + s.name;
            h.hint = "Paste it here (Ctrl+V). Windows keeps it for you on this computer; Melange writes it into no file and sends it to " + host + " only.";
            if (!s.keys.empty()) h.hint += " You get one at " + s.keys + ".";
        } else if (b.key == "aiAddress") {
            now = s.url;
            h.title = "Where the service is";
            h.hint = "The address its documents or your local program show, often called base URL. The rest is added. Left empty, it is the usual one.";
            h.examples = { { "https://api.example.com/v1", "A service" }, { "http://127.0.0.1:8080", "On this PC" } };
        } else if (b.key == "aiModel") {
            now = a.ui.prefs.aiModel;
            h.title = "The model that answers";
            h.hint = serviceLocal(s.url) ? "Its name, as the server calls it. Left empty, it is the first one the server has." : "Its name, as the service writes it. Show its models lists them.";
            for (const AiModel& m : s.models) h.examples.push_back({ m.name, m.priceIn > 0 ? moneyText(m.priceIn) + " and " + moneyText(m.priceOut) + " for a million tokens read and written" : "" });
        } else {
            now = t.find;
            h.title = "Find a model";
            h.hint = "A part of its name: only those with it are shown.";
        }
        a.openEdit(kSettingEdit, b.key, b.r, now, h);
    } else if (b.kind == "model") {
        a.ui.prefs.aiModel = b.key;
        changed(a, a.host_);
        a.settingsApplied(true);
    } else if (b.key == "aiforget") {
        const std::string wrong = a.host_.keepKey(serviceHost(s.url), "");
        changed(a, a.host_);
        says(a, wrong.empty() ? "The key is forgotten." : wrong, !wrong.empty());
    } else if (b.key == "aistop") {
        changed(a, a.host_);
    } else if (b.key == "aitest" || b.key == "aimodels") {
        const bool list = b.key == "aimodels";
        std::string wrong = serviceMissing(s, t.keyKept);
        if (list && s.model.name.empty() && !s.url.empty() && (t.keyKept || !s.keyNeeded)) wrong = serviceUrlError(s.url);   // that is what the list is for
        if (a.ui.component.ai.run != 0) wrong = "The AI is still reading a datasheet: wait for it, or stop it there";
        if (a.ui.room.work.run != 0) wrong = "The AI is still answering a question: wait for it, or stop it there";
        if (!wrong.empty()) return says(a, wrong + ".", true), true;
        says(a, "", false);
        t.listing = list;
        t.run = a.host_.askAi(list ? askModels(s) : aiAsk(s, "This is a test. Answer with the one word OK."));
    } else {
        return false;
    }
    return true;
}

bool FrameDesk::aiTyped(App& a, const std::string& key, const std::string& text) {
    if (key != "aiKey" && key != "aiAddress" && key != "aiModel" && key != "aiFind") return false;
    a.dirtyPicture_ = true;
    AiSetup& t = a.ui.ai;
    Settings& p = a.ui.prefs;
    if (key == "aiFind") {
        t.find = text;
        a.ui.settings.top = 0;
        return true;
    }
    if (key == "aiKey") {
        if (text.empty()) return true;   // as it was
        const std::string host = serviceHost(chosenAi(a.ui).url);
        std::string wrong = keyError(text);
        if (wrong.empty()) wrong = a.host_.keepKey(host, text);
        changed(a, a.host_);
        if (!wrong.empty()) a.say(wrong, true);
        else says(a, "Windows keeps the key for " + host + ". Press Test it to see that it works.", false);
        return true;
    }
    if (key == "aiAddress") {
        const AiService own = configuredService(t.providers, p.aiProvider, "", "");
        const std::string url = text.empty() ? own.url : serviceUrl(text, own.claude());
        if (const std::string wrong = url.empty() ? "" : serviceUrlError(url); !wrong.empty()) return a.say(wrong, true), true;
        if (url == p.aiAddress) return true;
        p.aiAddress = url;
        newService(a, a.host_);
    } else {
        p.aiModel = text;
        changed(a, a.host_);
    }
    a.settingsApplied(true);
    return true;
}

void FrameDesk::aiSetupNews(App& a, const AiNews& n) {
    AiSetup& t = a.ui.ai;
    a.dirtyPicture_ = true;
    if (!n.done) return;
    t.run = 0;
    if (!n.error.empty()) return says(a, n.error, true);
    if (!t.listing) {
        const std::string tenths = std::to_string(static_cast<int>(n.seconds * 10 + 0.5));
        const std::string who = a.ui.prefs.aiModel.empty() ? "The model" : a.ui.prefs.aiModel;
        return says(a, "\xE2\x9C\x93  It works: " + who + " answered in " + (tenths.size() > 1 ? tenths.substr(0, tenths.size() - 1) : "0") + "." + tenths.back() + " s.", false);
    }
    t.models = modelNames(n.text);
    std::sort(t.models.begin(), t.models.end());
    a.ui.settings.top = 0;
    if (t.models.empty()) return says(a, "It answered, but has no list of models: type the name.", true);
    says(a, t.models.size() == 1 ? "It has one model. Click it to use it." : "It has " + std::to_string(t.models.size()) + " models. Click the one to use.", false);
}

void FrameDesk::settingsDone(App& a) {
    const bool back = a.ui.settings.open && a.ui.settings.back;
    a.closeDialogs();
    if (back) a.ui.component.open = true;   // it was opened from there
}

}  // namespace ohm
