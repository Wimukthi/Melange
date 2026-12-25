// src/app/assist_card.cpp - assist.h: the assistant's card, its light bulb, and what resting on a part shows.  Pure: the
// state in, texts and rectangles out; drawing and clicking both use it.
#include <algorithm>
#include <cmath>

#include "assist.h"
#include "help_text.h"
#include "ui.h"

namespace ohm {

namespace {

constexpr float kWide = 340, kLine = 16, kPad = 12;
constexpr int kKnown = 3;                       ///< accepted so often, a tip is said briefly

HelpLevel level(const UiState& s) { return static_cast<HelpLevel>(std::clamp(static_cast<int>(s.prefs.helpLevel), 0, 2)); }

const Part* partOf(const Editor& e, const std::string& id) {
    for (const Part& p : e.doc().parts)
        if (p.comp.id == id) return &p;
    return nullptr;
}

Rc onScreen(const UiState& s, const Box& b) { return { s.sx(b.x0), s.sy(b.y0), s.sx(b.x1), s.sy(b.y1) }; }

class Sheet_ {
public:
    AssistGeom g;
    float y = kPad;
    void text(const std::string& t, int tone) {
        const size_t letters = static_cast<size_t>((kWide - 2 * kPad) / 5.6f);
        for (const std::string& l : wrapLines(t, letters)) g.lines.push_back({ l, y, tone }), y += kLine;
    }
    void gap(float h) { y += h; }
    void row(AssistRow r) {
        const float h = r.note.empty() ? 26.0f : 42.0f;
        g.rows.push_back({ { 6, y, kWide - 6, y + h }, std::move(r) });
        y += h + 3;
    }
    /// The card at this place, moved so that all of it is in the area.
    AssistGeom at(float x, float top, const Rc& area) {
        y += kPad - 4;
        x = std::clamp(x, area.x0 + 6, std::max(area.x0 + 6, area.x1 - kWide - 6));
        top = std::clamp(top, area.y0 + 6, std::max(area.y0 + 6, area.y1 - y - 6));
        g.card = { x, top, x + kWide, top + y };
        for (AssistGeom::Line& l : g.lines) l.y += top;
        for (auto& [r, row] : g.rows) r = { r.x0 + x, r.y0 + top, r.x1 + x, r.y1 + top };
        return std::move(g);
    }
};

/// Only where an AI is set up; the click opens its page, which asks before it sends anything.
void askRow(Sheet_& c, const UiState& s) {
    if (aiThere(s)) c.row({ AssistRow::Tone::Plain, "Ask the AI\xE2\x80\xA6", "", "hint:ask" });
}

void explain(Sheet_& c, const HintFound& f) {
    if (!f.why.empty()) c.text(f.why, 0);
    if (!f.formula.empty()) c.gap(3), c.text(f.formula, 4);
}

void markCard(Sheet_& c, const UiState& s, const AssistMark& m) {
    const AssistState& st = s.assist;
    c.g.title = m.title;
    c.gap(21);
    c.text(m.text, m.level == HintLevel::Mistake ? 2 : 3);
    c.gap(6);
    const HintFound* f = m.found < 0 ? nullptr : &st.found[static_cast<size_t>(m.found)];
    if (f != nullptr) {
        for (size_t k = 0; k < f->fixes.size(); ++k) {
            AssistRow r;
            r.label = f->fixes[k].title;
            r.cmd = "hint:fix|" + std::to_string(k);
            const AssistState::Trying* t = st.trying(m.id, k);
            if (t == nullptr || !t->job.done()) {
                r.note = "trying it out\xE2\x80\xA6";
            } else {
                r.note = t->trial->says;
                r.tone = t->trial->good ? AssistRow::Tone::Good : AssistRow::Tone::Bad;
                r.enabled = t->trial->error.empty();
            }
            c.row(r);
        }
        if (st.card.why) {
            c.gap(4);
            explain(c, *f);
            c.gap(4);
        } else if (!f->why.empty()) {
            c.row({ AssistRow::Tone::Plain, "Why?", "", "hint:why" });
        }
    } else if (m.id.rfind("check|", 0) == 0) {
        c.row({ AssistRow::Tone::Plain, "Show it in the Messages tab", "", "hint:messages" });
    }
    askRow(c, s);
    if (m.id.rfind("stress|", 0) == 0) c.text("Give it a stronger kind in the panel at the right, or let less current through it.", 0);
    c.row({ AssistRow::Tone::Plain, "Leave it as it is here", "", "hint:hide" });
    if (f != nullptr) c.row({ AssistRow::Tone::Plain, "Never show this tip", "", "hint:never" });
}

void aboutCard(Sheet_& c, const UiState& s, const std::string& part) {
    const HintFound* f = s.assist.aboutOf(part);
    c.g.title = f == nullptr ? part : f->rule->name;
    c.gap(21);
    if (f == nullptr) return c.text("Melange has no rule for this part yet.", 0), askRow(c, s);
    c.text(*f->aboutPart(part), 0);
    c.gap(5);
    explain(c, *f);
    c.gap(4);
    askRow(c, s);
}

void nextCard(Sheet_& c, const UiState& s) {
    const AssistCard& card = s.assist.card;
    c.g.title = "What comes next?";
    c.gap(21);
    for (size_t k = 0; k < card.next.size(); ++k) c.row({ AssistRow::Tone::Plain, card.next[k].found.fixes[card.next[k].fix].title, "", "hint:next|" + std::to_string(k) });
    c.row({ AssistRow::Tone::Plain, "Search all parts\xE2\x80\xA6", "", "hint:find" });
    askRow(c, s);
    const bool known = card.hot >= 0 && card.hot < static_cast<int>(card.next.size());
    if (known && (level(s) == HelpLevel::Learning || card.why) && !card.next[static_cast<size_t>(card.hot)].found.why.empty()) {
        const HintFound& f = card.next[static_cast<size_t>(card.hot)].found;
        c.gap(4);
        if (assistTimes(s, f.rule->key) >= kKnown && !card.why) c.text(f.formula.empty() ? f.why : f.formula, 1);   // it is known by now
        else explain(c, f);
    } else if (known && !card.next[static_cast<size_t>(card.hot)].found.why.empty()) {
        c.row({ AssistRow::Tone::Plain, "Why?", "", "hint:why" });
    }
    c.gap(3);
    c.text("Tab: take it   Up, Down: choose   Esc: none", 1);
}

}  // namespace

Rc assistBulb(const UiState& s, const Part& p) {
    const Rc b = onScreen(s, partBox(p));
    return { b.x1 + 1, b.y0 - 17, b.x1 + 19, b.y0 + 1 };
}

AssistGeom assistGeom(const UiState& s, const Editor& e) {
    const AssistCard& card = s.assist.card;
    if (!card.open()) return {};
    const Rc area = dockGeom(s).canvas;
    Sheet_ c;
    if (card.what == AssistCard::What::Next) {
        nextCard(c, s);
        // Beside the wire's end, away from where the next part goes.
        const float x = s.sx(card.end.at.x), y = s.sy(card.end.at.y);
        const bool across = card.end.way.y == 0;
        return c.at(across ? x + (card.end.way.x > 0 ? -kWide - 24 : 24) : x + 5 * static_cast<float>(s.zoom), across ? y + 24 : y - 30, area);
    }
    const Part* p = partOf(e, card.part);
    if (p == nullptr) return {};
    const AssistMark* m = s.assist.mark(card.mark);
    if (card.what == AssistCard::What::Mark && m == nullptr) return {};
    if (m != nullptr && card.what == AssistCard::What::Mark) markCard(c, s, *m);
    else aboutCard(c, s, card.part);
    const Rc b = onScreen(s, partBox(*p));
    const float right = b.x1 + 26;
    return c.at(right + kWide + 6 > area.x1 ? b.x0 - kWide - 14 : right, b.y0 - 10, area);
}

AssistGeom assistHover(const UiState& s, const Editor& e) {
    if (s.assist.card.open() || s.still < kTipDelay || s.mode != Mode::Select || s.editPart >= 0 || s.menu.open || s.finder.open || s.gallery.open || s.component.open || s.settings.open || s.aboutOpen ||
        s.sourceOpen || s.view.probing || !dockGeom(s).canvas.has(s.mouseX, s.mouseY))
        return {};
    const AssistMark* m = nullptr;
    const Part* p = nullptr;
    for (const AssistMark& k : s.assist.marks)
        if (const Part* q = partOf(e, k.part); q != nullptr && assistBulb(s, *q).has(s.mouseX, s.mouseY)) m = &k, p = q;
    if (p == nullptr) {
        const Hit h = e.hit(s.toGrid(s.mouseX, s.mouseY));
        if (h.type != Hit::Type::Part || h.index < 0 || h.index >= static_cast<int>(e.doc().parts.size())) return {};
        p = &e.doc().parts[static_cast<size_t>(h.index)];
        m = s.assist.markOf(p->comp.id);
    }
    const HintFound* f = level(s) == HelpLevel::Quiet ? nullptr : s.assist.aboutOf(p->comp.id);
    if (m == nullptr && f == nullptr) return {};
    Sheet_ c;
    c.g.title = m != nullptr ? m->title : f->rule->name;
    c.gap(21);
    if (m != nullptr) {
        c.text(m->text, m->level == HintLevel::Mistake ? 2 : 3);
        c.gap(4);
        c.text(m->found >= 0 && !s.assist.found[static_cast<size_t>(m->found)].fixes.empty() ? "Click the light bulb for a fix." : "Click the light bulb for more.", 1);
    } else {
        c.text(*f->aboutPart(p->comp.id), 0);
        if (level(s) == HelpLevel::Learning && !f->why.empty()) c.gap(5), c.text(f->why, 1);
        if (level(s) == HelpLevel::Learning && !f->formula.empty()) c.gap(3), c.text(f->formula, 4);
    }
    const Rc b = onScreen(s, partBox(*p));
    const Rc area = dockGeom(s).canvas;
    const float below = b.y1 + 22;
    return c.at((b.x0 + b.x1 - kWide) / 2, below + c.y + 20 > area.y1 ? b.y0 - c.y - 30 : below, area);
}

}  // namespace ohm
