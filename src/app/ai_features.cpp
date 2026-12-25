// src/app/ai_features.cpp - ai_work.h: the features of the menu AI, the page each has in the right panel, and the one
// question they share: its yes, its running, its answer.
#include "app_internal.h"
#include "component_geom.h"
#include "page.h"
#include "../core/answer.h"

#include <algorithm>

namespace ohm {

const std::vector<AiFeature>& aiFeatures() {
    static const std::vector<AiFeature> all = { askFeature(), fixFeature(), goalFeature(), drawFeature(), writeFeature(), tipFeature() };
    return all;
}

const AiFeature* aiFeature(const std::string& key) {
    for (const AiFeature& f : aiFeatures())
        if (key == f.key) return &f;
    return nullptr;
}

bool aiThere(const UiState& s) { return !chosenAi(s).name.empty() && serviceMissing(chosenAi(s), s.ai.keyKept).empty(); }

bool aiPage(PageRows& p, const std::string& topic, const UiState& s, const Editor& e, const Engine& g) {
    const AiFeature* f = topic.rfind("ai:", 0) == 0 ? aiFeature(topic.substr(3)) : nullptr;
    if (f == nullptr) return false;
    p.out.back().text = f->title;
    if (!aiThere(s)) {
        p.text(f->says);
        p.text("An AI does this for you once you have set one up: a service on the internet with your own key, or a model that runs on this computer.");
        const std::string wrong = chosenAi(s).name.empty() ? "" : serviceMissing(chosenAi(s), s.ai.keyKept);
        if (!wrong.empty()) p.text(wrong + ".");
        p.act("Set up an AI", "opens the page AI of the settings", "ai:settings");
        return true;
    }
    f->page(p, s, e, g);
    return true;
}

bool aiStatus(PageRows& p, const UiState& s, const char* feature) {
    const AiWork& w = s.room.work;
    const bool mine = w.feature == feature;
    if (mine && w.confirm) {
        const AiService& q = w.asked;
        size_t letters = 0;
        for (const std::string& t : w.turns) letters += t.size();
        const auto [low, high] = askCost(q, {}, letters);
        p.heading("Send this?");
        p.text("Your words and this circuit's parts, values and readings go to " + serviceHost(q.url) + (q.model.name.empty() ? "" : " (" + q.model.name + ")") + ". No file names, nothing else." +
               (high > 0 ? " About " + moneyText(low) + " to " + moneyText(high) + "." : " The service may charge you for it."));
        p.act("Send it", "just this once", "ai:send");
        p.act("Send, and stop asking me", "until Melange is closed", "ai:always");
        p.act("Do not send it", "nothing has left this computer", "ai:no");
        return true;
    }
    if (w.run != 0) {
        p.heading(mine ? "The AI is answering" : "The AI is busy with something else");
        p.text(std::to_string(static_cast<int>(w.seconds)) + " s" + (w.letters > 0 ? ", " + std::to_string(w.letters) + " letters so far" : ", it is reading and thinking"));
        p.act("Stop", "ends the question", "ai:stop");
        return true;
    }
    if (mine && !w.error.empty()) p.text(w.error);
    else if (mine && !w.paid.empty()) p.text(w.paid);
    return false;
}

namespace {

/// Another question is under way that this one would end.
std::string busy(const UiState& ui) {
    if (ui.component.ai.run != 0) return "The AI is still filling in a component: wait for it, or stop it there";
    if (ui.room.work.run != 0) return "The AI is still answering: wait for it, or stop it";
    return {};
}

}  // namespace

void FrameDesk::aiSendWork(App& a) {
    AiWork& w = a.ui.room.work;
    w.confirm = false;
    if (const std::string wrong = busy(a.ui); !wrong.empty()) return a.say(wrong, true);
    a.ui.ai.run = 0;   // a test of the settings under way ends
    w.error.clear();
    w.paid.clear();
    w.seconds = 0;
    w.letters = 0;
    w.run = a.host_.askAi(aiAsk(w.asked, w.turns));
    a.dirtyPicture_ = true;
}

bool FrameDesk::aiStartWork(App& a, const char* feature, std::vector<std::string> turns) {
    aiReady(a);
    a.dirtyPicture_ = true;
    AiWork& w = a.ui.room.work;
    const AiService s = chosenAi(a.ui);
    std::string wrong = busy(a.ui);
    if (wrong.empty()) wrong = s.name.empty() ? "Set up an AI first: Settings, page AI" : serviceMissing(s, a.ui.ai.keyKept);
    if (wrong.empty() && turns.empty()) wrong = "There is nothing to ask";
    if (!wrong.empty()) return a.say(wrong, true), false;
    w.feature = feature;
    w.turns = std::move(turns);
    w.asked = s;
    w.error.clear();
    w.paid.clear();
    if (serviceLocal(s.url) || w.agreed == serviceHost(s.url)) aiSendWork(a);
    else w.confirm = true;
    return true;
}

bool aiStart(App& a, const char* feature, std::vector<std::string> turns) { return FrameDesk::aiStartWork(a, feature, std::move(turns)); }

bool FrameDesk::aiCommand(App& a, const std::string& c) {
    if (c.rfind("ai:", 0) != 0) return false;
    AiWork& w = a.ui.room.work;
    const size_t bar = c.find('|');
    const std::string key = c.substr(3, bar == std::string::npos ? bar : bar - 3), what = bar == std::string::npos ? std::string() : c.substr(bar + 1);
    a.dirtyPicture_ = true;
    if (key == "open") {
        const AiFeature* f = aiFeature(what);
        if (f == nullptr) return true;
        aiReady(a);
        if (f->opened != nullptr) f->opened(a);   // before the selection goes
        open(a, "ai:" + what);
    } else if (key == "settings") {
        a.openSettings("AI");
    } else if (key == "send" || key == "always") {
        if (!w.confirm) return true;
        if (key == "always") w.agreed = serviceHost(w.asked.url);
        aiSendWork(a);
    } else if (key == "no") {
        w.confirm = false;
    } else if (key == "stop") {
        if (w.run == 0) return true;
        a.host_.stopAi();
        w.run = 0;
        w.error = serviceLocal(w.asked.url) ? "Stopped." : "Stopped. The service may still charge for what it had read.";
    } else if (const AiFeature* f = aiFeature(key); f != nullptr && f->command != nullptr) {
        f->command(a, what);
    }
    return true;
}

bool FrameDesk::aiBox(App& a, const std::string& what, const Rc& at) {
    if (what.rfind("ai:", 0) != 0) return false;
    const size_t bar = what.find('|');
    const AiFeature* f = bar == std::string::npos ? nullptr : aiFeature(what.substr(3, bar - 3));
    EditHelp h;
    std::string now;
    if (f == nullptr || f->box == nullptr || !f->box(a, what.substr(bar + 1), h, now)) return true;
    h.own = true;   // wide: whole sentences
    a.openEdit(kSettingEdit, "page:" + what, at, now, h);
    return true;
}

bool FrameDesk::aiBoxTyped(App& a, const std::string& what, const std::string& text) {
    if (what.rfind("ai:", 0) != 0) return false;
    const size_t bar = what.find('|');
    const AiFeature* f = bar == std::string::npos ? nullptr : aiFeature(what.substr(3, bar - 3));
    if (f != nullptr && f->typed != nullptr) f->typed(a, what.substr(bar + 1), text);
    return true;
}

bool FrameDesk::aiWorkNews(App& a, const AiNews& n) {
    AiWork& w = a.ui.room.work;
    if (n.run == 0 || n.run != w.run) return false;
    a.dirtyPicture_ = true;
    w.seconds = n.seconds;
    w.letters = n.letters;
    if (!n.done) return true;
    w.run = 0;
    const AiModel& m = w.asked.model;
    if (const double cost = (n.tokensIn * m.priceIn + n.tokensOut * m.priceOut) / 1e6; cost > 0) w.paid = "It cost about " + moneyText(cost) + ".";
    const AiFeature* f = aiFeature(w.feature);
    if (!n.error.empty()) w.error = n.error + (w.paid.empty() ? "" : " " + w.paid);
    else if (n.text.find_first_not_of(" \r\n\t") == std::string::npos) w.error = "The AI answered nothing. Try once more.";
    else if (f != nullptr && f->answer != nullptr) f->answer(a, n.text);
    if (f != nullptr && w.run == 0 && a.ui.topic != std::string("ai:") + f->key) {   // the person looks at something else meanwhile
        if (w.error.empty()) tell(a, std::string("The AI has answered: menu AI, ") + f->menu);
        else a.say(std::string("The AI gave no answer: menu AI, ") + f->menu, true);
    }
    return true;
}

void FrameDesk::aiTick(App& a) {
    for (const AiFeature& f : aiFeatures())
        if (f.tick != nullptr) f.tick(a);
}

void FrameDesk::aiFresh(App& a) {   // another document
    assistFresh(a);
    AiWork& w = a.ui.room.work;
    w.confirm = false;
    if (w.run != 0 && w.feature != "draw") {   // its answer would be about the circuit that is gone
        a.host_.stopAi();
        w.run = 0;
    }
    w.error.clear();
    w.paid.clear();
    for (const AiFeature& f : aiFeatures())
        if (f.fresh != nullptr) f.fresh(a);
}

void FrameDesk::aiWait(App& a) {
    assistWait(a);
    for (const AiFeature& f : aiFeatures())
        if (f.wait != nullptr) f.wait(a);
}

void aiAdopt(App& a, Schematic s, const std::string& said) { FrameDesk::aiAdoptWork(a, std::move(s), said); }

void FrameDesk::aiAdoptWork(App& a, Schematic s, const std::string& said) {
    a.editCancelled();
    a.ed.adopt(std::move(s));
    a.sync();
    a.dirtyPicture_ = true;
    if (!a.ui.messageIsError) tell(a, said);
}

Job<AiTrial> aiTryLater(App& a, Schematic s, int divs) { return FrameDesk::aiTryWork(a, std::move(s), divs); }

Job<AiTrial> FrameDesk::aiTryWork(App& a, Schematic s, int divs) {
    Host* host = &a.host_;
    return submit<AiTrial>(a.jobs_, [s = std::move(s), divs](const RunControl& c) { return aiTry(s, c.cancel, divs); }, [host] { host->wake(); });
}

AiBack aiBack(App& a) { return FrameDesk::aiBackWork(a); }

AiBack FrameDesk::aiBackWork(App& a) {
    Host* host = &a.host_;
    return { a.jobs_, [host] { host->wake(); } };
}

Job<bool> aiLater(App& a, std::function<void(const RunControl&)> work) {
    const AiBack back = aiBack(a);
    return submit<bool>(back.pool, [work = std::move(work)](const RunControl& c) { work(c); return true; }, back.wake);
}

std::string FrameDesk::aiFile(App& a, const std::string& name) { return a.host_.modelText(Host::ModelFrom::Words, name); }

std::string aiWords(App& a, const char* key, const std::string& section, const std::vector<std::pair<std::string, std::string>>& put) {
    std::string text = aiSection(FrameDesk::aiFile(a, key), section);
    if (text.empty()) {
        FrameDesk::aiFileMissing(a, key);
        return {};
    }
    std::vector<std::pair<std::string, std::string>> all = put;
    if (text.find("[ABOUT]") != std::string::npos) all.push_back({ "ABOUT", aiSection(FrameDesk::aiFile(a, "about"), "about") });
    std::string out;   // in one pass: what is put in is not looked through again
    for (size_t at = 0; at < text.size();) {
        bool done = false;
        for (const auto& [word, with] : all)
            if (text[at] == '[' && text.compare(at, word.size() + 2, "[" + word + "]") == 0) {
                out += with;
                at += word.size() + 2;
                done = true;
                break;
            }
        if (!done) out += text[at++];
    }
    return out;
}

void FrameDesk::aiFileMissing(App& a, const std::string& name) { a.say("The words for the AI are missing: lib\\AI " + name + ".txt beside Melange.exe", true); }

}  // namespace ohm
