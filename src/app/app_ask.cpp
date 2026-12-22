// src/app/app_ask.cpp - the component editor filled in by an AI chat: the question goes to the clipboard, the answer
// comes from it, and what is wrong with the result goes back as another question.  A service that Melange asks
// itself is app_ai.cpp; both answers are taken here.
#include "app_internal.h"
#include "component_geom.h"
#include "../core/answer.h"

#include <algorithm>

namespace ohm {

std::vector<std::string> askProblems(const ComponentForm& f) {
    std::vector<std::string> out = f.problems;
    if (!f.d.error.empty()) out.push_back(f.d.error);
    const ComponentKind* k = f.values ? findKind(f.d.kind) : nullptr;
    for (const FormCheck& c : f.checks) {
        if (k == nullptr || !c.job.done()) continue;
        const KindValue& q = *k->value(c.key);
        const KindResult r = c.job.ok() ? c.job.result() : KindResult{};
        if (r.ok) continue;
        const std::string why = !c.job.ok() ? c.job.error() : r.error;
        out.push_back(c.key + " (" + q.ask + "): " + (!why.empty() ? "it could not be measured: " + why : !r.detail.empty() ? r.detail :
                      "the datasheet value is " + kindNumber(r.wanted) + " " + q.unit + ", the model gives " + kindNumber(r.value) + " " + q.unit));
    }
    return out;
}

bool FrameDesk::formAsk(App& a, const std::string& key) {
    ComponentForm& f = a.ui.component;
    if (key == "ask") return aiReady(a), f.ask = true;
    if (key == "values" || key == "drawing" || key == "spice") return f.ask = false;   // the others show it
    if (key == "question" || key == "correct") {
        const std::string file = a.host_.modelText(Host::ModelFrom::Question, "");
        const std::string text = key == "question" ? aiQuestion(file, f.d.name, f.answered ? "" : f.d.kind) : aiCorrection(file, askProblems(f));
        if (file.empty() || text.empty()) return a.say("The question's text is missing: lib\\AI question.txt beside Melange.exe", true), true;
        if (!a.host_.copyText(text)) return a.say("Windows did not take the text: another program is using the clipboard. Try again", true), true;
        tell(a, key == "question" ? "Copied. Paste it into the chat (Ctrl+V) and attach the datasheet" : "Copied. Paste it into the same chat (Ctrl+V)");
        f.asked = true;
        return true;
    }
    if (key != "answer") return false;
    formAnswer(a, a.host_.modelText(Host::ModelFrom::Clipboard, ""));
    return true;
}

void FrameDesk::formAnswer(App& a, const std::string& text) {
    ComponentForm& f = a.ui.component;
    const AiAnswer r = readAnswer(text);
    a.dirtyPicture_ = true;
    if (!r.error.empty()) return a.say(r.error, true);
    const std::string named = f.d.name;
    f.answer = text;
    f.ai.error.clear();
    f.ai.confirm = 0;
    std::string told;
    if (r.kind.empty()) {
        formText(a, r.model, true);
        told = "From the answer: a SPICE model with " + std::to_string(f.d.pins.size()) + " pins. No automatic checks for such a model: try it in a small circuit.";
    } else {
        if (!f.values) f.values = true, f.drawing = false, f.d.given.clear();
        if (r.kind != f.d.kind) f.d.pins.clear(), f.d.drawing = ChipDrawing{}, f.d.given.clear();
        f.d.kind = r.kind;
        f.hand.clear();
        for (const std::string& key : r.left) f.d.given.erase(key);
        for (const auto& [key, g] : r.given) f.d.given[key] = g;
        f.valueTop = f.top = 0;
        f.picked = -1;
        const auto guesses = std::count_if(r.given.begin(), r.given.end(), [](const auto& g) { return g.second.page == "guess"; });
        const size_t all = findKind(r.kind)->values.size(), open = all - std::min(all, f.d.given.size());
        told = "From the answer: " + std::to_string(r.given.size()) + (r.given.size() == 1 ? " value" : " values") + (guesses > 0 ? ", " + std::to_string(guesses) + " guessed" : "") + (open > 0 ? "; " + std::to_string(open) + " left typical" : "") + ".";
        makeFromValues(f);
    }
    f.d.name = named.empty() ? r.name : named;
    if (!r.note.empty()) f.d.note = r.note;
    if (r.kind.empty()) readComponent(f.d);
    else makeFromValues(f);   // with its name
    numberPins(f.d, r.pins);
    checkValues(f, &a.jobs_);
    f.problems = r.problems;
    f.told = told + (r.remark.empty() ? "" : " The AI says: " + r.remark);
    f.answered = true;
    f.ask = !f.problems.empty() || !f.d.ready();   // else the filled-in form shows
    formSays(a);
}

}  // namespace ohm
