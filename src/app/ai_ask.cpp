// src/app/ai_ask.cpp - the menu AI's "Ask about this circuit" (ai_ask.h): the page with the talk, its questions and
// buttons.  The newest answer stands at the top, right below the box, so that nobody has to look for it.
#include "ai_ask.h"

#include "app_internal.h"
#include "page.h"

#include <algorithm>
#include <cctype>

namespace ohm {

namespace {

constexpr size_t kQuestionLetters = 2000, kAnswerLetters = 12000, kKept = 30;
constexpr size_t kEarlierShown = 10000;         ///< letters of the talk below the newest answer
constexpr int kStill = 30;                      ///< frames without a change before a trial starts

/// Questions asked with one click.
struct Ready { const char* question; const char* note; };
constexpr Ready kReady[] = { { "How does it work?", "in a few sentences" }, { "What should I try?", "a change worth seeing" }, { "What limits it?", "and what to do about it" } };

std::string shortened(const std::string& s, size_t most) {
    if (s.size() <= most) return s;
    size_t end = most;
    while (end > 0 && (static_cast<unsigned char>(s[end]) & 0xC0) == 0x80) --end;
    return s.substr(0, end) + "\xE2\x80\xA6";
}

/// "How does it work?" in one of its forms: its answer can become the circuit's description.
bool asksHow(const std::string& question) {
    std::string s;
    for (const char c : question)
        if (std::isalpha(static_cast<unsigned char>(c))) s += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s == "howdoesitwork" || s == "howdoesthiswork" || s == "howdoesthiscircuitwork" || s == "howdoesthecircuitwork";
}

std::string aboutOpened(const std::vector<std::string>& ids) {
    if (ids.size() > 3) return "What do these " + std::to_string(ids.size()) + " parts do?";
    return std::string(ids.size() == 1 ? "What does " : "What do ") + askList(ids) + " do?";
}

bool usable(const AiChange& c) { return c.error.empty(); }

/// The last answer's changes with the document as it is, each setting once: the last word on it counts.
Schematic changed(const Editor& e, std::vector<AiChange>& c) {
    Schematic s = aiChanged(e, c);
    const size_t all = c.size();
    for (size_t k = 0; k < c.size();) {
        const bool again = usable(c[k]) && std::any_of(c.begin() + static_cast<long long>(k) + 1, c.end(), [&](const AiChange& q) { return usable(q) && q.part == c[k].part && q.field == c[k].field; });
        if (again) c.erase(c.begin() + static_cast<long long>(k));
        else ++k;
    }
    return c.size() == all ? s : aiChanged(e, c);
}

void dropTrial(AiAskState& st) {
    st.before.cancel();
    st.after.cancel();
    st.before = {};
    st.after = {};
    st.trialIn = 0;
    st.trial.clear();
    st.fails = false;
}

void startTrial(App& a) {
    AiAskState& st = a.ui.room.ask;
    st.trialIn = 0;
    std::vector<AiChange> c = st.changes;
    Schematic s = changed(a.ed, c);
    st.before = aiTryLater(a, a.ed.whole());
    st.after = aiTryLater(a, std::move(s));
}

/// The changes against the document as it is now; a trial of them soon, or at once.
void refresh(App& a, bool atOnce) {
    AiAskState& st = a.ui.room.ask;
    st.structure = a.ed.structureRevision();
    st.value = a.ed.valueRevision();
    dropTrial(st);
    st.changes.clear();
    st.usable = st.there = false;
    if (st.rounds.empty()) return;
    st.changes = aiChanges(st.rounds.back().answer);
    if (st.changes.empty()) return;
    (void)changed(a.ed, st.changes);
    st.usable = std::any_of(st.changes.begin(), st.changes.end(), usable);
    st.there = st.usable && std::all_of(st.changes.begin(), st.changes.end(), [](const AiChange& c) { return !usable(c) || c.was == c.value; });
    a.redraw();
    if (!st.usable || st.there) return;
    if (atOnce) startTrial(a);
    else st.trialIn = kStill;
}

void takeTrial(App& a) {
    AiAskState& st = a.ui.room.ask;
    if (!st.after.done() || !st.before.done()) return;
    if (st.after.ok()) {
        const AiTrial& after = st.after.result();
        st.trial = askTrial(st.before.ok() ? st.before.result() : AiTrial{}, after);
        st.fails = !after.error.empty();
    } else {
        st.trial = { "Melange could not try them: " + st.after.error() };
    }
    st.before = {};
    st.after = {};
    a.redraw();
}

void ask(App& a, const std::string& text, const std::string& selected) {
    AiAskState& st = a.ui.room.ask;
    std::string q = askClean(text, text.size() + 1);
    std::replace(q.begin(), q.end(), '\n', ' ');
    if (q.empty()) return;
    st.typed = q;
    if (q.size() > kQuestionLetters) return FrameDesk::tell(a, "That is too long: at most " + std::to_string(kQuestionLetters) + " letters");
    if (a.ed.whole().parts.empty()) return FrameDesk::tell(a, "The sheet is empty: there is nothing to ask about yet");
    st.next = {};
    st.next.question = q;
    st.next.selected = selected;
    askCircuit(a, st.next.circuit, st.next.now);
    std::vector<std::string> turns = askTurns(a, st.rounds, st.next);
    st.waiting = !turns.empty();
    if (turns.empty()) return;
    st.opened.clear();
    a.ui.pageScroll = 0;
    (void)aiStart(a, "ask", std::move(turns));   // false: the page offers to ask it again
}

void answer(App& a, const std::string& text) {
    AiAskState& st = a.ui.room.ask;
    if (!st.waiting) return;
    AiAskRound r = std::move(st.next);
    r.answer = askClean(text, kAnswerLetters);
    if (r.answer.empty()) {
        st.next = std::move(r);
        a.ui.room.work.error = "The AI's answer cannot be read. Try once more.";
        return;
    }
    r.shown = askBroken(aiProse(r.answer));
    r.parts = askParts(a.ed, r.answer);
    std::string circuit, now;
    askCircuit(a, circuit, now);
    r.moved = circuit != r.circuit;
    st.next = {};
    st.waiting = false;
    st.typed.clear();
    st.rounds.push_back(std::move(r));
    if (st.rounds.size() > kKept) st.rounds.erase(st.rounds.begin());
    if (st.rounds.size() > kAskRounds) {   // never sent again
        AiAskRound& old = st.rounds[st.rounds.size() - kAskRounds - 1];
        old.circuit.clear();
        old.now.clear();
    }
    st.tried = false;
    if (a.ui.topic == "ai:ask") a.ui.pageScroll = 0;
    refresh(a, true);
}

void opened(App& a) {
    AiAskState& st = a.ui.room.ask;
    st.opened.clear();
    for (const int k : a.ed.selectedParts()) {
        const Part& p = a.ed.doc().parts[static_cast<size_t>(k)];
        if ((p.type == Part::Type::Component || p.type == Part::Type::Probe) && st.opened.size() < 40) st.opened.push_back(a.ed.prefix() + p.comp.id);
    }
    a.ui.pageScroll = 0;
}

void command(App& a, const std::string& what) {
    AiAskState& st = a.ui.room.ask;
    if (what.rfind("ready|", 0) == 0) {
        for (const Ready& r : kReady)
            if (what.substr(6) == r.question) ask(a, r.question, "");
    } else if (what == "opened") {
        const std::vector<std::string> ids = st.opened;
        if (!ids.empty()) ask(a, aboutOpened(ids), askList(ids));
    } else if (what == "typed") {
        ask(a, std::string(st.typed), askList(st.opened));
    } else if (what == "again") {
        if (st.waiting) ask(a, std::string(st.next.question), std::string(st.next.selected));
    } else if (what.rfind("part|", 0) == 0) {
        FrameDesk::aiShowPart(a, what.substr(5));
    } else if (what == "try") {
        refresh(a, false);   // the drawing may have changed since the page was drawn
        if (!st.usable || st.there) return;
        std::vector<AiChange> c = st.changes;
        Schematic s = changed(a.ed, c);
        aiAdopt(a, std::move(s), "The new values are in. Ctrl+Z takes them back");
        st.tried = true;
        refresh(a, false);
    } else if (what == "keep") {
        if (st.rounds.empty()) return;
        Schematic s = a.ed.whole();
        const std::string d = askDescription(st.rounds.back().answer);
        if (d.empty() || d == s.description) return;
        s.description = d;
        aiAdopt(a, std::move(s), "This is the circuit's description now. Ctrl+Z takes it back");
        refresh(a, false);
    } else if (what == "copy") {
        if (!st.rounds.empty()) FrameDesk::aiCopy(a, askCopy(st.rounds, a.ed.whole().title));
    } else if (what == "new") {
        AiWork& w = a.ui.room.work;
        if (w.feature == "ask" && (w.run != 0 || w.confirm)) return;   // its answer belongs to this talk
        dropTrial(st);
        st = {};
        if (w.feature == "ask") w.error.clear(), w.paid.clear();
        a.ui.pageScroll = 0;
        refresh(a, false);
    }
}

bool box(const App& a, const std::string& what, EditHelp& h, std::string& now) {
    if (what != "question") return false;
    std::string part = "R1";
    for (const Part& p : a.ed.doc().parts)
        if (p.type == Part::Type::Component && p.comp.type != "V" && p.comp.type != "I") {
            part = a.ed.prefix() + p.comp.id;
            break;
        }
    h.title = "Your question about this circuit";
    h.hint = "In your own words and your own language. The AI knows the parts, their values and what the probes show.";
    h.examples = { { "How does this circuit work?", "" }, { "What does " + part + " do?", "" }, { "Why is the output clipped?", "" }, { "What should I change for more output?", "" } };
    now = a.ui.room.ask.typed;
    return true;
}

void typed(App& a, const std::string& what, const std::string& text) {
    if (what != "question") return;
    if (text.find_first_not_of(" \t\r\n") == std::string::npos) {
        a.ui.room.ask.typed.clear();
        return;
    }
    if (a.ui.edit.entered) return ask(a, text, askList(a.ui.room.ask.opened));
    a.ui.room.ask.typed = shortened(askClean(text, text.size() + 1), kQuestionLetters);   // half a question is not sent
}

void tick(App& a) {
    AiAskState& st = a.ui.room.ask;
    AiWork& w = a.ui.room.work;
    if (a.ed.structureRevision() != st.structure || a.ed.valueRevision() != st.value) {
        if (st.waiting && w.feature == "ask" && w.confirm) {   // what waits for the yes is about the circuit as it is
            askCircuit(a, st.next.circuit, st.next.now);
            if (std::vector<std::string> turns = askTurns(a, st.rounds, st.next); !turns.empty()) w.turns = std::move(turns);
        }
        refresh(a, false);
    }
    if (st.trialIn > 0 && --st.trialIn == 0) startTrial(a);
    takeTrial(a);
}

void wait(App& a) {
    AiAskState& st = a.ui.room.ask;
    if (st.trialIn > 0) startTrial(a);
    st.before.wait();
    st.after.wait();
    takeTrial(a);
}

void fresh(App& a) {
    dropTrial(a.ui.room.ask);
    a.ui.room.ask = {};
}

// The page.

void changesOnPage(PageRows& p, const AiAskState& st) {
    if (st.changes.empty()) return;
    p.heading(st.there ? (st.tried ? "These values are in" : "The circuit has these values") : "Values to try");
    for (const AiChange& c : st.changes) {
        const std::string name = c.part + " " + c.label, to = shortened(c.value, 60);
        if (!usable(c)) p.text(askBroken("Not possible: " + shortened(c.part + " " + c.field, 60) + " = " + to + ": " + c.error));
        else if (st.there || c.was == c.value) p.said(askBroken(name + ": " + to));
        else p.said(askBroken(name + ": " + shortened(c.was, 60) + " \xE2\x86\x92 " + to));
    }
    if (st.there) {
        if (st.tried) p.text("Ctrl+Z (Edit, Undo) takes them back.");
        return;
    }
    if (!st.usable) return;
    if (st.trial.empty()) p.text("Melange is trying them out\xE2\x80\xA6");
    for (const std::string& line : st.trial) p.text(askBroken(line));
    p.act("Try these values", "Ctrl+Z takes them back", "ai:ask|try", !st.fails);
}

void newest(PageRows& p, const AiAskState& st, const Editor& e, const UiState& s) {
    const AiAskRound& r = st.rounds.back();
    p.said(askBroken(r.question), true);
    if (r.shown.empty()) p.text("It answers with values only:");
    else p.said(r.shown);
    if (r.moved) p.text("You changed the circuit while it was answering: this is about how it was before.");
    std::vector<PageChoice> chips;
    for (const std::string& id : r.parts) {
        std::vector<std::string> ids(1);
        for (const char c : id) {
            if (c == '.') ids.emplace_back();
            else ids.back() += c;
        }
        if (e.locate(ids)) chips.push_back({ id, "ai:ask|part|" + id, false, true, "Show " + id + " on the drawing" });
    }
    if (!chips.empty()) p.choices("Show on the drawing", chips);
    changesOnPage(p, st);
    if (s.room.work.error.empty() && s.room.work.run == 0) (void)aiStatus(p, s, "ask");   // what it cost
    p.y += 4;
    if (asksHow(r.question)) {
        const std::string d = askDescription(r.answer), &was = e.doc().description;
        if (!d.empty() && d == was) p.text("This is the circuit's description now. Ctrl+Z takes it back.");
        else if (!d.empty()) p.act("Keep it as the description", was.empty() ? "saved with the circuit" : "in place of the one it has", "ai:ask|keep");
    }
}

void page(PageRows& p, const UiState& s, const Editor& e, const Engine&) {
    const AiAskState& st = s.room.ask;
    const AiWork& w = s.room.work;
    const bool mine = w.feature == "ask", going = st.waiting && mine && (w.confirm || w.run != 0);
    if (going) {
        p.said(askBroken(st.next.question), true);
        (void)aiStatus(p, s, "ask");
    } else if (e.doc().parts.empty() && e.prefix().empty()) {
        p.text("The sheet is empty. Draw a circuit or open an example, then ask about it here.");
    } else if (w.run != 0 || (mine && w.confirm)) {
        (void)aiStatus(p, s, "ask");   // another one's
    } else {
        if (st.rounds.empty()) p.text("Ask in your own words. The AI reads the circuit and what the probes show.");
        p.box(st.rounds.empty() ? "Your question" : "Your next question", st.typed.empty() ? "Click to write" : shortened(st.typed, 28), "ai:ask|question", "Click to write a question; Enter asks it", true);
        if (!st.typed.empty() && !st.waiting) p.act("Ask it", "sends the question in the box", "ai:ask|typed");
        if (mine && !w.error.empty()) (void)aiStatus(p, s, "ask");
        if (st.waiting) {
            if (!mine || w.error.empty()) p.text("It was not sent.");
            p.act("Ask it again", shortened(st.next.question, 32), "ai:ask|again");
        }
        if (!st.opened.empty()) p.act(shortened(aboutOpened(st.opened), 34), st.opened.size() == 1 ? "the part you had selected" : "the parts you had selected", "ai:ask|opened");
        if (st.rounds.empty()) {
            for (const Ready& r : kReady) p.act(r.question, r.note, std::string("ai:ask|ready|") + r.question);
            p.text("An AI can be wrong. What the scope shows is what counts.");
        } else {
            p.y += 4;
        }
    }
    if (st.rounds.empty()) return;
    newest(p, st, e, s);
    if (!going) {
        p.act("Copy the talk", "to paste it somewhere else", "ai:ask|copy");
        p.act("Start a new talk", "forgets this one", "ai:ask|new");
    }
    if (st.rounds.size() < 2) return;
    p.heading("Before that");
    size_t letters = 0;
    for (size_t k = st.rounds.size() - 1; k-- > 0;) {
        const AiAskRound& r = st.rounds[k];
        letters += r.question.size() + r.shown.size();
        if (letters > kEarlierShown) return p.text("Older ones are in what \"Copy the talk\" gives.");
        p.said(askBroken(r.question), true);
        p.said(r.shown);
        p.y += 6;
    }
}

}  // namespace

void FrameDesk::aiCopy(App& a, const std::string& text) {
    if (a.host_.copyText(text)) tell(a, "Copied. Ctrl+V pastes it");
    else a.say("Windows did not take the text: another program is using the clipboard. Try again", true);
    a.dirtyPicture_ = true;
}

void FrameDesk::aiShowPart(App& a, const std::string& id) {   // as a message's row does (App::showMessage)
    std::vector<std::string> ids(1);
    for (const char c : id) {
        if (c == '.') ids.emplace_back();
        else ids.back() += c;
    }
    if (!a.ed.locate(ids)) return a.say("There is no " + id + " in the circuit any more", true);
    const std::string name = ids.back();
    ids.pop_back();
    a.goSheet(ids);
    const std::vector<Part>& parts = a.ed.doc().parts;
    for (size_t k = 0; k < parts.size(); ++k) {
        if (parts[k].comp.id != name) continue;
        a.ed.selectPart(static_cast<int>(k));
        const Rc c = a.layout().canvas;
        const double x = a.ui.originX + parts[k].pos.x * a.ui.zoom, y = a.ui.originY + parts[k].pos.y * a.ui.zoom;
        if (x < c.x0 + 60 || x > c.x1 - 60 || y < c.y0 + 60 || y > c.y1 - 60) {   // out of sight: into the middle
            a.ui.originX = (c.x0 + c.x1) / 2 - parts[k].pos.x * a.ui.zoom;
            a.ui.originY = (c.y0 + c.y1) / 2 - parts[k].pos.y * a.ui.zoom;
        }
        tell(a, "Selected " + id + ". Esc brings the AI's page back");
        break;
    }
    a.dirtyPicture_ = true;
}

AiFeature askFeature() {
    AiFeature f{};
    f.key = "ask";
    f.title = "Ask about this circuit";
    f.menu = "Ask about this circuit\xE2\x80\xA6";
    f.says = "Questions about this circuit, answered.";
    f.page = page;
    f.command = command;
    f.box = box;
    f.typed = typed;
    f.answer = answer;
    f.opened = opened;
    f.tick = tick;
    f.fresh = fresh;
    f.wait = wait;
    return f;
}

}  // namespace ohm
