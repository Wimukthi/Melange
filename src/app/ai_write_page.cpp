// src/app/ai_write_page.cpp - ai_write.h: the page "Write it for me" in the right panel, and what its boxes explain.
#include "ai_write.h"

#include "app.h"
#include "page.h"
#include "scope_math.h"

#include <algorithm>

namespace ohm {

namespace {

using Kind = AiWriteKind;

struct KindWords { const char *chip, *tip, *none, *what, *used; };
const KindWords& wordsOf(Kind k) {
    static const KindWords all[] = {
        { "Formula", "A new trace on the scope, worked out from the others", "The scope has no trace yet. Put a probe on a wire first: Probe in the toolbar.", "The formula", "It is on the scope as a new trace." },
        { "Program", "The C program of a microcontroller", "There is no microcontroller on this sheet. Place one first: Arduino Uno in the parts at the left, or More micros beside it.", "The program", "It is in the chip, and the circuit runs with it. Double-click the chip to read and change it." },
        { "Expression", "What a behavioural source B gives", "There is no source B on this sheet. Place one first: Ctrl+F and type B.", "The expression", "It is in the part, and the circuit runs with it." },
        { "Waveform", "The corners (PWL) of what a source V or I gives", "There is no voltage or current source on this sheet. Place one first, from the parts at the left.", "The waveform", "It is in the source, and the circuit runs with it." } };
    return all[static_cast<int>(k)];
}

/// The text in rows of letters of one width; what is too long goes on in the next, a little further in.
void code(PageRows& p, const std::string& text) {
    const size_t room = static_cast<size_t>(std::max(12.0f, (p.x1 - p.x0 - 10) / 6.1f));
    int rows = 0;
    for (size_t at = 0; at < text.size() && rows < 200;) {
        const size_t end = std::min(text.find('\n', at), text.size());
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t in = std::min(line.find_first_not_of(' '), room / 2);
        do {
            size_t n = line.size();
            if (n > room) {
                n = room;
                while (n > room / 2 && line[n] != ' ' && line[n - 1] != ',') --n;
                if (n <= room / 2) n = room;
                while (n > 1 && (static_cast<unsigned char>(line[n]) & 0xC0) == 0x80) --n;
            }
            p.add(PageItem::Kind::Code, line.substr(0, n), { p.x0, p.y, p.x1, p.y + 16 });
            p.y += 16;
            ++rows;
            line.erase(0, std::min(line.find_first_not_of(' ', n), line.size()));
            if (!line.empty()) line.insert(0, std::string((in == std::string::npos ? 0 : in) + 2, ' '));
        } while (!line.empty() && rows < 200);
    }
    p.y += 6;
}

/// As much of a sentence as its box holds.
std::string beginning(const PageRows& p, const std::string& s) {
    size_t n = static_cast<size_t>(std::max(12.0f, (p.x1 - p.x0 - 24) / 6.4f));
    if (s.size() <= n) return s;
    while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;
    return s.substr(0, n) + "\xE2\x80\xA6";
}

}  // namespace

std::string aiWriteFor(const AiWriteState& w, const Editor& e) {
    if (w.kind == Kind::Formula || !w.part.empty()) return w.kind == Kind::Formula ? "" : w.part;
    const std::vector<std::string> ids = aiWriteParts(e, w.kind);
    return ids.empty() ? "" : ids.front();
}

void aiWritePage(PageRows& p, const UiState& s, const Editor& e, const Engine&) {
    const AiWriteState& w = s.room.write;
    const AiWork& q = s.room.work;
    const bool mine = q.feature == "write" && (q.run != 0 || q.confirm);
    const std::string part = aiWriteFor(w, e);
    if (w.trying || mine) {   // nothing to choose now
        p.said(w.wish, true);
        if (!w.change.empty()) p.said(w.change, true);
        if (w.trying) {
            p.heading("Melange tries it");
            p.text("on a copy of the circuit, for a few seconds.");
            p.act("Stop", "ends the trial", "ai:write|stop");
            return;
        }
        if (q.confirm) p.text("If what comes back does not work, Melange tells the AI why by itself: up to " + std::to_string(kWriteQuestions) + " questions for this wish.");
        else p.text("Question " + std::to_string(w.asked) + " of at most " + std::to_string(kWriteQuestions) + (w.asked < 2 || w.problem.empty() ? "." : ". The last try did not work: " + w.problem));
        (void)aiStatus(p, s, "write");
        return;
    }
    p.text("Say in words what you want. The AI writes it, and Melange tries it out before you use it.");
    std::vector<PageChoice> kinds;
    for (int k = 0; k < 4; ++k) {
        const KindWords& n = wordsOf(static_cast<Kind>(k));
        const bool on = static_cast<int>(w.kind) == k;
        kinds.push_back({ n.chip, on ? "" : "ai:write|kind|" + std::to_string(k), on, true, n.tip });
    }
    p.choices("What to write", kinds);
    const KindWords& n = wordsOf(w.kind);
    std::vector<std::string> ids = aiWriteParts(e, w.kind);
    if (!part.empty() && std::find(ids.begin(), ids.end(), part) == ids.end()) ids.insert(ids.begin(), part);
    if (w.kind == Kind::Formula ? e.probeIds().empty() : ids.empty()) return p.text(n.none);
    if (ids.size() > 1) {
        std::vector<PageChoice> c;
        for (size_t k = 0; k < ids.size() && k < 24; ++k) c.push_back({ ids[k], ids[k] == part ? "" : "ai:write|part|" + ids[k], ids[k] == part, true, "Write it for this part" });
        p.choices("For which part", c);
    } else if (!ids.empty()) {
        p.text("For " + part + ".");
    }
    p.box("What it should do", w.wish.empty() ? "Click here and say it" : beginning(p, w.wish), "ai:write|wish", "Click, then type: examples to pick from appear beside it", true);
    p.act(w.text.empty() ? "Write it" : "Write it anew", "asks the AI, up to " + std::to_string(kWriteQuestions) + " times", "ai:write|go", !w.wish.empty());
    if (aiStatus(p, s, "write")) return;
    if (!w.cannot.empty()) {
        p.heading("The AI says it cannot be done so");
        p.said(w.cannot);
        p.said(w.says);
    }
    if (w.text.empty()) return;
    p.heading(n.what + (part.empty() ? std::string() : " for " + part));
    code(p, w.text);
    p.said(w.says);
    if (!w.ready) {
        p.heading("It does not work yet");
        p.text(w.problem);
        p.text(w.asked >= kWriteQuestions ? "The AI was told and could not mend it. Say it in other words, or in smaller steps." : "Say what to change, or write it anew.");
    } else {
        p.heading("What Melange measured");
        for (const std::string& t : w.numbers) p.text(t);
        if (w.used) p.text(n.used);
        else p.act("Use it", w.kind == Kind::Formula ? "a new trace on the scope" : "into " + part + "; Ctrl+Z takes it back", "ai:write|use");
    }
    p.act("Copy it", "the text, to paste elsewhere", "ai:write|copy");
    p.box("Not quite right?", w.change.empty() ? "Click here to say what to change" : beginning(p, w.change), "ai:write|change", "Click, then type what should be different", true);
    p.act("Change it", "asks the AI with your words", "ai:write|again", !w.change.empty());
}

bool aiWriteBox(const App& a, const std::string& what, EditHelp& h, std::string& now) {
    const AiWriteState& w = a.ui.room.write;
    if (what == "change") {
        now = w.change;
        h.title = "What should be different";
        h.hint = "In your own words. The AI gets what it wrote and what Melange measured.";
        h.examples = { { "twice as fast", "" }, { "the other way round", "" }, { "only half as large", "" }, { "simpler, please", "" } };
        return true;
    }
    if (what != "wish") return false;
    now = w.wish;
    h.title = "What it should do";
    h.hint = "In your own words, with the numbers that matter: volts, times, how often.";
    const std::vector<std::string> ids = traceIds(a.ui, a.ed.probeIds());
    const std::string p = ids.empty() ? "P1" : ids[0], q = ids.size() > 1 ? ids[1] : p;
    if (w.kind == Kind::Formula && p != q) h.examples = { { "the difference of " + p + " and " + q, "The voltage between two points" }, { "how much larger " + q + " is than " + p + " in dB", "The gain" }, { "the power in R1", "From its resistance, or its current" }, { p + " without its negative half", "" } };
    else if (w.kind == Kind::Formula) h.examples = { { "the power " + p + " makes in 8 ohm", "" }, { p + " without its sign", "" }, { p + " in dB against 1 V", "" }, { "1 while " + p + " is above 2 V, else 0", "" } };
    else if (w.kind == Kind::Program) h.examples = { { "blink the LED twice a second while the button is pressed", "" }, { "the knob sets how bright the LED is", "PWM" }, { "count the presses and send the number by Serial", "" }, { "switch the motor on 2 s after the button is pressed, and off at once", "A delay" } };
    else if (w.kind == Kind::Expression) h.examples = { { "a rectified 50 Hz sine of 10 V that fades within 100 ms", "" }, { "5 V when the net in is above 2 V, else 0", "A comparator" }, { "a sawtooth from 0 to 3 V, 1000 times a second", "" }, { "twice the input, but never above 12 V", "An amplifier" } };
    else h.examples = { { "ramp to 5 V in 2 ms, hold 3 ms, then drop to 0", "" }, { "three pulses of 1 ms and 5 V, 2 ms apart", "" }, { "a staircase of 1 V steps, one each ms, up to 5 V", "" }, { "up and down between 0 and 3 V in 4 ms, again and again", "It repeats" } };
    return true;
}

}  // namespace ohm
