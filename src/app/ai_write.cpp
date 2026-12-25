// src/app/ai_write.cpp - the menu AI's "Write it for me" (ai_write.h): the questions, up to three for one wish
// because what does not work goes back to the AI by itself, the trial of what it wrote, and putting it in its place.
#include "ai_write.h"

#include "app_internal.h"
#include "scope_math.h"

#include <algorithm>
#include <cmath>

namespace ohm {

namespace {

using Kind = AiWriteKind;
constexpr const char* kSections[] = { "formula", "program", "expression", "waveform" };   // of lib/AI write.txt

void drop(AiWriteState& w) {   // what was written
    w.before.cancel();
    w.after.cancel();
    AiWriteState n;
    n.kind = w.kind, n.part = w.part, n.wish = w.wish;
    w = std::move(n);
}

bool busy(const App& a) {   // a question or a trial of this page
    const AiWork& w = a.ui.room.work;
    return a.ui.room.write.trying || (w.feature == "write" && (w.run != 0 || w.confirm));
}

/// What a formula gives on the screen as it is, and its unit; false with why it gives nothing.
bool measured(const App& a, const std::string& text, std::vector<std::string>& out, std::string& wrong) {
    const double perDiv = shownPerDiv(a.ui, a.eng);
    const ScopeTraces t = scopeTraces(a.ui, a.ed.whole(), a.ui.scopePaused ? a.ui.frozen : a.eng.scope(), perDiv);
    out.clear();
    if (std::all_of(t.curves.begin(), t.curves.end(), [](const Curve& c) { return c.points.empty(); })) {
        out.push_back("The scope shows nothing yet, so there are no numbers.");
        return true;
    }
    ScopeMath m;
    m.op = ScopeMath::Op::Formula;
    m.expr = text;
    Curve c;
    Channel ch;
    if (!mathCurve(m, t.curves, t.chans, perDiv, c, ch)) {
        wrong = !ch.problem.empty() ? ch.problem : "it gives no number at any moment of the screen, as the root or logarithm of something negative and a division by 0 do";
        return false;
    }
    const auto say = [&](double v) { return spaced(formatValue(v, ch.unit)); };
    const bool steady = c.m.max - c.m.min <= 1e-6 * std::max(std::abs(c.m.max), std::abs(c.m.min));
    out.push_back("On what the scope shows now:");
    out.push_back(steady ? "steady at " + say(c.m.mean) : "lowest " + say(c.m.min) + ", highest " + say(c.m.max) + ", mean " + say(c.m.mean) + (c.m.hasFreq ? ", " + spaced(formatValue(c.m.freq, "Hz")) : ""));
    return true;
}

/// Tells the AI what was wrong, within the yes the person gave for this wish; at the last question, or when another
/// question is under way, it stays on the page.
void again(App& a, const std::string& answer, const std::string& problem) {
    AiWriteState& w = a.ui.room.write;
    AiWork& q = a.ui.room.work;
    w.problem = problem;
    w.ready = false;
    a.redraw();
    if (w.asked >= kWriteQuestions || q.feature != "write" || q.run != 0 || q.confirm || a.ui.component.ai.run != 0) return;
    const std::string words = aiWords(a, "write", "again", { { "PROBLEM", problem } });
    if (words.empty()) return;
    std::vector<std::string> turns = w.turns;
    turns.push_back(answer);
    turns.push_back(words);
    q.turns = turns;
    FrameDesk::aiSendWork(a);
    if (q.run != 0) ++w.asked;
}

void answer(App& a, const std::string& text) {
    AiWriteState& w = a.ui.room.write;
    a.redraw();
    const AiWritten r = aiWritten(text);
    const AiPlace place = aiPlace(a, w.kind, w.part);
    if (!place.problem.empty()) return a.ui.room.work.error = place.problem, void();
    w.turns = a.ui.room.work.turns;   // as they were sent
    w.ready = w.used = false;
    w.problem.clear();
    w.numbers.clear();
    w.says = r.says;
    w.repeat = r.repeat;
    w.watch = r.watch;
    w.cannot = r.texts.empty() ? r.cannot : "";
    w.text.clear();
    if (!w.cannot.empty()) return;
    std::string problem = "there is no text between ``` lines in the answer";
    for (const std::string& offered : r.texts) {   // the first that reads
        std::string t = offered;
        const std::string wrong = aiWriteProblem(w.kind, t, place.names, place.chip);
        if (!w.text.empty() && !wrong.empty()) continue;
        w.text = t;
        problem = wrong;
        if (wrong.empty()) break;
    }
    const std::string sent = text.substr(0, 8000);
    if (problem.empty() && w.kind == Kind::Formula) {
        w.ready = measured(a, w.text, w.numbers, problem);
        if (w.ready) w.change.clear();
    }
    if (!problem.empty()) return again(a, sent, problem);
    w.turns.push_back(sent);
    if (w.kind == Kind::Formula) return;
    // The circuit as it is and with the text, side by side, from the start.
    Schematic was = a.ed.whole(), now = was;
    if (!aiWriteInto(now, w.kind, w.part, w.text, w.repeat)) return;
    const double seconds = aiWriteWatch(w, a.eng.secondsPerDiv() * 10);
    aiWriteTrial(was, w.kind, w.part, place.pins, seconds, w.spots);
    aiWriteTrial(now, w.kind, w.part, place.pins, seconds, w.spots);
    w.numbers = { "In its first " + spaced(formatValue(seconds, "s")) + ", on a copy of the circuit:" };
    w.watch = seconds;
    w.before = aiTryLater(a, std::move(was), 10);
    w.after = aiTryLater(a, std::move(now), 10);
    w.trying = true;
}

/// The beginning of what a program has sent, on one line.
std::string sent(const std::string& log) {
    std::string t;
    for (const char c : log.substr(0, 160)) t += static_cast<unsigned char>(c) < 32 ? ' ' : c;
    return log.size() > 160 ? t + "..." : t;
}

/// The trials are done: their numbers, or what is wrong goes back to the AI.
void tried(App& a) {
    AiWriteState& w = a.ui.room.write;
    w.trying = false;
    a.redraw();
    const AiTrial none, &was = w.before.ok() ? w.before.result() : none, &now = w.after.ok() ? w.after.result() : none;
    const std::string wrong = w.after.ok() ? now.error : "the trial did not end well: " + w.after.error();
    std::string problem = !wrong.empty() && w.before.ok() && was.error.empty() ? "in the circuit it stops the simulation: " + wrong : "";
    MicroStatus chip;   // what became of a program
    for (const MicroStatus& m : now.micros)
        if (w.kind == Kind::Program && m.id == w.part) chip = m;
    if (problem.empty() && !chip.error.empty()) problem = "when it runs, the program stops: " + chip.error;
    if (!problem.empty()) {
        const std::string said = w.turns.back();
        w.turns.pop_back();
        return again(a, said, problem);
    }
    w.ready = true;
    w.change.clear();
    if (!wrong.empty()) {
        w.numbers = { "It reads well, but it could not be tried: the circuit does not run, also without it. " + wrong };
        return;
    }
    if (now.seconds < 0.98 * w.watch) w.numbers.push_back("It got no further than " + spaced(formatValue(now.seconds, "s")) + " in the time a trial has.");
    if (chip.held) w.numbers.push_back("It does not run: it has no supply, or its reset pin is held. Connect its supply pins and its ground.");
    if (!chip.log.empty()) w.numbers.push_back("It sends by Serial: " + sent(chip.log));
    std::vector<std::string> own, others;
    std::string same;   // the probes that read as before, in one line
    std::vector<AiReading> readings = now.readings;   // the trial's own first
    std::stable_partition(readings.begin(), readings.end(), [&](const AiReading& r) { return std::any_of(w.spots.begin(), w.spots.end(), [&](const auto& x) { return x.first == r.probe; }); });
    for (const AiReading& r : readings) {
        AiReading shown = r;
        const auto spot = std::find_if(w.spots.begin(), w.spots.end(), [&](const auto& x) { return x.first == r.probe; });
        const auto text = [&](AiReading x) {
            if (spot == w.spots.end()) return aiReadingText(x);
            const std::string t = aiReadingText(x);
            return spot->second + t.substr(std::min(t.find(": "), t.size()));
        };
        std::string t = text(shown);
        for (const AiReading& b : was.readings)
            if (b.probe == r.probe) {
                const std::string old = text(b);
                if (old != t) t += ". Before: " + old.substr(std::min(old.find(": ") + 2, old.size()));
                else if (spot == w.spots.end() || w.kind == Kind::Program) same += (same.empty() ? "" : ", ") + (spot == w.spots.end() ? r.probe : spot->second), t.clear();
                else t += ", as before";
            }
        if (t.empty()) continue;
        const size_t colon = t.find(": ");   // a probe of the circuit on that very pin: one line for both
        const auto twin = spot != w.spots.end() ? own.end() : std::find_if(own.begin(), own.end(), [&](const std::string& o) { return o.substr(std::min(o.find(": "), o.size())) == t.substr(std::min(colon, t.size())); });
        if (twin != own.end()) twin->insert(twin->find(": "), ", " + r.probe);
        else (spot == w.spots.end() ? others : own).push_back(t);
    }
    if (others.size() > 10) others.resize(10);
    if (!same.empty()) others.push_back("As before: " + same + ".");
    own.insert(own.end(), others.begin(), others.end());
    w.numbers.insert(w.numbers.end(), own.begin(), own.end());
}

void tick(App& a) {
    AiWriteState& w = a.ui.room.write;
    if (w.trying && w.before.done() && w.after.done()) return tried(a);
    if (w.kind != Kind::Formula || !w.ready || a.ui.topic != "ai:write" || ++w.frame % 20 != 0) return;
    std::string wrong;   // the scope goes on: so do the numbers
    if (!measured(a, w.text, w.numbers, wrong)) w.numbers = { "On what the scope shows now: " + wrong + "." };
}

void wait(App& a) {
    AiWriteState& w = a.ui.room.write;
    if (!w.trying) return;
    w.before.wait();
    w.after.wait();
    tick(a);
}

void fresh(App& a) {
    AiWriteState& w = a.ui.room.write;
    w.before.cancel();
    w.after.cancel();
    w = AiWriteState{};
}

void ask(App& a) {
    AiWriteState& w = a.ui.room.write;
    const std::string part = aiWriteFor(w, a.ed);
    const AiPlace place = aiPlace(a, w.kind, part);
    if (!place.problem.empty()) return FrameDesk::tell(a, place.problem);
    const std::string words = aiWords(a, "write", kSections[static_cast<int>(w.kind)], { { "WISH", w.wish }, { "HERE", place.about }, { "CIRCUIT", aiCircuit(a) } });
    if (words.empty() || !aiStart(a, "write", { words })) return;
    w.part = part;
    w.change.clear();
    w.asked = 1;
}

void askChange(App& a) {
    AiWriteState& w = a.ui.room.write;
    if (w.change.empty() || w.text.empty()) return;
    std::string numbers;
    for (const std::string& t : w.numbers) numbers += t + "\n";
    const std::string words = aiWords(a, "write", "change", { { "WISH", w.change }, { "NOW", w.text }, { "NUMBERS", numbers } });
    std::vector<std::string> turns = w.turns;
    if (turns.size() % 2 != 0) turns.push_back("```\n" + w.text + "\n```");   // it never worked: what it wrote last
    while (turns.size() > 6) turns.erase(turns.begin() + 1, turns.begin() + 3);
    turns.push_back(words);
    if (words.empty() || !aiStart(a, "write", turns)) return;
    w.asked = 1;
}

void use(App& a) {
    AiWriteState& w = a.ui.room.write;
    if (!w.ready || w.used || w.text.empty()) return;
    if (w.kind == Kind::Formula) {
        a.showTab(Tab::Scope);
        if (!FrameDesk::formula(a, "", w.text)) return;   // it says why; else the new trace's page is open
        w.used = true;
        return FrameDesk::tell(a, "The formula is a new trace of the scope");
    }
    Schematic s = a.ed.whole();
    if (!aiWriteInto(s, w.kind, w.part, w.text, w.repeat)) return FrameDesk::tell(a, w.part + " is not in the circuit any more");
    w.used = true;
    aiAdopt(a, std::move(s), w.part + " has it now: Ctrl+Z takes it back");
}

void command(App& a, const std::string& what) {
    AiWriteState& w = a.ui.room.write;
    const size_t bar = what.find('|');
    const std::string key = what.substr(0, bar), val = bar == std::string::npos ? "" : what.substr(bar + 1);
    if (key == "stop") {
        w.before.cancel();
        w.after.cancel();
        if (w.trying) w.problem = "The trial was stopped.";
        w.trying = false;
    } else if (key == "new") {   // from the page of a new formula
        FrameDesk::aiReady(a);
        if (!busy(a) && w.kind != Kind::Formula) w.kind = Kind::Formula, w.part.clear(), w.wish.clear(), drop(w);
        FrameDesk::open(a, "ai:write");
    } else if (busy(a)) {
        return;
    } else if (key == "kind" && val.size() == 1 && val[0] >= '0' && val[0] <= '3') {
        w.kind = static_cast<Kind>(val[0] - '0');
        w.part.clear();
        w.wish.clear();
        drop(w);
    } else if (key == "part") {
        w.part = val;
        drop(w);
    } else if (key == "go" && !w.wish.empty()) {
        ask(a);
    } else if (key == "again") {
        askChange(a);
    } else if (key == "use") {
        use(a);
    } else if (key == "copy" && !w.text.empty()) {
        FrameDesk::aiCopy(a, w.text);
    }
}

void opened(App& a) {   // the selected part says what is to be written; without one it is as it was left
    AiWriteState& w = a.ui.room.write;
    if (busy(a) || a.ed.selectedParts().size() != 1) return;
    const std::string id = a.ed.prefix() + a.ed.doc().parts[static_cast<size_t>(a.ed.selectedParts()[0])].comp.id;
    for (const Kind k : { Kind::Program, Kind::Expression, Kind::Waveform }) {
        const std::vector<std::string> ids = aiWriteParts(a.ed, k);
        if (std::find(ids.begin(), ids.end(), id) == ids.end() || (w.kind == k && w.part == id)) continue;
        if (w.kind != k) w.wish.clear();
        w.kind = k;
        w.part = id;
        drop(w);
    }
}

void typed(App& a, const std::string& what, const std::string& text) {
    std::string t;
    for (const char c : text) t += static_cast<unsigned char>(c) < 32 ? ' ' : c;
    if (t.size() > 1500) return FrameDesk::tell(a, "That is too long: say it in fewer words");
    if (what == "wish") a.ui.room.write.wish = t;
    else if (what == "change") a.ui.room.write.change = t;
}

}  // namespace

AiFeature writeFeature() {
    AiFeature f{};
    f.key = "write";
    f.title = "Write it for me";
    f.menu = "Write a formula or program\xE2\x80\xA6";
    f.says = "Formulas, programs, expressions and waveforms from a description.";
    f.page = aiWritePage;
    f.command = command;
    f.box = aiWriteBox;
    f.typed = typed;
    f.answer = answer;
    f.opened = opened;
    f.tick = tick;
    f.fresh = fresh;
    f.wait = wait;
    return f;
}

}  // namespace ohm
