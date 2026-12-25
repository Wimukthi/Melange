// src/app/ai_draw.cpp - the menu AI's "Draw a circuit" (ai_work.h, ai_draw.h): the wish sent, the answer drawn and tried
// out, and the reasons sent back by itself when it is not right yet, for at most kDrawRounds questions.
#include "ai_draw.h"

#include "app_internal.h"
#include "page.h"

#include <algorithm>

namespace ohm {

namespace {

constexpr size_t kPartsLetters = 9000;

AiDrawState& stateOf(App& a) { return a.ui.room.draw; }

/// Sends a round.  The person said yes to all rounds at once: only another service is asked for again.
void send(App& a, std::vector<std::string> turns) {
    AiDrawState& d = stateOf(a);
    const bool first = d.round == 0;
    d.waiting = aiStart(a, "draw", std::move(turns));
    if (!d.waiting) return;
    ++d.round;
    AiWork& w = a.ui.room.work;
    const std::string host = serviceHost(w.asked.url);
    if (first) d.host = host;
    else if (w.confirm && host == d.host) FrameDesk::aiCommand(a, "ai:send");
}

void begin(App& a, const std::string& wish, std::vector<std::string> talk) {
    AiDrawState& d = stateOf(a);
    d.asked = wish;
    d.talk = std::move(talk);
    d.round = 0;
    d.tries.clear();
    d.placed.clear();
    d.now = {};
    send(a, d.talk);
}

std::string question(App& a) {
    AiDrawState& d = stateOf(a);
    const std::string style = aiWords(a, "draw", d.engineer ? "engineer" : "simple");
    return style.empty() ? "" : aiWords(a, "draw", "question", { { "WISH", d.wish }, { "STYLE", style }, { "PARTS", drawParts(standardLibrary(), kPartsLetters) } });
}

/// The round is over: the drawing is shown, or its faults go back.
void finish(App& a) {
    AiDrawState& d = stateOf(a);
    d.trial = {};
    a.redraw();
    AiDrawing& now = d.now;
    const bool good = now.runs && now.wrong.empty();
    // The best is shown: a change that fails leaves the circuit that was there, a correction does not make it worse.
    const bool change = d.talk.size() > 1;
    const bool better = !d.shown || (d.round == 1 && (now.runs || !change)) || (now.runs && !d.last.runs) || (now.runs == d.last.runs && now.wrong.size() <= d.last.wrong.size() && now.runs) || !d.last.runs;
    d.placed = better ? "" : "The last try was worse: " + (now.sorry.empty() ? now.wrong.empty() ? std::string("it does not run") : now.wrong.front() : now.sorry);
    if (better) {
        d.last = now;
        d.shown = true;
        d.preview = now.drawn ? drawPreview(now.sheet, a.ui) : nullptr;
    }
    if (good || !now.sorry.empty() || d.round >= kDrawRounds) return;
    std::string problems;
    for (const std::string& w : now.wrong) problems += "- " + w + "\n";
    if (!now.sure) problems += "(measured) The values are approximate: it had not settled, or it changes too fast for this DIV\n";
    for (const std::string& c : now.pins) problems += "(as wired, pin=node) " + c + "\n";
    for (const std::string& r : now.readings) problems += "(measured) " + r + "\n";
    d.tries.push_back(now.wrong.empty() ? "It did not run." : now.wrong.front());
    const std::string words = aiWords(a, "draw", "correction", { { "PROBLEMS", problems } });
    if (words.empty()) return;
    std::vector<std::string> turns = d.talk;
    turns.push_back(now.answer);
    turns.push_back(words);
    send(a, std::move(turns));
}

void answer(App& a, const std::string& text) {
    AiDrawState& d = stateOf(a);
    d.waiting = false;
    d.now = readDrawing(text, a.ed.library());
    if (!d.now.drawn) return finish(a);
    const auto tried = std::make_shared<DrawTried>();
    tried->sheet = d.now.sheet;
    d.tried = tried;
    const AiBack back = aiBack(a);
    d.trial = submit<AiTrial>(back.pool, [tried](const RunControl& c) { return tryDrawing(*tried, c.cancel); }, back.wake);
}

void tick(App& a) {
    AiDrawState& d = stateOf(a);
    const AiWork& w = a.ui.room.work;
    if (d.waiting && (w.feature != "draw" || (w.run == 0 && !w.confirm))) d.waiting = false, a.redraw();   // stopped, refused, or no answer
    if (!d.trial.done()) return;
    AiTrial t;
    if (d.trial.ok()) t = d.trial.result();
    else t.error = d.trial.error();
    d.now.sheet = std::move(d.tried->sheet);
    d.now.sure = d.tried->sure || !t.error.empty();
    if (d.tried->charged && d.now.sure) d.now.notes.push_back("Its capacitors start charged, so that it is settled at once");
    d.tried = nullptr;
    judgeDrawing(d.now, t);
    finish(a);
}

void command(App& a, const std::string& what) {
    AiDrawState& d = stateOf(a);
    const bool busy = d.waiting || d.trial.valid();
    if (what == "simple" || what == "engineer") {
        d.engineer = what == "engineer";
    } else if (what == "stop") {
        d.trial.cancel();
        d.trial = {};
        d.round = kDrawRounds;   // it does not go on by itself
        a.ui.room.work.error = "Stopped.";
    } else if (busy) {
        return;
    } else if (what == "go") {
        if (d.wish.empty()) return;
        if (const std::string q = question(a); !q.empty()) begin(a, d.wish, { q });
    } else if (what == "change") {
        if (d.change.empty() || !d.shown || d.last.answer.empty() || d.talk.empty()) return;
        const std::string words = aiWords(a, "draw", "change", { { "WISH", d.change } });
        const std::string wish = d.asked + "; " + d.change;
        const std::vector<std::string> talk{ d.talk.front(), d.last.answer, words };
        if (!words.empty()) begin(a, wish.size() > kMostWish ? d.change : wish, talk), d.change.clear();
    } else if (what == "open") {
        drawOpen(a);
    } else if (what == "add") {
        drawAdd(a);
    }
    a.redraw();
}

bool box(const App& a, const std::string& what, EditHelp& help, std::string& now) {
    const AiDrawState& d = a.ui.room.draw;
    if (what == "wish") {
        now = d.wish;
        help.title = "What should the circuit do?";
        help.hint = "In your own words, in any language. Voltages, frequencies and part names help, but are not needed.";
        help.examples = { { "a blinker with two transistors and an LED", "about once a second" },
                          { "a bridge rectifier for 12 V AC with a smoothing capacitor and a 100 ohm load", "a power supply" },
                          { "a microphone amplifier with an op-amp and a gain of 100", "audio" },
                          { "an NE555 that switches a relay every two seconds", "with a chip" },
                          { "a low-pass filter for 1 kHz with a sine to try it", "a filter" } };
    } else if (what == "change" && d.shown) {
        now = d.change;
        help.title = "What should be different?";
        help.hint = "The AI gets its circuit back with your words.";
        help.examples = { { "make it for 24 V", "another supply" }, { "twice as fast", "timing" }, { "use fewer parts", "simpler" }, { "add an LED that shows it is on", "more" }, { "with an op-amp instead", "another way" } };
    } else {
        return false;
    }
    return true;
}

void typed(App& a, const std::string& what, const std::string& text) {
    AiDrawState& d = stateOf(a);
    std::string t = text.substr(0, kMostWish);
    while (!t.empty() && (static_cast<unsigned char>(t.back()) >= 0x80 && text.size() > kMostWish)) t.pop_back();
    const size_t from = t.find_first_not_of(" \t\r\n");
    t = from == std::string::npos ? "" : t.substr(from, t.find_last_not_of(" \t\r\n") - from + 1);
    if (what == "wish") d.wish = t;
    if (what == "change") d.change = t;
}

void fresh(App& a) { ++stateOf(a).documents; }   // the wish and its circuit stay: opening it is a new document too

void wait(App& a) {
    AiDrawState& d = stateOf(a);
    while (d.trial.valid()) {
        d.trial.wait();
        tick(a);
    }
}

}  // namespace

AiFeature drawFeature() {
    AiFeature f{};
    f.key = "draw";
    f.title = "Draw a circuit";
    f.menu = "Draw a circuit from words\xE2\x80\xA6";
    f.says = "You describe a circuit, and it is drawn and tried out.";
    f.page = [](PageRows& p, const UiState& s, const Editor& e, const Engine&) { drawPage(p, s, e); };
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
