// src/app/ai_fix_page.cpp - the page of "Fix a problem" (ai_fix.h) in the right panel: what is wrong, what the AI says of
// it, the repair and what Melange saw when it tried it.
#include "ai_fix.h"

#include <algorithm>

#include "app_internal.h"
#include "page.h"

namespace ohm {

namespace {

constexpr size_t kMostChips = 6;                ///< problems to choose from
constexpr size_t kMostRows = 6;                 ///< lines of one kind below a heading

/// A text cut to so many letters, not within one.
std::string cutTo(const std::string& s, size_t most) {
    size_t n = 0, k = 0;
    for (; k < s.size(); ++k)
        if ((static_cast<unsigned char>(s[k]) & 0xC0) != 0x80 && ++n > most) return s.substr(0, k) + "\xE2\x80\xA6";
    return s;
}

void form(PageRows& p, const AiFixState& f) {
    const bool none = f.now.empty();
    const bool other = none || f.chosen == "other";
    if (none) {
        p.text("Melange itself sees nothing wrong with this circuit. Say what does not work as you want it.");
    } else {
        p.text("What should be put right? Pick it, then press the button below.");
        std::vector<PageChoice> c;
        if (f.now.size() > 1) c.push_back({ "All of these", "ai:fix|pick|", f.chosen.empty(), true, "Asks about everything that Melange sees" });
        const size_t room = static_cast<size_t>(std::max(12.0f, (p.x1 - p.x0 - 18) / 6.3f)) - 1;
        const FixProblem* one = f.now.size() == 1 && !other ? &f.now[0] : nullptr;
        for (size_t k = 0; k < f.now.size() && k < kMostChips; ++k) {
            const FixProblem& q = f.now[k];
            if (q.key == f.chosen) one = &q;
            c.push_back({ cutTo(q.text, room), "ai:fix|pick|" + q.key, &q == one, true, q.text });
        }
        c.push_back({ "Something else is wrong", "ai:fix|pick|other", other, true, "You say in your own words what does not work" });
        p.choices("", c);
        if (one != nullptr) p.text(one->text);
        if (f.now.size() > kMostChips) p.text("And " + std::to_string(f.now.size() - kMostChips) + " more: the tab Messages has them all.");
    }
    if (other) {
        p.box("What is wrong", f.typed.empty() ? "Click here and say it" : f.typed, "ai:fix|say", "In your own words, in any language: what happens, and what should happen", true);
        if (f.typed.size() > 34) p.said(f.typed, true);
    }
    p.act("Find out why", "asks the AI, two questions at most", "ai:fix|ask", !other || !f.typed.empty());
    p.text("The AI proposes a repair and Melange tries it on a copy. If that does not work, Melange asks the AI once more by itself. Your drawing changes only when you say so.");
}

void rows(PageRows& p, const char* what, const std::vector<FixProblem>& list) {
    for (size_t k = 0; k < list.size() && k < kMostRows; ++k) p.text(what + list[k].text);
    if (list.size() > kMostRows) p.text("\xE2\x80\xA6 and " + std::to_string(list.size() - kMostRows) + " more");
}

void trial(PageRows& p, const FixTrial& t) {
    p.heading("The repair");
    for (const FixLine& l : t.made.lines)
        if (l.error.empty()) p.said("\xE2\x80\xA2 " + l.says);
    for (const FixLine& l : t.made.lines)
        if (!l.error.empty()) p.text("Left out: " + cutTo(l.text, 60) + " (" + l.error + ")");
    p.heading("Melange tried it");
    if (!t.made.any) {
        p.text("Nothing of it can be done in this circuit, so there is nothing to try.");
        return;
    }
    if (t.cured && !t.gone.empty()) p.said("It works: the problem is gone.");
    else if (t.cured && !t.wanted.empty()) p.said("The problem does not come up with the repair, but in this short trial it did not come up before either. Compare the readings.");
    else if (t.cured) p.said("The repaired circuit runs without a problem. Are the readings below what you want?");
    else if (!t.now.runs) p.said("It does not work: the circuit still cannot run.");
    else if (!t.changed) p.said("It changes nothing that the probes show.");
    else p.said(t.gone.empty() ? "It does not solve the problem." : "It helps, but not everything is right yet.");
    rows(p, "Gone: ", t.gone);
    rows(p, "Still there: ", t.still);
    rows(p, "New: ", t.fresh);
    if (!t.was.runs) p.text("Before: it could not run.");
    for (size_t k = 0; k < t.was.readings.size() && k < kMostRows; ++k) p.text("Before: " + aiReadingText(t.was.readings[k]));
    for (size_t k = 0; k < t.now.readings.size() && k < kMostRows; ++k) p.text("After: " + aiReadingText(t.now.readings[k]));
    if (t.now.runs && t.now.readings.empty()) p.text("There is no probe, so there are no readings to compare.");
}

void result(PageRows& p, const AiFixState& f, const AiFixAnswer& a) {
    p.said(f.about, true);
    p.heading("What the AI says");
    p.said(a.prose.empty() ? "It gives no reason." : a.prose);
    const bool repair = a.trial != nullptr && a.trial->made.any && a.trial->error.empty();
    if (a.trial == nullptr) p.heading("No repair"), p.text("The AI proposes none, so there is nothing to change.");
    else if (!a.trial->error.empty()) p.heading("No repair"), p.text("Melange could not try it: " + a.trial->error);
    else trial(p, *a.trial);
    if (f.answers.size() > 1) p.text("The first idea was not enough, so the AI was asked twice. This is the better of its two answers.");
    if (repair && f.fits == AiFixState::Fits::Made) {
        p.heading("The repair is made");
        p.text("Undo (Ctrl+Z) takes it back in one step.");
        p.act("Show me what changed", "selects the parts", "ai:fix|where");
    } else if (f.fits != AiFixState::Fits::Yes) {
        p.heading("The circuit has changed");
        p.text("You have changed it since the question, so this answer may no longer fit. Ask again.");
    } else {
        if (repair && a.trial->cured) p.act("Make this repair", "Undo takes it back", "ai:fix|make");
        else if (repair && a.trial->score() < 300) p.act("Make it anyway", "Undo takes it back", "ai:fix|make");
        if (repair) p.act("Show me where", "selects the parts it is about", "ai:fix|where");
        p.act("Not this one, think again", "asks anew", "ai:fix|again");
    }
    p.act("Another problem", "back to the start", "ai:fix|new");
}

}  // namespace

void fixPage(PageRows& p, const UiState& s, const Editor& e, const Engine&) {
    const AiFixState& f = s.room.fix;
    const AiWork& w = s.room.work;
    const bool mine = w.feature == "fix";
    if (f.job.valid()) {
        p.said(f.about, true);
        p.heading("Melange tries the repair");
        p.text("It runs your circuit and a repaired copy of it, and compares them. This takes a few seconds.");
        return;
    }
    if (mine && w.confirm) p.said(f.about, true), p.text("One question, and a second one only if the first repair does not work when Melange tries it.");
    if (mine && w.run != 0) {
        p.said(f.about, true);
        if (f.round > 1) p.text("The first repair did not work when Melange tried it, so the AI is asked once more.");
    }
    if (aiStatus(p, s, "fix")) return;
    if (const AiFixAnswer* a = f.shown(); a != nullptr) return result(p, f, *a);
    const bool parts = std::any_of(e.doc().parts.begin(), e.doc().parts.end(), [](const Part& q) { return q.type == Part::Type::Component; });
    if (!parts) return p.text("The drawing is empty: there is nothing to put right yet.");
    form(p, f);
}

}  // namespace ohm
