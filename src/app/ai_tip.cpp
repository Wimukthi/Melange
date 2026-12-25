// src/app/ai_tip.cpp - ai_tip.h: the page "Teach Melange a tip", its questions and its trial.
#include "ai_tip.h"

#include <algorithm>

#include "ai_write.h"
#include "app_internal.h"
#include "page.h"

namespace ohm {

namespace {

AiTipState& own(App& a) { return a.ui.room.tip; }

bool busy(const App& a) {
    const AiWork& q = a.ui.room.work;
    return a.ui.room.tip.trying || (q.feature == "tip" && (q.run != 0 || q.confirm));
}

std::string lib(App& a) { return FrameDesk::host(a).modelText(Host::ModelFrom::Hints, ""); }

void ask(App& a) {
    AiTipState& t = own(a);
    const std::string words = aiWords(a, "tip", "first", { { "LANGUAGE", aiTipLanguage(lib(a)) }, { "CIRCUIT", aiCircuit(a) }, { "WISH", t.wish } });
    if (words.empty() || !aiStart(a, "tip", { words })) return;
    AiTipState n;
    n.wish = t.wish;
    n.asked = 1;
    t = std::move(n);
}

void askChange(App& a) {
    AiTipState& t = own(a);
    const std::string words = aiWords(a, "tip", "change", { { "WISH", t.change } });
    std::vector<std::string> turns = t.turns;
    while (turns.size() > 6) turns.erase(turns.begin() + 1, turns.begin() + 3);
    turns.push_back(words);
    if (words.empty() || !aiStart(a, "tip", turns)) return;
    t.asked = 1;
}

void answer(App& a, const std::string& text) {
    AiTipState& t = own(a);
    a.redraw();
    const AiWritten w = aiWritten(text);
    t.turns = a.ui.room.work.turns;
    t.turns.push_back(text.substr(0, 8000));
    t.says = w.says;
    t.cannot = w.texts.empty() ? w.cannot : "";
    t.text = w.texts.empty() ? "" : w.texts.front();
    t.used = false;
    t.check = std::make_shared<AiTipCheck>();
    if (!t.cannot.empty()) return;
    // On examples and a copy of the circuit, in the background.
    t.trying = true;
    t.job = aiLater(a, [out = t.check, text = t.text, rules = lib(a), library = a.ed.library(), here = a.ed.whole(), prefix = a.ed.prefix()](const RunControl& c) { *out = aiTipCheck(text, rules, library, here, prefix, c); });
}

/// The trial is done: what is wrong goes back to the AI, within the yes the person gave for this wish.
void tried(App& a) {
    AiTipState& t = own(a);
    AiWork& q = a.ui.room.work;
    t.trying = false;
    a.redraw();
    if (!t.job.ok()) t.check->problem = "the trial did not end well: " + t.job.error();
    if (t.check->problem.empty() || t.job.cancelled() || t.asked >= kTipQuestions || q.feature != "tip" || q.run != 0 || q.confirm || a.ui.component.ai.run != 0) return;
    const std::string words = aiWords(a, "tip", "again", { { "PROBLEM", t.check->problem } });
    if (words.empty()) return;
    q.turns = t.turns;
    q.turns.push_back(words);
    FrameDesk::aiSendWork(a);
    if (q.run != 0) ++t.asked;
}

void tick(App& a) {
    if (own(a).trying && own(a).job.done()) tried(a);
}

void wait(App& a) {
    if (!own(a).trying) return;
    own(a).job.wait();
    tick(a);
}

void fresh(App& a) {
    own(a).job.cancel();
    own(a) = AiTipState{};
}

void command(App& a, const std::string& what) {
    AiTipState& t = own(a);
    if (what == "stop") {
        t.job.cancel();
    } else if (busy(a)) {
        return;
    } else if (what == "go" && !t.wish.empty()) {
        ask(a);
    } else if (what == "again" && !t.change.empty() && !t.turns.empty()) {
        askChange(a);
    } else if (what == "copy" && !t.text.empty()) {
        FrameDesk::aiCopy(a, t.text);
    } else if (what == "keep" && t.check != nullptr && t.check->problem.empty() && !t.check->key.empty() && !t.used) {
        const std::string wrong = FrameDesk::host(a).saveTip(t.check->key, "# " + t.check->name + ": drafted by an AI from the words of a person, who kept it.\n" + t.text + "\n");
        if (!wrong.empty()) return FrameDesk::tell(a, wrong);
        t.used = true;
        FrameDesk::assistRead(a);
        FrameDesk::tell(a, "Melange knows this tip now, also without an AI");
    }
}

void typed(App& a, const std::string& what, const std::string& text) {
    std::string t;
    for (const char c : text) t += static_cast<unsigned char>(c) < 32 ? ' ' : c;
    if (t.size() > 1500) return FrameDesk::tell(a, "That is too long: say it in fewer words");
    if (what == "wish") own(a).wish = t;
    else if (what == "change") own(a).change = t;
}

bool box(const App& a, const std::string& what, EditHelp& h, std::string& now) {
    if (what != "wish" && what != "change") return false;
    now = what == "wish" ? a.ui.room.tip.wish : a.ui.room.tip.change;
    if (what == "change") {
        h.title = "What should be different";
        h.hint = "In your own words. The AI gets the tip it wrote.";
        h.examples = { { "only above 12 V", "" }, { "say it in simpler words", "" }, { "add a fix with one click", "" }, { "as advice, not as a mistake", "" } };
        return true;
    }
    h.title = "What Melange should know";
    h.hint = "A mistake to warn of, something to explain, or what often comes next. Say when it holds, with numbers.";
    h.examples = { { "warn when an LED gets more than 20 mA", "A warning, with a fix" }, { "warn when a base resistor is above 100k", "" }, { "explain a resistor and a capacitor in series across a switch", "An explanation" }, { "after a bridge rectifier suggest a 1000u capacitor", "What comes next" } };
    return true;
}

std::string beginning(const PageRows& p, const std::string& s) {
    size_t n = static_cast<size_t>(std::max(12.0f, (p.x1 - p.x0 - 24) / 6.4f));
    if (s.size() <= n) return s;
    while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;
    return s.substr(0, n) + "\xE2\x80\xA6";
}

void page(PageRows& p, const UiState& s, const Editor&, const Engine&) {
    const AiTipState& t = s.room.tip;
    const AiWork& q = s.room.work;
    if (t.trying || (q.feature == "tip" && (q.run != 0 || q.confirm))) {
        p.said(t.wish, true);
        if (!t.change.empty()) p.said(t.change, true);
        if (t.trying) {
            p.heading("Melange tries it");
            p.text("on every example and on a copy of your circuit.");
            p.act("Stop", "ends the trial", "ai:tip|stop");
            return;
        }
        if (q.confirm) p.text("If the tip does not work, Melange tells the AI why by itself: up to " + std::to_string(kTipQuestions) + " questions for this wish.");
        (void)aiStatus(p, s, "tip");
        return;
    }
    p.text("The AI writes a tip for the drawing assistant. Melange tries it, and you decide. Once kept, it works without an AI.");
    p.box("What Melange should know", t.wish.empty() ? "Click here and say it" : beginning(p, t.wish), "ai:tip|wish", "Click, then type: examples to pick from appear beside it", true);
    p.act(t.text.empty() ? "Write the tip" : "Write it anew", "asks the AI, up to " + std::to_string(kTipQuestions) + " times", "ai:tip|go", !t.wish.empty());
    if (aiStatus(p, s, "tip")) return;
    if (!t.cannot.empty()) {
        p.heading("The AI says it cannot be done so");
        p.said(t.cannot);
        p.said(t.says);
    }
    if (t.text.empty() || t.check == nullptr) return;
    p.heading(t.check->name.empty() ? "The tip" : t.check->name);
    p.said(t.says);
    if (!t.check->problem.empty()) {
        p.heading("It does not work yet");
        p.text(t.check->problem);
        p.text("Say what to change, or write it anew.");
    } else {
        p.heading("What Melange found");
        for (const std::string& l : t.check->lines) p.text(l);
        p.text("The numbers were tried, the words were not: read them before you keep the tip.");
        if (t.used) p.text("Kept, in Documents\\Melange\\Hints\\" + t.check->key + ".txt. To take it away, delete that file.");
        else p.act("Keep this tip", "Melange uses it from now on", "ai:tip|keep");
    }
    p.heading("The rule");
    p.said(t.text);
    p.act("Copy it", "the text, to paste elsewhere", "ai:tip|copy");
    p.box("Not quite right?", t.change.empty() ? "Click here to say what to change" : beginning(p, t.change), "ai:tip|change", "Click, then type what should be different", true);
    p.act("Change it", "asks the AI with your words", "ai:tip|again", !t.change.empty());
}

}  // namespace

AiFeature tipFeature() {
    AiFeature f{};
    f.key = "tip";
    f.title = "Teach Melange a tip";
    f.menu = "Teach Melange a tip\xE2\x80\xA6";
    f.says = "New tips for the drawing assistant from your words. They work without an AI afterwards.";
    f.page = page;
    f.command = command;
    f.box = box;
    f.typed = typed;
    f.answer = answer;
    f.tick = tick;
    f.fresh = fresh;
    f.wait = wait;
    return f;
}

}  // namespace ohm
