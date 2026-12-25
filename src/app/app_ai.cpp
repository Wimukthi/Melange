// src/app/app_ai.cpp - the component editor filled in by the AI that is set up (app_ai_setup.cpp): the datasheet, the
// question sent once the person has said so, and the answer taken into the form.
#include "app_internal.h"
#include "component_geom.h"
#include "../core/answer.h"

#include <algorithm>
#include <cstdlib>

namespace ohm {

namespace {

/// What stands in the way of asking, "" for nothing.
std::string missing(const UiState& ui) {
    const AiService s = formAi(ui);
    const AiDesk& t = ui.component.ai;
    if (const std::string wrong = serviceMissing(s, ui.ai.keyKept); !wrong.empty()) return wrong;
    return datasheetError(s, t.sheet != nullptr ? *t.sheet : Datasheet{});
}

}  // namespace

void FrameDesk::aiSend(App& a, bool correction) {
    ComponentForm& f = a.ui.component;
    AiDesk& t = f.ai;
    t.confirm = 0;
    const std::string file = a.host_.modelText(Host::ModelFrom::Question, "");
    const std::string question = aiQuestion(file, f.d.name, f.answered ? "" : f.d.kind);
    if (file.empty() || question.empty()) return a.say("The question's text is missing: lib\\AI question.txt beside Melange.exe", true);
    if (const std::string wrong = missing(a.ui); !wrong.empty()) return a.say(wrong, true);
    if (a.ui.room.work.run != 0) return a.say("The AI is still answering something else: wait for it, or stop it on its page", true);
    t.error.clear();
    t.seconds = 0;
    t.letters = 0;
    t.asked = ohm::formAi(a.ui);
    a.ui.ai.run = 0;   // a test under way ends: there is one question at a time
    t.run = a.host_.askAi(aiAsk(t.asked, question, *t.sheet, f.answer, correction ? aiCorrection(file, askProblems(f)) : ""));
}

bool FrameDesk::formAi(App& a, const std::string& key) {
    ComponentForm& f = a.ui.component;
    AiDesk& t = f.ai;
    if (key == "who") {
        const AiService s = chosenAi(a.ui);
        const std::string chat = "Any AI chat, by copy and paste", own = s.name + (s.model.name.empty() ? "" : ": " + s.model.name);
        std::vector<std::pair<std::string, std::string>> items = { { chat, "who:chat" } };
        if (!s.name.empty()) items.push_back({ own, "who:ai" });
        items.push_back({ s.name.empty() ? "Set up an AI that Melange asks\xE2\x80\xA6" : "AI settings\xE2\x80\xA6", "aisettings" });
        listBelow(a.ui, key, items, ohm::formAi(a.ui).name.empty() ? chat : own);
    } else if (key == "who:chat" || key == "who:ai") {
        if (t.run != 0) a.host_.stopAi(), t.run = 0;
        t.confirm = 0;
        t.error.clear();
        a.ui.prefs.aiByHand = key == "who:chat" ? 1 : 0;
        a.host_.settingsChanged();
    } else if (key == "aisettings") {
        t.confirm = 0;
        a.openSettings("AI");
        a.ui.settings.back = true;
    } else if (key == "pdf") {
        Datasheet d = a.host_.askDatasheet();
        if (!d.error.empty()) return a.say(d.error, true), true;
        if (!d.has()) return true;
        t.sheet = std::make_shared<const Datasheet>(std::move(d));
        t.confirm = 0;
        t.error.clear();
        if (const AiService s = ohm::formAi(a.ui); !s.name.empty())
            if (const std::string wrong = datasheetError(s, *t.sheet); !wrong.empty()) a.say(wrong, true);
    } else if (key == "aiask" || key == "aicorrect") {
        if (const std::string wrong = missing(a.ui); !wrong.empty()) return a.say(wrong, true), true;
        const bool again = key == "aicorrect";
        if (serviceLocal(ohm::formAi(a.ui).url)) aiSend(a, again);   // nothing leaves this computer, and it costs nothing
        else t.confirm = again ? 2 : 1;
    } else if (key == "aisend") {
        if (t.confirm != 0) aiSend(a, t.confirm == 2);
    } else if (key == "aino") {
        t.confirm = 0;
    } else if (key == "aistop") {
        a.host_.stopAi();
        t.run = 0;
        t.error = "Stopped. The service may still charge for what it had read.";
        if (serviceLocal(t.asked.url)) t.error = "Stopped.";
    } else {
        return false;
    }
    return true;
}

void FrameDesk::aiNews(App& a, const AiNews& n) {
    ComponentForm& f = a.ui.component;
    AiDesk& t = f.ai;
    if (n.run != 0 && n.run == a.ui.ai.run) return aiSetupNews(a, n);
    if (aiWorkNews(a, n)) return;
    if (n.run == 0 || n.run != t.run) {   // the form it was for is gone
        if (t.run == 0 && a.ui.ai.run == 0 && a.ui.room.work.run == 0) a.host_.stopAi();
        return;
    }
    a.dirtyPicture_ = true;
    t.seconds = n.seconds;
    t.letters = n.letters;
    if (!n.done) return;
    t.run = 0;
    const AiModel& s = t.asked.model;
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
