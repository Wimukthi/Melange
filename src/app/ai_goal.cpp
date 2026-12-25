// src/app/ai_goal.cpp - the menu AI's "Reach a goal" (ai_goal.h): its page in the right panel and its boxes.
#include "ai_goal.h"

#include "app_internal.h"
#include "page.h"

#include <algorithm>
#include <iterator>

namespace ohm {

namespace {

using Doing = AiGoalState::Doing;

std::string shorter(std::string s, size_t most) {
    if (s.size() <= most) return s;
    while (most > 0 && (static_cast<unsigned char>(s[most]) & 0xC0) == 0x80) --most;
    return s.substr(0, most) + "\xE2\x80\xA6";
}

/// Goal, before, now, and a mark: three lines of a table a check.
void table(PageRows& p, const AiGoalState& g, const GoalTry& t) {
    const float w = p.x1 - p.x0, second = p.x0 + 0.36f * w, third = p.x0 + 0.68f * w;
    p.add(PageItem::Kind::Label, "as drawn", { p.x0, p.y, second, p.y + 18 });
    p.add(PageItem::Kind::Label, t.changes.empty() ? "" : g.series != 0 ? "rounded" : "new", { second, p.y, third, p.y + 18 });
    p.y += 20;
    for (size_t k = 0; k < g.checks.size() && k < t.run.readings.size(); ++k) {
        const GoalCheck& c = g.checks[k];
        const GoalReading& r = t.run.readings[k];
        const std::string was = k < g.before.readings.size() && g.before.error.empty() ? goalNumber(c, g.before.readings[k].value) : "--";
        p.said(goalName(c) + ": " + goalWant(c));
        p.y -= 3;
        p.add(PageItem::Kind::Text, was, { p.x0, p.y + 4, second, p.y + 20 });
        if (!t.changes.empty()) p.add(PageItem::Kind::Said, goalNumber(c, r.value), { second, p.y + 4, third, p.y + 20 });
        PageItem& mark = p.add(r.reached ? PageItem::Kind::Said : PageItem::Kind::Text, r.reached ? "\xE2\x9C\x93 reached" : "\xE2\x9C\x97 missed", { third, p.y + 4, p.x1, p.y + 20 });
        mark.tip = r.reached ? "Melange measured it: within what was asked" : "Melange measured it: not within what was asked";
        p.y += 28;
        if (!r.error.empty()) p.text("No value: " + r.error + ".");
        if (!r.note.empty()) p.text("Note: " + r.note + ".");
    }
}

/// Settings that are the part itself, not a value one picks: a transistor's gain, an op-amp's limits.
bool comesWithPart(const AiGoalState& g, const std::string& id) {
    static const char* const types[] = { "D", "NPN", "PNP", "NMOS", "PMOS", "NMOS4", "PMOS4", "NJFET", "PJFET", "NVDMOS", "PVDMOS", "OpAmp" };
    for (const Part& p : g.base.parts)
        if (p.comp.id == id && p.type == Part::Type::Component) return std::any_of(std::begin(types), std::end(types), [&](const char* t) { return p.comp.type == t; });
    return false;
}

void changes(PageRows& p, const AiGoalState& g, const GoalTry& t) {
    for (const AiChange& c : t.changes)
        p.said(c.part + (c.field == "value" || c.label.empty() ? "" : " " + c.label) + ": " + shorter(c.was, 40) + " \xE2\x86\x92 " + shorter(c.value, 200));
    std::string other;
    for (const AiChange& c : t.changes)
        if (comesWithPart(g, c.part) && (" " + other + ",").find(" " + c.part + ",") == std::string::npos) other += (other.empty() ? "" : ", ") + c.part;
    if (!other.empty()) p.text("Note: this makes " + other + " another part than now. To keep it, click it below and look again.");
}

bool canRound(const AiGoalState& g) {
    for (const AiChange& c : g.best.changes)
        for (const Part& p : g.base.parts)
            if (p.comp.id == c.part && c.field == "value" && (p.comp.type == "R" || p.comp.type == "C" || p.comp.type == "L")) return true;
    return false;
}

/// What was found, and what can be done with it.
void result(PageRows& p, const AiGoalState& g) {
    const GoalTry& t = g.shown();
    const bool drawn = t.changes.empty(), all = t.run.all() && !g.missing;
    if (g.searching) p.heading("The best so far");
    else if (all) p.heading(drawn ? "It already does this" : "Reached");
    else p.heading("Not reached");
    if (!t.run.error.empty()) {
        p.text("The circuit does not run with these values: " + t.run.error);
    } else {
        table(p, g, t);
    }
    if (g.searching) return;
    if (!all) {
        if (!g.cannot.empty()) p.said("The AI: " + g.cannot);
        else if (g.missing && t.run.all()) p.text("One part of your goal could not be measured, so it is not proven.");
        else p.text("This is the best that was found.");
    } else if (!t.says.empty()) {
        p.said("The AI: " + t.says);
    }
    if (!drawn) {
        p.heading(g.used ? "In the circuit now" : "The values");
        changes(p, g, t);
        if (g.used) p.text("Ctrl+Z takes them back.");
        else if (g.edited) p.act("Measure again", "the circuit was changed since", "ai:goal|again");
        else p.act(all ? "Use these values" : "Use them all the same", "into the circuit, one undo step", "ai:goal|use");
        if (!g.used && !g.edited && canRound(g)) {
            const auto one = [&](int n, const char* name, const char* tip) { return PageChoice{ name, g.series == n ? "" : "ai:goal|round|" + std::to_string(n), g.series == n, true, tip }; };
            p.choices("Resistors, capacitors and coils", { one(0, "Exact", "The values as the AI gave them"), one(12, "Nearest E12", "Rounds to the 12 common values a decade and measures again; no AI is asked"),
                                                           one(24, "Nearest E24", "Rounds to the 24 standard values a decade and measures again; no AI is asked") });
        }
    } else if (g.edited) {
        p.act("Measure again", "the circuit was changed since", "ai:goal|again");
    }
    for (const std::string& n : g.needs) p.act("Let " + n + " change too", "and look for values once more", "ai:goal|allow|" + n);
}

void page(PageRows& p, const UiState& s, const Editor& e, const Engine&) {
    const AiGoalState& g = s.room.goal;
    const AiWork& w = s.room.work;
    const bool asking = w.feature == "goal" && (w.confirm || w.run != 0), idle = !asking && !g.busy() && !g.searching;
    p.text("Say what the circuit should do. The AI proposes values, and Melange measures whether they do it.");
    p.box("What should it do?", g.typed.empty() ? "click and type a goal" : g.typed, "ai:goal|goal", "Your goal in your own words, best with a number: gain of 20", idle);
    if (g.typed.size() > 28) p.said(g.typed, true);   // the box cuts it off
    for (const std::string& t : g.wishes) p.said(t, true);

    if (asking && w.confirm) p.text(g.round > 1 ? "Question " + std::to_string(g.round) + " of at most " + std::to_string(kGoalRounds) + "." :
                                    "At most " + std::to_string(kGoalRounds) + " questions: when the values miss, Melange sends what it measured by itself. Your yes is for all of them; Stop ends it at any time.");
    if (g.busy() || (asking && w.run != 0)) p.heading(g.doing == Doing::Rounding || g.doing == Doing::Again ? "Melange measures" : "Round " + std::to_string(g.round) + " of at most " + std::to_string(kGoalRounds));
    const bool held = aiStatus(p, s, "goal");
    if (g.busy()) {
        if (g.doing == Doing::Trying) p.text("Melange runs the circuit with the new values and measures.");
        else if (g.doing == Doing::Rounding) p.text("Melange rounds the values and measures again.");
        p.act("Stop", "keeps the best so far", "ai:goal|stop");
    }
    if (!g.over.empty()) p.text(g.over);
    if (idle && !held && g.best.round == 0) {
        if (g.typed.empty()) p.act("Find values", "type a goal first", "ai:goal|find", false);
        else p.act("Find values", "asks the AI, at most " + std::to_string(kGoalRounds) + " questions", "ai:goal|find");
        if (!g.cannot.empty()) p.said("The AI: " + g.cannot);
    }
    if (g.best.round > 0 && g.doing != Doing::Rounding) result(p, g);
    if (idle && g.best.round > 0) {
        p.heading("Try something else");
        p.box("", "click and type a wish", "ai:goal|wish", "Add a wish; the AI looks for other values", !held);
        p.act("Find other values", "asks the AI, at most " + std::to_string(kGoalRounds) + " questions", "ai:goal|find", !held);
    }

    const Schematic whole = e.whole();
    const std::vector<const Part*> parts = goalParts(whole);
    if (parts.empty()) return p.text("The drawing has no parts yet.");
    p.heading("Parts that may change");
    std::vector<PageChoice> c;
    for (const Part* q : parts) {
        const bool on = goalMayChange(g, *q);
        const std::string what = q->comp.type == "X" ? q->comp.subckt : findType(q->comp.type)->title;
        c.push_back({ q->comp.id, "ai:goal|part|" + q->comp.id, on, idle, q->comp.id + " (" + what + (on ? ") may change: click to keep it as it is" : ") stays as it is: click to let it change") });
        if (c.size() >= 120) break;
    }
    p.choices("", c);
    p.choices("", { { "All", "ai:goal|parts|all", false, idle, "Every part may change, the sources too" }, { "None", "ai:goal|parts|none", false, idle, "Then click the few that may change" } });
    p.text("Sources stay as they are unless you click them.");
}

/// Goals that fit what is drawn.
std::vector<EditHelp::Example> examplesFor(const Schematic& s) {
    bool amp = false, rc = false, coil = false, wave = false, diode = false, switched = false, active = false, logic = false;
    std::string probe;
    for (const Part& p : s.parts) {
        if (p.type == Part::Type::Probe && probe.empty()) probe = p.comp.id;
        if (p.type != Part::Type::Component) continue;
        const std::string& t = p.comp.type;
        amp = amp || t == "OpAmp" || isAmp(p.comp);
        rc = rc || t == "C";
        coil = coil || t == "L";
        diode = diode || t == "D";
        switched = switched || t == "NVDMOS" || t == "PVDMOS" || t == "NMOS" || t == "PMOS" || t == "PWM";
        active = active || t == "NPN" || t == "PNP" || t == "NJFET" || t == "PJFET" || t == "X";
        logic = logic || (findType(t) != nullptr && !findType(t)->digital.empty());
        if ((t == "V" || t == "I") && p.comp.get("wave") != 0) wave = true;
    }
    if (probe.empty()) probe = "the output";
    std::vector<EditHelp::Example> out;
    const auto add = [&](const std::string& text, const char* meaning) { if (out.size() < 5) out.push_back({ text, meaning }); };
    if (!wave && (active || amp || logic) && rc) add("blink once a second", "a slow wave"), add("1 kHz at " + probe, "a wave of this frequency"), add("on for a quarter of the time", "the duty");
    if (coil && (switched || diode)) add("3.3 V at " + probe, "a supply's output"), add("less than 50 mV of ripple at " + probe, "how steady it is");
    else if (coil) add("strongest at 5 kHz", "a resonance"), add("no overshoot above 10 %", "the ringing after a step");
    if (wave && (amp || active)) add("gain of 20", "how much larger the output is");
    if (wave && rc && !(diode && !amp)) add("cut off at 2 kHz", "3 dB down there"), add("half the signal at 500 Hz", "a gain of 0.5 there");
    if (diode && !coil) add("at least 4 V at " + probe, "a level"), add("less than 1 V of ripple at " + probe, "how steady it is");
    add("2 V on average at " + probe, "a level");
    add("at most 10 mA through the first resistor", "a current");
    add("1 V peak to peak at " + probe, "how large the wave is");
    return out;
}

bool box(const App& a, const std::string& what, EditHelp& h, std::string& now) {
    const AiGoalState& g = a.ui.room.goal;
    if (what == "goal") {
        h.title = "What should the circuit do?";
        h.hint = "In your own words, best with a number.";
        h.examples = examplesFor(a.ed.whole());
        now = g.typed;
        return true;
    }
    if (what == "wish") {
        h.title = "What should be different?";
        h.hint = "The AI looks for other values, from the circuit as it is now.";
        h.examples = { { "but keep C1", "one part stays" }, { "only change resistors", "not the capacitors" }, { "with larger resistors", "less current" }, { "within 1 %", "closer to the goal" } };
        return true;
    }
    return false;
}

void typed(App& a, const std::string& what, const std::string& text) {
    AiGoalState& g = a.ui.room.goal;
    const size_t from = text.find_first_not_of(" \t\r\n");
    std::string t = from == std::string::npos ? std::string() : text.substr(from, text.find_last_not_of(" \t\r\n") - from + 1);
    if (t.size() > 600) t = shorter(t, 600);
    if (g.busy() || g.searching) return;
    if (what == "goal" && t != g.typed) {
        g.typed = t;
        g.wishes.clear();
        g.best = g.standard = {};   // they were for another goal
        g.checks.clear();
        g.needs.clear();
        g.cannot.clear();
        g.over.clear();
        g.round = g.series = 0;
    } else if (what == "wish" && !t.empty()) {
        g.wishes.push_back(t);
        if (g.wishes.size() > 5) g.wishes.erase(g.wishes.begin());
        goalFind(a);
    }
}

void command(App& a, const std::string& what) {
    AiGoalState& g = a.ui.room.goal;
    const size_t bar = what.find('|');
    const std::string key = what.substr(0, bar), val = bar == std::string::npos ? std::string() : what.substr(bar + 1);
    if (key == "stop") return goalStop(a);
    if (g.busy() || g.searching) return;
    if (key == "find") return goalFind(a);
    if (key == "use") return goalUse(a);
    if (key == "again") return goalAgain(a);
    if (key == "round") return goalStandard(a, val == "12" ? 12 : val == "24" ? 24 : 0);
    const Schematic whole = a.ed.whole();
    for (const Part* p : goalParts(whole)) {
        if (key == "parts") g.pick[p->comp.id] = val == "all";
        if (key == "part" && p->comp.id == val) {
            const bool now = goalMayChange(g, *p);
            g.pick[val] = !now;
        }
        if (key == "allow" && p->comp.id == val) g.pick[val] = true;
    }
    if (key == "allow") goalFind(a);
}

}  // namespace

AiFeature goalFeature() {
    AiFeature f{};
    f.key = "goal";
    f.title = "Reach a goal";
    f.menu = "Reach a goal\xE2\x80\xA6";
    f.says = "You say what the circuit should do, and it finds the values.";
    f.page = page;
    f.command = command;
    f.box = box;
    f.typed = typed;
    f.answer = goalAnswer;
    f.tick = goalTick;
    f.wait = goalWait;
    f.fresh = goalFresh;
    return f;
}

}  // namespace ohm
