// src/app/ai_draw_page.cpp - ai_draw.h: the page of "Draw a circuit": the wish, the rounds as they go, and the circuit
// that came of them with what Melange measured.
#include "ai_draw.h"

#include "page.h"
#include "ui.h"

#include <algorithm>

namespace ohm {

namespace {

void list(PageRows& p, const std::vector<std::string>& all, size_t most) {
    for (size_t k = 0; k < std::min(all.size(), most); ++k) p.said("- " + all[k]);
    if (all.size() > most) p.text("and " + std::to_string(all.size() - most) + " more");
}

void wishRows(PageRows& p, const AiDrawState& d, bool again) {
    p.box(again ? "Another circuit" : "What should it do?", d.wish.empty() ? "Click and describe it\xE2\x80\xA6" : d.wish, "ai:draw|wish", "Describe the circuit in your own words; the card has examples", true);
    p.choices("Build it", { { "Simple", "ai:draw|simple", !d.engineer, true, "Few parts, easy to follow" }, { "As an engineer would", "ai:draw|engineer", d.engineer, true, "Real parts, protection, decoupling: how it would be built" } });
    p.act("Draw it", d.wish.empty() ? "describe it first" : "the AI draws, Melange tries it out", "ai:draw|go", !d.wish.empty());
}

void resultRows(PageRows& p, const AiDrawState& d, const Editor& e) {
    const AiDrawing& r = d.last;
    if (!r.sorry.empty()) {
        p.heading("The AI cannot draw this");
        p.said(r.sorry);
        return;
    }
    p.heading(!r.title.empty() ? r.title : r.drawn ? "The circuit" : "It did not work out");
    drawPreviewRow(p, d.preview);
    if (!r.drawn) {
        p.text("No circuit could be made of the answer. Say it in other words, or ask for something smaller.");
        list(p, r.wrong, 4);
        return;
    }
    if (!r.about.empty()) p.said(r.about);
    p.text(std::to_string(r.parts) + (r.parts == 1 ? " part. " : " parts. ") + (!r.runs ? "It does not run yet." : r.wrong.empty() ? r.sure ? "It runs, and does what was expected." : "It runs." : "It runs, but look at this:"));
    list(p, r.wrong, 4);
    if (!r.sure) p.text("The values below are approximate: it had not settled yet, or it is very fast for this time base.");
    if (!r.readings.empty()) {
        p.heading("Measured by Melange");
        list(p, r.readings, 6);
    }
    p.act("Open it as a new circuit", "asks first if yours is not saved", "ai:draw|open");
    if (!e.doc().parts.empty())
        p.act("Add it to this drawing", e.prefix().empty() ? "beside yours; undo takes it away" : "go to the main drawing first", "ai:draw|add", e.prefix().empty());
    if (!d.placed.empty()) p.text(d.placed);
    p.box("Change it", d.change.empty() ? "What should be different?" : d.change, "ai:draw|change", "Say what should be different: 24 V, faster, fewer parts", true);
    p.act("Draw it changed", d.change.empty() ? "say what to change first" : "the AI gets its circuit back", "ai:draw|change", !d.change.empty());
    if (!r.notes.empty()) {
        p.heading("Guessed, or left out");
        list(p, r.notes, 8);
    }
}

}  // namespace

void drawPage(PageRows& p, const UiState& s, const Editor& e) {
    const AiDrawState& d = s.room.draw;
    const AiWork& w = s.room.work;
    const std::string of = " of at most " + std::to_string(kDrawRounds);
    if (d.trial.valid()) {
        p.said(d.asked, true);
        p.heading("Melange tries it out");
        p.text("Question " + std::to_string(d.round) + of + " is answered. The circuit runs now, unseen, to measure it.");
        p.act("Stop", "keeps what there is", "ai:draw|stop");
        return;
    }
    if (d.waiting) {
        p.said(d.asked, true);
        if (w.confirm) {
            p.text("If the first drawing does not run, Melange sends it back with the reasons by itself: up to " + std::to_string(kDrawRounds) + " questions in all, each about as dear. Only your words and a list of Melange's parts are sent, not the drawing on your sheet.");
        } else {
            p.text("Question " + std::to_string(d.round) + of + ".");
            if (!d.tries.empty()) p.text("It is being corrected. What was wrong:"), list(p, { d.tries.back() }, 1);
        }
    } else if (!d.shown) {
        p.text("Describe a circuit in your own words. The AI draws it, Melange tries it out, and you see it before it is opened.");
        wishRows(p, d, false);
    }
    (void)aiStatus(p, s, "draw");
    if (d.waiting || !d.shown) return;
    resultRows(p, d, e);
    wishRows(p, d, true);
}

}  // namespace ohm
