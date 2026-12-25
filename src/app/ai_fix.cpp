// src/app/ai_fix.cpp - the menu AI's "Fix a problem" (ai_fix.h): the questions, the trials of the answers' repairs and
// taking one.  ai_fix_page.cpp draws the page.
#include "ai_fix.h"

#include <algorithm>

#include "app_internal.h"
#include "../core/sch_analysis.h"

namespace ohm {

namespace {

using Fits = AiFixState::Fits;

AiFixState& state(App& a) { return a.ui.room.fix; }

/// What a repair changes of a document, as text: not its title, scope or analyses.
std::string drawn(const Schematic& s) {
    Schematic t;
    t.parts = s.parts;
    t.wires = s.wires;
    t.sheets = s.sheets;
    t.real = s.real;
    return saveSchematic(t);
}

/// The analyses whose newest run failed, each with why.
std::vector<std::pair<Analysis, std::string>> failedRuns(const App& a) {
    std::vector<std::pair<Analysis, std::string>> out;
    const std::vector<Analysis>& all = a.ed.doc().analyses;
    for (size_t k = 0; k < all.size() && out.size() < 3; ++k)
        for (auto r = a.runs.rbegin(); r != a.runs.rend(); ++r)
            if (r->analysis == static_cast<int>(k) && !r->running) {
                if (!r->error.empty() && !r->cancelled) out.emplace_back(all[k], r->error);
                break;
            }
    return out;
}

std::vector<FixProblem> problemsNow(App& a) {
    std::vector<FixProblem> out;
    for (const LogEntry& m : a.ui.checks) out.push_back(m.kind == LogEntry::Kind::Error ? fixErrorProblem(m.text) : fixWarnProblem(m.text));
    for (PartStress s : a.eng.stress())
        if (s.burnt || s.ratio >= 1) {
            s.id = a.ed.prefix() + s.id;
            out.push_back(fixStressProblem(s));
        }
    for (const auto& [q, why] : failedRuns(a)) out.push_back(fixRunProblem(analysisSummary(q), why));
    return out;
}

/// Asks with these words at the end of the talk so far.  `itself`: the second question of a press, to which the person has agreed.
bool ask(App& a, std::vector<std::string> talk, const std::string& words, bool itself) {
    if (words.empty()) return false;
    talk.push_back(words);
    AiWork& w = a.ui.room.work;
    const std::string agreed = w.agreed;
    if (itself) w.agreed = serviceHost(w.asked.url);   // for this one question, and only to the same service
    const bool began = aiStart(a, "fix", std::move(talk));
    if (itself) w.agreed = agreed;
    if (itself && w.confirm) {   // another service was set up meanwhile
        w.confirm = false;
        return false;
    }
    if (began) state(a).words = words;
    return began;
}

void find(App& a) {
    AiFixState& f = state(a);
    f.now = problemsNow(a);
    const bool other = f.now.empty() || f.chosen == "other";
    if (other && f.typed.empty()) return FrameDesk::tell(a, "Say first what is wrong: click the box on the page");
    auto plan = std::make_shared<FixTrial>();
    std::string about, told;
    if (other) about = f.typed;
    else
        for (const FixProblem& q : f.now)
            if (f.chosen.empty() || f.chosen == q.key || f.now.size() == 1) {
                plan->wanted.push_back(q.key);
                about += (about.empty() ? "" : "\n") + q.text;
            }
    if (about.empty()) return FrameDesk::tell(a, "This problem is gone: pick another one");
    plan->before = a.ed.whole();
    plan->library = a.ed.library();
    plan->names = fixNames(plan->before);
    for (const auto& [q, why] : failedRuns(a)) plan->analyses.push_back(q);
    told = other ? "In the person's words: " + about : "Melange reports: " + about;
    if (!f.selected.empty()) told += "\nThe person had selected: " + f.selected;
    const std::string words = aiWords(a, "fix", "question", { { "PROBLEM", fixWords(told, plan->names.toAi) }, { "CIRCUIT", fixWords(aiCircuit(a), plan->names.toAi) },
                                                              { "WIRING", plan->names.wiring } });
    if (!ask(a, {}, words, false)) return;
    f.about = about.size() > 400 ? about.substr(0, about.find('\n')) : about;
    f.plan = std::move(plan);
    f.base = drawn(f.plan->before);
    f.talk.clear();
    f.answers.clear();
    f.best = -1;
    f.round = 1;
    f.seenStructure = -1;
}

/// The talk so far in at most four questions: the first one, which has the circuit, and the newest.
std::vector<std::string> shortTalk(std::vector<std::string> t) {
    while (t.size() > 6) t.erase(t.begin() + 1, t.begin() + 3);
    return t;
}

/// What came of a repair, for the AI.
std::string outcome(const FixTrial& t) {
    std::string out;
    for (const FixLine& l : t.made.lines)
        if (!l.error.empty()) out += "Melange could not do the line \"" + l.text + "\": " + l.error + ".\n";
    if (!t.error.empty()) return out + "The repaired circuit could not be tried: " + t.error + "\n";
    if (!t.made.any) return out + "So nothing was changed.\n";
    if (!t.now.runs) out += "The repaired circuit cannot run.\n";
    for (const FixProblem& p : t.still) out += "Still wrong: " + p.text + "\n";
    for (const FixProblem& p : t.fresh) out += "Wrong now, with your repair: " + p.text + "\n";
    if (!t.changed) out += "Your repair changed nothing: all probes read the same as before.\n";
    for (const AiReading& r : t.now.readings) out += "Reading with your repair: " + aiReadingText(r) + "\n";
    return out;
}

void again(App& a) {
    AiFixState& f = state(a);
    const AiFixAnswer* s = f.shown();
    if (s == nullptr || f.fits != Fits::Yes || f.job.valid()) return;
    const std::string result = s->trial == nullptr ? "You proposed no repair.\n" : outcome(*s->trial);
    if (ask(a, shortTalk(f.talk), aiWords(a, "fix", "refused", { { "RESULT", fixWords(result, f.plan->names.toAi) } }), false)) f.round = 1;
}

void answer(App& a, const std::string& text) {
    AiFixState& f = state(a);
    if (f.plan == nullptr) return;
    if (f.round <= 1) f.answers.clear(), f.best = -1;   // the ones of the press before
    f.talk.push_back(f.words);
    f.talk.push_back(text);
    AiFixAnswer n;
    n.prose = fixWords(fixProse(text), f.plan->names.toPerson);
    std::vector<FixLine> lines = fixLines(text);
    if (!lines.empty()) {
        n.trial = std::make_shared<FixTrial>(*f.plan);
        n.trial->lines = std::move(lines);
        f.job = aiLater(a, [t = n.trial](const RunControl& c) { fixTry(*t, c); });
    }
    f.answers.push_back(std::move(n));
    if (!f.job.valid() && f.best < 0) f.best = 0;
    a.redraw();
}

/// The trial of the newest answer is done: the better one is shown, or the AI is asked once more.
void taken(App& a) {
    AiFixState& f = state(a);
    if (!f.job.done()) return;
    const Job<bool> job = f.job;
    f.job = {};
    if (job.cancelled() || f.answers.empty() || f.answers.back().trial == nullptr) return;
    FixTrial& t = *f.answers.back().trial;
    if (!job.ok()) t.error = job.error();
    f.best = static_cast<int>(f.answers.size()) - 1;
    if (f.answers.size() == 2 && f.answers[0].trial != nullptr && f.answers[0].trial->score() < t.score()) f.best = 0;
    a.redraw();
    if (t.cured || f.round != 1 || f.fits != Fits::Yes) return;
    const std::string words = aiWords(a, "fix", "again", { { "RESULT", fixWords(outcome(t), f.plan->names.toAi) } });
    if (ask(a, shortTalk(f.talk), words, true)) f.round = 2;
}

void fitsNow(App& a) {   // is the drawing still the one that was asked about
    AiFixState& f = state(a);
    if (f.plan == nullptr || (f.seenStructure == a.ed.structureRevision() && f.seenValue == a.ed.valueRevision())) return;
    f.seenStructure = a.ed.structureRevision();
    f.seenValue = a.ed.valueRevision();
    const std::string now = drawn(a.ed.whole());
    const AiFixAnswer* s = f.shown();
    f.fits = now == f.base ? Fits::Yes : s != nullptr && s->trial != nullptr && !f.job.valid() && now == drawn(s->trial->made.after) ? Fits::Made : Fits::No;
    a.redraw();
}

void tick(App& a) {
    AiFixState& f = state(a);
    if (a.ui.topic == "ai:fix" || f.plan != nullptr) {
        std::vector<FixProblem> now = problemsNow(a);
        if (f.chosen != "" && f.chosen != "other" && std::none_of(now.begin(), now.end(), [&](const FixProblem& p) { return p.key == f.chosen; })) f.chosen.clear();
        if (now != f.now) f.now = std::move(now), a.redraw();
    }
    fitsNow(a);
    if (f.job.valid()) taken(a);
    if (!f.looking.empty() && a.ed.selectedParts() != f.looking) {   // after "Show me where": back to the answer once nothing is selected
        f.looking.clear();
        if (a.ed.selectedParts().empty() && a.ui.topic.empty()) FrameDesk::open(a, "ai:fix");
    }
}

void make(App& a) {
    AiFixState& f = state(a);
    f.seenStructure = -1;
    fitsNow(a);
    const AiFixAnswer* s = f.shown();
    if (s == nullptr || s->trial == nullptr || !s->trial->made.any || f.job.valid() || f.fits != Fits::Yes) return;
    const Schematic& r = s->trial->made.after;
    Schematic whole = a.ed.whole();   // the scope may have been set otherwise meanwhile
    whole.parts = r.parts;
    whole.wires = r.wires;
    whole.sheets = r.sheets;
    whole.subckts = r.subckts;
    whole.realKinds = r.realKinds;
    aiAdopt(a, std::move(whole), "The repair is made. Undo (Ctrl+Z) takes it back.");
    fitsNow(a);
}

/// Selects the parts a repair is about, as far as they are on the sheet shown, and brings them into view.
void where(App& a) {
    const AiFixState& f = state(a);
    const AiFixAnswer* s = f.shown();
    if (s == nullptr || s->trial == nullptr) return;
    std::vector<std::string> want = f.fits == Fits::Made ? s->trial->made.fresh : std::vector<std::string>{};
    for (const FixLine& l : s->trial->made.lines)
        if (l.error.empty()) want.insert(want.end(), l.parts.begin(), l.parts.end());
    std::vector<int> found;
    const std::vector<Part>& parts = a.ed.doc().parts;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (size_t k = 0; k < parts.size(); ++k) {
        if (std::find(want.begin(), want.end(), a.ed.prefix() + parts[k].comp.id) == want.end()) continue;
        found.push_back(static_cast<int>(k));
        const float x = a.ui.sx(parts[k].pos.x), y = a.ui.sy(parts[k].pos.y);
        x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
    }
    if (found.empty()) return FrameDesk::tell(a, want.empty() ? "The repair names no part" : "The parts are not on the sheet shown: " + want[0]);
    const Rc c = a.layout().canvas;
    if (!c.has(x0, y0) || !c.has(x1, y1)) a.ui.originX += (c.x0 + c.x1 - x0 - x1) / 2, a.ui.originY += (c.y0 + c.y1 - y0 - y1) / 2;
    a.ed.selectThese(std::move(found), {});
    state(a).looking = a.ed.selectedParts();
    FrameDesk::tell(a, "These are the parts. Esc goes back to the answer.");
}

void command(App& a, const std::string& what) {
    AiFixState& f = state(a);
    if (what == "ask") find(a);
    else if (what == "again") again(a);
    else if (what == "make") make(a);
    else if (what == "where") where(a);
    else if (what == "new") f.best = -1, f.answers.clear(), f.plan = nullptr, a.ui.pageScroll = 0, a.ui.room.work.error.clear(), a.ui.room.work.paid.clear();
    else if (what.rfind("pick|", 0) == 0) f.chosen = what.substr(5);
    else if (what.rfind("row|", 0) == 0) {   // a row of the Messages tab
        const std::vector<LogEntry> all = messageList(a.ui);
        const size_t k = static_cast<size_t>(std::max(0, std::atoi(what.c_str() + 4)));
        if (k >= all.size()) return;
        if (!f.job.valid() && a.ui.room.work.run == 0) command(a, "new");
        f.now = problemsNow(a);
        f.chosen = "other";
        for (const FixProblem& p : f.now)
            if (p.text == all[k].text || p.key == "stress|" + all[k].source) f.chosen = p.key;
        if (f.chosen == "other") f.typed = all[k].text;
        FrameDesk::open(a, "ai:fix");
    }
}

bool box(const App& a, const std::string& what, EditHelp& help, std::string& now) {
    if (what != "say") return false;
    now = a.ui.room.fix.typed;
    help.title = "What is wrong?";
    help.hint = "Say what happens and what should happen, in your own words and in any language.";
    help.examples = { { "The output stays at 0 V", "nothing comes out" }, { "It should oscillate but does not", "it never starts" }, { "The LED does not light", "a part does nothing" },
                      { "The output is far too small, it should be about 5 V", "a number that is wrong" }, { "The tops of the sine wave are cut off", "a shape that is wrong" } };
    return true;
}

void typed(App& a, const std::string& what, const std::string& text) {
    if (what != "say") return;
    std::string t;
    for (const char c : text)
        if (t.size() < 1500) t += c == '\n' || c == '\r' || c == '\t' ? ' ' : c;
    const size_t from = t.find_first_not_of(' ');
    state(a).typed = from == std::string::npos ? std::string() : t.substr(from);
    a.redraw();
}

void opened(App& a) {
    AiFixState& f = state(a);
    f.now = problemsNow(a);
    f.selected.clear();
    int count = 0;
    for (const int k : a.ed.selectedParts())
        if (++count <= 12) f.selected += (f.selected.empty() ? "" : " ") + a.ed.prefix() + a.ed.doc().parts[static_cast<size_t>(k)].comp.id;
}

void fresh(App& a) {
    state(a).job.cancel();
    state(a) = {};
}

void wait(App& a) {
    for (int k = 0; k < 3 && state(a).job.valid(); ++k) {
        state(a).job.wait();
        fitsNow(a);
        taken(a);
    }
}

}  // namespace

AiFeature fixFeature() {
    AiFeature f{};
    f.key = "fix";
    f.title = "Fix a problem";
    f.menu = "Fix a problem\xE2\x80\xA6";
    f.says = "What is wrong with this circuit, and how to put it right.";
    f.page = fixPage;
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
