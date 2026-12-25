// src/app/ai_goal_run.cpp - ai_goal.h: the search.  A question, its answer's CHECK and SET lines, a measurement in the background,
// and the next question with the numbers; the best values stay.  What counts is always what Melange measured.
#include "ai_goal.h"

#include "app_internal.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>

namespace ohm {

namespace {

using Doing = AiGoalState::Doing;

std::string low(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trimmed(const std::string& s) {
    const char* cut = " \t\r\n`*:";
    const size_t a = s.find_first_not_of(cut), b = s.find_last_not_of(cut);
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

/// What an AI says, short enough for the page; a cut never splits a letter.
std::string brief(std::string s, size_t most = 400) {
    if (s.size() <= most) return s;
    while (most > 0 && (static_cast<unsigned char>(s[most]) & 0xC0) == 0x80) --most;
    s.resize(most);
    return s + " \xE2\x80\xA6";
}

/// The rest of the first line that begins with this word, "" for none.  rest: all other lines.
std::string lineOf(const std::string& text, const std::string& word) {
    std::istringstream in(text);
    for (std::string l; std::getline(in, l);) {
        std::string t = trimmed(l);
        while (!t.empty() && (t[0] == '-' || t[0] == ' ')) t.erase(0, 1);
        if (t.size() > word.size() && t.compare(0, word.size(), word) == 0 && (t[word.size()] == ' ' || t[word.size()] == ':' || t[word.size()] == '*')) return trimmed(t.substr(word.size()));
    }
    return {};
}

/// The answer without the lines that are for Melange.
std::string proseOf(const std::string& text) {
    std::istringstream in(aiProse(text));
    std::string out;
    for (std::string l; std::getline(in, l);) {
        const std::string t = low(trimmed(l));
        bool ours = false;
        for (const char* w : { "check ", "why ", "why:", "cannot", "need ", "need:", "- check", "- need" }) ours = ours || t.rfind(w, 0) == 0;
        if (!ours && !t.empty()) out += trimmed(l) + "\n";
    }
    return trimmed(out);
}

/// A red line in the status bar.
void complain(App& a, const std::string& text) {
    a.ui.message = text;
    a.ui.messageIsError = true;
    a.redraw();
}

std::string head(const std::string& part) { return part.substr(0, part.find('.')); }

std::string valuesText(const std::vector<AiChange>& c) {
    std::string t;
    for (const AiChange& q : c) t += "SET " + q.part + " " + q.field + " = " + q.value + "\n";
    return t.empty() ? "(as drawn)\n" : t;
}

std::string resultsText(const AiGoalState& g, const GoalRun& now) {
    std::string t;
    if (!now.error.empty()) return "With these values the circuit does not run: " + now.error + "\n";
    const auto say = [&](const GoalCheck& c, const GoalRun& r, size_t k) { return k >= r.readings.size() || !r.error.empty() ? std::string("no value") : r.readings[k].error.empty() ? goalNumber(c, r.readings[k].value) : "no value, " + r.readings[k].error; };
    for (size_t k = 0; k < g.checks.size() && k < now.readings.size(); ++k) {
        const GoalCheck& c = g.checks[k];
        t += goalName(c) + ": wanted " + goalWant(c) + ", as drawn " + say(c, g.before, k) + ", now " + say(c, now, k) + (now.readings[k].reached ? ": reached" : ": NOT reached");
        t += (now.readings[k].note.empty() ? "" : " (" + now.readings[k].note + ")") + "\n";
    }
    return t;
}

/// The circuit it began with, with these changes.
Schematic changed(App& a, std::vector<AiChange>& c) {
    Editor e;
    e.setLibrary(a.ed.library());
    e.load(a.ui.room.goal.base);
    return aiChanged(e, c);
}

void finish(AiGoalState& g, const std::string& how) {
    g.searching = false;
    g.over = how;
}

void ask(App& a, std::vector<std::string> turns) {
    AiGoalState& g = a.ui.room.goal;
    AiWork& w = a.ui.room.work;
    g.turns = std::move(turns);
    // The page said before the first question that up to kGoalRounds follow: one yes is for all of them, to that host.
    const std::string agreed = w.agreed;
    if (g.round > 1 && !g.host.empty()) w.agreed = g.host;
    const bool ok = aiStart(a, "goal", g.turns);
    w.agreed = agreed;
    if (!ok) finish(g, g.round > 1 ? "The next question could not be asked." : "");
    if (!ok && g.round == 1) g.round = 0;
}

void askAgain(App& a, const GoalRun* now) {
    AiGoalState& g = a.ui.room.goal;
    std::string problems;
    for (const std::string& p : g.problems) problems += "- " + p + "\n";
    ++g.round;
    const std::string words = aiWords(a, "goal", "again", { { "GOAL", g.typed },
                                                             { "RESULTS", now != nullptr ? resultsText(g, *now) : "Nothing could be measured.\n" },
                                                             { "VALUES", valuesText(g.values) },
                                                             { "PROBLEMS", problems.empty() ? "" : "Lines that could not be used:\n" + problems },
                                                             { "LEFT", std::to_string(kGoalRounds - g.round) } });
    if (words.empty()) return finish(g, "");
    g.turns.push_back(words);
    ask(a, g.turns);
}

void work(App& a, Doing what, std::function<GoalWork(const RunControl&)> fn) {
    AiGoalState& g = a.ui.room.goal;
    const AiBack back = aiBack(a);
    g.doing = what;
    g.job = submit<GoalWork>(back.pool, std::move(fn), back.wake);
    a.redraw();
}

/// Measures g.values, and the drawing when that was not done yet.
void tryValues(App& a) {
    AiGoalState& g = a.ui.room.goal;
    Schematic s = changed(a, g.values);
    work(a, Doing::Trying, [base = g.base, s = std::move(s), checks = g.checks, have = g.haveBefore, before = g.before, changes = g.values](const RunControl& c) {
        GoalWork w;
        w.before = have ? before : goalMeasure(base, checks, c.cancel);
        w.after = changes.empty() ? w.before : goalMeasure(s, checks, c.cancel);
        w.changes = changes;
        return w;
    });
}

/// After a round: done, or the next question.
void judge(App& a, const GoalWork& w) {
    AiGoalState& g = a.ui.room.goal;
    g.before = w.before;
    g.haveBefore = true;
    if (g.best.round == 0 || w.after.miss() < g.best.run.miss()) g.best = { w.changes, w.after, g.reason, g.round };
    if (w.after.all() && !g.missing) return finish(g, "");
    if (!g.searching) return;
    if (!g.cannot.empty()) return finish(g, "");
    if (g.round >= kGoalRounds) return finish(g, "");
    askAgain(a, &w.after);
}

/// The drawing it is about is the one there now.
void beginWith(App& a) {
    AiGoalState& g = a.ui.room.goal;
    g.base = a.ed.whole();
    g.baseText = saveSchematic(g.base);
    g.seenStructure = a.ed.structureRevision();
    g.seenValue = a.ed.valueRevision();
    g.edited = g.used = false;
    g.usedText.clear();
}

}  // namespace

bool goalIsSource(const Part& p) { return p.comp.type == "V" || p.comp.type == "I" || p.comp.type == "Clock"; }

std::vector<const Part*> goalParts(const Schematic& s) {
    std::vector<const Part*> out;
    for (const Part& p : s.parts) {
        if (p.type != Part::Type::Component) continue;
        const TypeInfo* t = findType(p.comp.type);
        if (p.comp.type == "X" || (t != nullptr && !t->params.empty())) out.push_back(&p);
    }
    return out;
}

bool goalMayChange(const AiGoalState& g, const Part& p) {
    const auto it = g.pick.find(p.comp.id);
    return it != g.pick.end() ? it->second : !goalIsSource(p);
}

void goalFind(App& a) {
    AiGoalState& g = a.ui.room.goal;
    if (g.busy() || (a.ui.room.work.feature == "goal" && a.ui.room.work.run != 0)) return;
    if (g.typed.empty()) return complain(a, "Say first what the circuit should do: click the box");
    if (!a.eng.error().empty()) return complain(a, "The circuit does not run yet: " + a.eng.error());
    const Schematic now = a.ed.whole();
    std::string may, fixed;
    for (const Part* p : goalParts(now)) (goalMayChange(g, *p) ? may : fixed) += " " + p->comp.id;
    if (may.empty()) return complain(a, "No part may change: allow at least one, below");
    std::string wishes;
    for (const std::string& w : g.wishes) wishes += "The person adds: " + w + "\n";
    if (!g.wishes.empty() && g.best.round > 0) wishes += "Found before this wish, which the person did not take:\n" + valuesText(g.best.changes) + resultsText(g, g.best.run);
    beginWith(a);
    g.checks.clear();
    g.values.clear();
    g.problems.clear();
    g.needs.clear();
    g.haveBefore = g.missing = false;
    g.best = g.standard = {};
    g.series = 0;
    g.reason.clear();
    g.cannot.clear();
    g.over.clear();
    g.host.clear();
    g.round = 1;
    g.searching = true;
    const std::string words = aiWords(a, "goal", "goal", { { "CIRCUIT", aiCircuit(a) }, { "GOAL", g.typed }, { "WISHES", wishes }, { "PARTS", may },
                                                            { "FIXED", fixed.empty() ? " none" : fixed }, { "ROUNDS", std::to_string(kGoalRounds) } });
    if (words.empty()) {
        g.round = 0;
        return finish(g, "");
    }
    ask(a, { words });
}

void goalAnswer(App& a, const std::string& whole) {
    AiGoalState& g = a.ui.room.goal;
    const std::string text = whole.substr(0, 40000);
    if (!g.searching) return;
    g.host = serviceHost(a.ui.room.work.asked.url);
    g.turns.push_back(brief(text, 8000));
    g.problems.clear();
    g.reason = brief(lineOf(text, "WHY"));
    if (g.reason.empty()) g.reason = brief(proseOf(text));
    g.cannot = brief(lineOf(text, "CANNOT"));

    // What to measure: the first answer's, unless some of it cannot be measured at all.  An AI does not move the target.
    std::vector<std::string> wrong;
    std::vector<GoalCheck> checks = goalChecks(text, wrong), good;
    for (GoalCheck& c : checks) {
        if (const std::string error = goalFits(c, g.base); error.empty()) good.push_back(c);
        else wrong.push_back(goalName(c) + ": " + error);
    }
    const auto dead = [&](const GoalRun& r) { return std::any_of(r.readings.begin(), r.readings.end(), [](const GoalReading& q) { return !q.error.empty(); }); };
    if (g.checks.empty() || (g.haveBefore && !good.empty() && (dead(g.best.run) || good.size() > g.checks.size()))) {
        if (!g.checks.empty()) g.best = {}, g.haveBefore = false;
        g.checks = good;
        g.problems = wrong;
        g.missing = !wrong.empty();
    }

    // The values: on top of the last ones.
    std::vector<AiChange> fresh = aiChanges(text), tried = g.values;
    (void)changed(a, fresh);
    for (const AiChange& c : fresh) {
        const std::string id = low(head(c.part));
        const Part* p = nullptr;
        for (const Part& q : g.base.parts)
            if (q.type == Part::Type::Component && low(q.comp.id) == id) p = &q;
        if (!c.error.empty()) g.problems.push_back("SET " + brief(c.part + " " + c.field, 60) + ": " + c.error);
        else if (p == nullptr) g.problems.push_back("SET " + brief(c.part, 60) + ": only parts can change");
        else if (!goalMayChange(g, *p)) g.problems.push_back(p->comp.id + " may not change");
        else {
            const auto same = std::find_if(tried.begin(), tried.end(), [&](const AiChange& q) { return low(q.part) == low(c.part) && q.field == c.field; });
            if (same != tried.end()) *same = c;
            else tried.push_back(c);
        }
    }
    if (g.problems.size() > 8) g.problems.resize(8);
    g.values.clear();
    for (const AiChange& c : tried)
        if (c.value != c.was) g.values.push_back(c);   // back to the drawing's own: no change

    g.needs.clear();
    std::istringstream lines(text);
    for (std::string l; std::getline(lines, l) && g.needs.size() < 6;) {
        std::istringstream in(lineOf(l, "NEED"));
        std::string id;
        in >> id;
        for (const Part* p : goalParts(g.base))
            if (low(p->comp.id) == low(head(trimmed(id))) && !goalMayChange(g, *p) && std::find(g.needs.begin(), g.needs.end(), p->comp.id) == g.needs.end()) g.needs.push_back(p->comp.id);
    }

    if (g.checks.empty()) {
        if (g.problems.empty()) g.problems.push_back("there was no CHECK line, so nothing could be measured");
        if (!g.cannot.empty()) return finish(g, "");
        if (g.round >= kGoalRounds) return finish(g, "The AI did not say how to measure this. Say it with a number, such as \"1 kHz at P1\".");
        return askAgain(a, nullptr);
    }
    tryValues(a);
}

void goalTick(App& a) {
    AiGoalState& g = a.ui.room.goal;
    if (g.timed && a.ed.doc().secondsPerDiv != g.docDiv) {   // undo or redo took the values: the live time base follows
        g.docDiv = a.ed.doc().secondsPerDiv;
        a.eng.setSecondsPerDiv(g.docDiv == g.liveAfter ? g.liveAfter : g.liveBefore);
        a.redraw();
    }
    if (g.round > 0 && (g.seenStructure != a.ed.structureRevision() || g.seenValue != a.ed.valueRevision())) {
        g.seenStructure = a.ed.structureRevision();
        g.seenValue = a.ed.valueRevision();
        const std::string text = saveSchematic(a.ed.whole());
        g.used = !g.usedText.empty() && text == g.usedText;
        g.edited = !g.used && text != g.baseText;
        a.redraw();
    }
    const AiWork& w = a.ui.room.work;
    if (g.searching && !g.busy() && !(w.feature == "goal" && (w.run != 0 || w.confirm))) finish(g, "");   // stopped, or no answer
    if (!g.busy() || !g.job.done()) return;
    const Job<GoalWork> job = g.job;
    const Doing what = g.doing;
    g.job = {};
    g.doing = Doing::Nothing;
    a.redraw();
    if (!job.ok()) return finish(g, job.error());
    if (what == Doing::Trying) {
        judge(a, job.result());
    } else if (what == Doing::Rounding) {
        g.standard = { job.result().changes, job.result().after, g.best.says, g.best.round };
    } else {
        g.before = job.result().before;
        (g.series != 0 ? g.standard : g.best).run = job.result().after;
    }
    if (!g.searching && a.ui.topic != "ai:goal") FrameDesk::tell(a, "The values for your goal are measured: menu AI, Reach a goal");
}

void goalWait(App& a) {
    AiGoalState& g = a.ui.room.goal;
    if (!g.busy()) return;
    g.job.wait();
    goalTick(a);
}

void goalFresh(App& a) {
    a.ui.room.goal.job.cancel();
    a.ui.room.goal = {};
}

void goalStop(App& a) {
    AiGoalState& g = a.ui.room.goal;
    if (!g.busy()) return;
    g.job.cancel();
    g.job = {};
    if (g.doing == Doing::Rounding) g.series = 0;
    g.doing = Doing::Nothing;
    finish(g, "Stopped.");
}

void goalStandard(App& a, int series) {
    AiGoalState& g = a.ui.room.goal;
    if (g.busy() || g.searching || g.best.round == 0) return;
    g.series = series;
    g.standard = {};
    g.over.clear();
    if (series == 0) return;
    std::vector<AiChange> c = g.best.changes;
    Schematic s = changed(a, c);
    work(a, Doing::Rounding, [s = std::move(s), c, checks = g.checks, series](const RunControl& control) { return goalRounded(s, c, checks, series, control); });
}

void goalAgain(App& a) {
    AiGoalState& g = a.ui.room.goal;
    if (g.busy() || g.searching || g.best.round == 0) return;
    beginWith(a);
    g.over.clear();
    for (GoalCheck& c : g.checks)
        if (const std::string error = goalFits(c, g.base); !error.empty()) return finish(g, "This can no longer be measured: " + error + ".");
    GoalTry& t = g.series != 0 && g.standard.round > 0 ? g.standard : g.best;
    Schematic s = changed(a, t.changes);
    work(a, Doing::Again, [base = g.base, s = std::move(s), checks = g.checks](const RunControl& c) {
        GoalWork w;
        w.before = goalMeasure(base, checks, c.cancel);
        w.after = goalMeasure(s, checks, c.cancel);
        return w;
    });
}

void goalUse(App& a) {
    AiGoalState& g = a.ui.room.goal;
    if (g.busy() || g.searching || g.best.round == 0 || g.edited || g.used) return;
    GoalTry t = g.shown();
    if (t.changes.empty()) return;
    Schematic s = aiChanged(a.ed, t.changes);
    g.docDiv = a.ed.doc().secondsPerDiv;
    g.liveBefore = a.eng.secondsPerDiv();
    const bool base = t.run.perDiv > 0;
    if (base) {
        s.secondsPerDiv = t.run.perDiv;
        s.dt = t.run.dt;
    }
    aiAdopt(a, std::move(s), "The new values are in the circuit; Ctrl+Z takes them back");
    if (base) {
        a.eng.setSecondsPerDiv(t.run.perDiv);
        g.liveAfter = g.docDiv = t.run.perDiv;
        g.timed = true;
    }
    g.seenStructure = a.ed.structureRevision();
    g.seenValue = a.ed.valueRevision();
    g.usedText = saveSchematic(a.ed.whole());
    g.used = true;
}

}  // namespace ohm
