// src/app/app_ai.cpp - the component editor filled in by an AI service or a model on this computer: who is asked, the
// datasheet, the key, the question sent once the person has said so, and the answer taken into the form.
#include "app_internal.h"
#include "component_geom.h"
#include "../core/answer.h"

#include <algorithm>
#include <cstdlib>

namespace ohm {

namespace {

void choose(App& a, Host& host, int which) {
    AiDesk& t = a.ui.component.ai;
    t.which = which;
    t.confirm = 0;
    t.error.clear();
    const AiService* s = t.service();
    const std::string own = s != nullptr && s->address ? serviceUrl(a.ui.prefs.aiAddress) : std::string();
    t.url = s == nullptr ? "" : !own.empty() && serviceUrlError(own).empty() ? own : s->url;
    t.keyKept = s != nullptr && host.keyKept(serviceHost(t.url));
}

/// What stands in the way of asking, "" for nothing.
std::string missing(const AiDesk& t) {
    const AiService* s = t.service();
    if (s == nullptr) return "Choose first who reads the datasheet";
    if (const std::string wrong = datasheetError(*s, t.sheet != nullptr ? *t.sheet : Datasheet{}); !wrong.empty()) return wrong;
    if (s->keyNeeded && !t.keyKept) return "Enter your key for " + serviceHost(t.url) + " first";
    return serviceUrlError(t.url);
}

}  // namespace

void FrameDesk::aiReady(App& a) {
    AiDesk& t = a.ui.component.ai;
    if (t.looked) return;
    t.looked = true;
    std::vector<std::string> warnings;
    t.services = readServices(a.host_.modelText(Host::ModelFrom::Services, ""), warnings);
    for (const std::string& w : warnings) a.note(LogEntry::Kind::Warning, "File", w);
    int which = -1;
    for (size_t k = 0; k < t.services.size(); ++k)
        if (t.services[k].name == a.ui.prefs.aiService) which = static_cast<int>(k);
    choose(a, a.host_, which);
}

void FrameDesk::aiSend(App& a, bool correction) {
    ComponentForm& f = a.ui.component;
    AiDesk& t = f.ai;
    t.confirm = 0;
    const std::string file = a.host_.modelText(Host::ModelFrom::Question, "");
    const std::string question = aiQuestion(file, f.d.name, f.answered ? "" : f.d.kind);
    if (file.empty() || question.empty()) return a.say("The question's text is missing: lib\\AI question.txt beside Melange.exe", true);
    if (const std::string wrong = missing(t); !wrong.empty()) return a.say(wrong, true);
    t.error.clear();
    t.seconds = 0;
    t.letters = 0;
    t.run = a.host_.askAi(aiAsk(*t.service(), t.url, question, *t.sheet, f.answer, correction ? aiCorrection(file, askProblems(f)) : ""));
}

bool FrameDesk::formAi(App& a, const std::string& key) {
    ComponentForm& f = a.ui.component;
    AiDesk& t = f.ai;
    if (key == "who") {
        std::vector<std::pair<std::string, std::string>> items = { { "Any AI chat, by copy and paste", "who:-1" } };
        for (size_t k = 0; k < t.services.size(); ++k) items.push_back({ t.services[k].name, "who:" + std::to_string(k) });
        listBelow(a.ui, key, items, t.service() == nullptr ? items[0].first : t.service()->name);
    } else if (key.rfind("who:", 0) == 0) {
        if (t.run != 0) a.host_.stopAi(), t.run = 0;
        choose(a, a.host_, std::atoi(key.c_str() + 4));
        a.ui.prefs.aiService = t.service() == nullptr ? "" : t.service()->name;
        a.host_.settingsChanged();
    } else if (key == "pdf") {
        Datasheet d = a.host_.askDatasheet();
        if (!d.error.empty()) return a.say(d.error, true), true;
        if (!d.has()) return true;
        t.sheet = std::make_shared<const Datasheet>(std::move(d));
        t.confirm = 0;
        t.error.clear();
        if (t.service() != nullptr)
            if (const std::string wrong = datasheetError(*t.service(), *t.sheet); !wrong.empty()) a.say(wrong, true);
    } else if (key == "aiforget") {
        const std::string host = serviceHost(t.url), wrong = a.host_.keepKey(host, "");
        t.keyKept = a.host_.keyKept(host);
        if (!wrong.empty()) a.say(wrong, true);
        else tell(a, "The key for " + host + " is forgotten");
    } else if (key == "aiask" || key == "aicorrect") {
        if (const std::string wrong = missing(t); !wrong.empty()) return a.say(wrong, true), true;
        const bool again = key == "aicorrect";
        if (serviceLocal(t.url)) aiSend(a, again);   // nothing leaves this computer, and it costs nothing
        else t.confirm = again ? 2 : 1;
    } else if (key == "aisend") {
        if (t.confirm != 0) aiSend(a, t.confirm == 2);
    } else if (key == "aino") {
        t.confirm = 0;
    } else if (key == "aistop") {
        a.host_.stopAi();
        t.run = 0;
        t.error = "Stopped. The service may still charge for what it had read.";
        if (serviceLocal(t.url)) t.error = "Stopped.";
    } else {
        return false;
    }
    return true;
}

bool FrameDesk::aiEdit(App& a, const Button& b) {
    if (b.key != "aikey" && b.key != "aiurl") return false;
    const AiDesk& t = a.ui.component.ai;
    const std::string host = serviceHost(t.url);
    EditHelp h;
    if (b.key == "aikey") {
        h.title = "Your key for " + host;
        h.hint = "Paste it here (Ctrl+V). Windows keeps it for you on this computer; Melange writes it into no file and sends it to " + host + " only.";
        if (t.service() != nullptr && !t.service()->keys.empty()) h.hint += " You get one at " + t.service()->keys + ".";
    } else {
        h.title = "Where the server is";
        h.hint = "The address your local AI program shows when its server runs. The rest is added.";
        h.examples = { { "http://127.0.0.1:8080", "llama.cpp" }, { "http://127.0.0.1:1234", "LM Studio" }, { "http://127.0.0.1:11434", "Ollama" } };
    }
    const std::string now = b.key == "aikey" ? "" : t.url;
    a.openEdit(kSettingEdit, "comp:" + b.key, b.r, now, h);
    a.ui.edit.input = b.r;
    a.host_.showEdit(b.r, now);
    return true;
}

bool FrameDesk::aiTyped(App& a, const std::string& key, const std::string& text) {
    if (key != "aikey" && key != "aiurl") return false;
    AiDesk& t = a.ui.component.ai;
    t.confirm = 0;
    if (key == "aikey") {
        if (text.empty()) return true;   // as it was
        std::string wrong = keyError(text);
        if (wrong.empty()) wrong = a.host_.keepKey(serviceHost(t.url), text);
        t.keyKept = a.host_.keyKept(serviceHost(t.url));
        if (!wrong.empty()) a.say(wrong, true);
        else t.error.clear(), tell(a, "Windows keeps the key for " + serviceHost(t.url));
        return true;
    }
    const std::string url = serviceUrl(text);
    if (const std::string wrong = url.empty() ? "" : serviceUrlError(url); !wrong.empty()) return a.say(wrong, true), true;
    a.ui.prefs.aiAddress = url;   // empty: the file's again
    a.host_.settingsChanged();
    choose(a, a.host_, t.which);
    return true;
}

void FrameDesk::aiNews(App& a, const AiNews& n) {
    ComponentForm& f = a.ui.component;
    AiDesk& t = f.ai;
    if (n.run == 0 || n.run != t.run) {   // the form it was for is gone
        if (t.run == 0) a.host_.stopAi();
        return;
    }
    a.dirtyPicture_ = true;
    t.seconds = n.seconds;
    t.letters = n.letters;
    if (!n.done) return;
    t.run = 0;
    const AiService s = t.service() != nullptr ? *t.service() : AiService{};
    const double cost = (n.tokensIn * s.priceIn + n.tokensOut * s.priceOut) / 1e6;
    const std::string paid = cost > 0 ? " It cost about " + moneyText(cost) + "." : "";
    if (!n.error.empty()) {
        t.error = n.error + paid;
    } else if (const AiAnswer r = readAnswer(n.text); !r.error.empty()) {
        std::string began = n.text.substr(0, 160);
        while (!began.empty() && (static_cast<unsigned char>(began.back()) & 0x80) != 0) began.pop_back();   // not half a letter
        t.error = "It did not answer in the form Melange can read. It began: " + began + paid;
    } else {
        if (a.ui.editPart >= 0 && a.ui.editKey.rfind("comp:", 0) == 0) a.editCancelled();   // the boxes change places
        formAnswer(a, n.text);
        f.told += paid;
    }
    if (f.open) return;
    if (t.error.empty()) tell(a, "The AI has filled in " + (f.d.name.empty() ? std::string("your component") : f.d.name) + ": see Edit, New component");
    else a.say("The AI gave no answer for your component: see Edit, New component", true);
}

}  // namespace ohm
