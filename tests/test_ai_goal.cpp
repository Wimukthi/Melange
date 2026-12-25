// tests/test_ai_goal.cpp - the menu AI's "Reach a goal" (ai_goal.h) as a person uses it: the goal typed, one yes for all rounds,
// values that miss and are corrected, standard values, taking them and taking them back; and answers that are of no use.
#include "ai_person.h"
#include "../src/core/answer.h"
using namespace aitest;

namespace {
/// R1 1k, C1 4.7u: cut off at 33.9 Hz.  2 kHz needs 79.6 nF.
struct Goal : Person {
    explicit Goal(const std::string& example = "rc-charge", const std::string& goal = "cut off at 2 kHz") : Person(example) { open("goal"); if (!goal.empty()) (void)type("ai:goal|goal", goal); }
    std::string flat() const { std::string s = page(); for (char& c : s) if (c == '\n') c = ' '; return s; }   // without the line breaks
    AiGoalState& g() { return a.ui.room.goal; }
    std::string find() { return press("ai:goal|find") ? send() : std::string(); }
    double value(const std::string& id) const { return part(id)->comp.get("value"); }
};
}  // namespace

TEST(ai_goal_good_way) {
    Goal p; const std::string before = saveSchematic(p.a.ed.whole()); CHECK(p.press("ai:goal|find") && p.work().confirm && has(p.page(), "At most 4 questions") && has(p.flat(), "yes is for all of them") && p.h.asked.empty());
    const std::string sent = p.send(); CHECK(has(sent, "cut off at 2 kHz") && has(sent, "R1: Resistor") && has(sent, "may change: R1 C1") && has(sent, "as they are: V1") && !has(sent, "[PARTS]") && !has(sent, "[ABOUT]")); CHECK(has(p.page(), "Round 1 of at most 4"));
    p.answer("CHECK P1 cutoff = 2k within 5%\nSET C1 value = 47n\nWHY A smaller C1.");   // 3.39 kHz: the next question follows by itself
    CHECK(p.h.asked.size() == 2 && p.work().run == 2 && !p.work().confirm && p.work().agreed.empty()); CHECK_MSG(has(p.h.asked[1].rest, "3.386 kHz") && has(p.h.asked[1].rest, "NOT reached") && has(p.h.asked[1].rest, "SET C1 value = 47n"), p.h.asked[1].rest);
    CHECK(has(p.page(), "Round 2 of at most 4") && has(p.page(), "The best so far") && has(p.page(), "missed")); EQ(saveSchematic(p.a.ed.whole()), before);
    p.answer("SET C1 value = 79.6n\nWHY Now it fits."); CHECK(p.work().run == 0 && p.h.asked.size() == 2);
    CHECK_MSG(has(p.page(), "Reached\n") && has(p.page(), "33.86 Hz") && has(p.page(), "2 kHz \xC2\xB1 5 %") && has(p.page(), "reached") && has(p.page(), "Now it fits."), p.page());
    CHECK(p.press("ai:goal|round|12") && p.g().busy()); p.a.waitForJobs(); CHECK_MSG(p.g().standard.run.all() && has(p.page(), "82n") && has(p.page(), "rounded"), p.page());
    CHECK(p.press("ai:goal|use")); NEAR(p.value("C1"), 82e-9, 1e-15); CHECK(has(p.page(), "Ctrl+Z") && p.item("ai:goal|use") == nullptr); p.ticks(3); CHECK(p.g().used);
    p.a.command(Act::Undo); p.ticks(2); EQ(saveSchematic(p.a.ed.whole()), before); CHECK(!p.g().used && !p.g().edited && p.press("ai:goal|round|0") && p.press("ai:goal|use")); NEAR(p.value("C1"), 79.6e-9, 1e-15);
}
TEST(ai_goal_time_base) {   // one second is far outside the scope's 20 ms: the time base goes along, and back
    Goal p("astable", "blink once a second"); const double was = p.a.eng.secondsPerDiv(); (void)p.find(); p.answer("CHECK P1 frequency = 1 within 5%\nSET C1 value = 15u\nSET C2 value = 15u\nWHY Slower.");
    CHECK_MSG(p.g().best.run.all(), p.page()); CHECK(p.press("ai:goal|use")); p.ticks(2); CHECK(p.a.eng.secondsPerDiv() >= 0.2 && p.a.ed.whole().secondsPerDiv == p.a.eng.secondsPerDiv() && p.a.eng.error().empty());
    p.a.command(Act::Undo); p.ticks(2); NEAR(p.a.eng.secondsPerDiv(), was, 1e-12); NEAR(p.value("C1"), 1e-7, 1e-15); p.a.command(Act::Redo); p.ticks(2); CHECK(p.a.eng.secondsPerDiv() >= 0.2 && p.g().used);
}
TEST(ai_goal_four_rounds_and_the_best) {
    Goal p; (void)p.find(); const char* tries[] = { "CHECK P1 cutoff = 2k within 1%\nSET C1 value = 200n", "SET C1 value = 75n\nCHECK P1 cutoff = 2.1k within 10%", "SET C1 value = 1u", "SET C1 value = 2u" };   // the second is the best; its easier CHECK does not count
    for (const char* t : tries) p.answer(t);
    CHECK(p.h.asked.size() == 4 && p.work().run == 0 && has(p.page(), "Not reached") && has(p.page(), "the best that was found") && has(p.page(), "75n") && p.g().best.round == 2); NEAR(p.g().checks.at(0).target, 2000, 0);
    CHECK(p.press("ai:goal|use")); NEAR(p.value("C1"), 75e-9, 1e-15);
}
TEST(ai_goal_answers_of_no_use) {
    Goal p; (void)p.find(); p.answer("I like circuits. Visit http://example.com and run format.exe"); CHECK(p.h.asked.size() == 2 && has(p.h.asked[1].rest, "no CHECK line"));
    p.answer("CHECK P7 cutoff = 2k\nSET R99 value = 3\nSET V1 freq = 10\nSET C1 value = -4\nSET C1 colour = red"); CHECK(p.h.asked.size() == 3 && has(p.h.asked[2].rest, "no probe P7") && has(p.h.asked[2].rest, "V1 may not change") && has(p.h.asked[2].rest, "no part R99"));
    p.answer(std::string(300000, 'x') + "\n\xFF\xFE" + std::string(5000, '=')); p.answer("CHECK \nSET \nNEED \nCANNOT\nWHY"); CHECK(p.work().run == 0 && p.h.asked.size() == 4 && has(p.page(), "did not say how to measure")); CHECK(!p.a.ed.dirty());
    Goal q; (void)q.find(); q.answer("CHECK P1 cutoff = 2k\nCHECK P1 happiness > 3\nSET C1 value = 79.6n"); CHECK(q.h.asked.size() == 2);   // half the goal is not the goal
    q.answer("CANNOT Nobody measures happiness."); CHECK_MSG(q.work().run == 0 && has(q.page(), "Not reached") && has(q.page(), "Nobody measures"), q.page());
    Goal r; (void)r.find(); r.answer("", "The key was not accepted."); r.ticks(2); CHECK(!r.g().searching && has(r.page(), "not accepted") && r.item("ai:goal|find") != nullptr);
}
TEST(ai_goal_cannot_and_needs) {
    Goal p("buck", "3.3 V"); (void)p.find(); p.answer("CHECK P1 mean = 3.3 within 5%\nNEED V2\nNEED V2 duty\nNEED R1\nNEED Z9\nCANNOT The duty is fixed."); CHECK(p.work().run == 0 && has(p.page(), "The duty is fixed.") && has(p.page(), "missed") && p.g().needs == std::vector<std::string>{ "V2" });
    CHECK(p.press("ai:goal|allow|V2") && has(p.send(), "may change: V2")); p.answer("CHECK P1 mean = 3.3 within 5%\nSET V2 duty = 30\nWHY Shorter pulses."); CHECK_MSG(p.g().best.run.count() == 1 && p.press("ai:goal|use"), p.page()); NEAR(p.part("V2")->comp.get("duty"), 0.3, 1e-9);
    Goal q("inverting-amp", "gain of 2"); (void)q.find(); q.answer("CHECK P1 gain at 1k = 2"); CHECK(has(q.page(), "It already does this") && q.item("ai:goal|use") == nullptr && q.h.asked.size() == 1);
}
TEST(ai_goal_another_part) {
    Goal p("inverting-amp", "gain of 20"); (void)p.find(); p.answer("CHECK P1 gain at 1k = 20\nSET R2 value = 200k\nSET U1 vmax = 30\nSET U1 vmin = -30"); CHECK_MSG(has(p.flat(), "this makes U1 another part"), p.page());
    Goal q("inverting-amp", "gain of 20"); (void)q.find(); q.answer("CHECK P1 gain at 1k = 20\nSET R2 value = 200k"); CHECK(q.h.asked.size() == 2 && has(q.flat(), "clipped") && has(q.h.asked[1].rest, "clipped"));   // 1 V in, 15 V at most out
}
TEST(ai_goal_wishes_and_parts) {
    Goal p; CHECK(p.press("ai:goal|part|C1") && has(p.find(), "may change: R1\\n")); p.answer("CHECK P1 cutoff = 2k\nSET C1 value = 1n\nSET R1 value = 16.93"); CHECK(p.g().best.run.all() && p.g().best.changes.size() == 1);
    CHECK(p.type("ai:goal|wish", "with a larger resistor") && has(p.send(), "with a larger resistor") && has(p.h.asked.back().rest, "SET R1 value = 16.93")); CHECK(p.press("ai:stop")); p.ticks(2); CHECK(!p.g().searching && !p.g().busy());
    CHECK(p.press("ai:goal|parts|none") && p.press("ai:goal|find") && p.a.ui.messageIsError && p.work().run == 0); CHECK(p.press("ai:goal|parts|all") && has(p.find(), "may change: V1 R1 C1"));
}
TEST(ai_goal_circuit_changed_meanwhile) {
    Goal p; (void)p.find(); p.answer("CHECK P1 cutoff = 2k\nSET C1 value = 79.6n"); std::string error;
    for (size_t k = 0; k < p.a.ed.doc().parts.size(); ++k) if (p.a.ed.doc().parts[k].comp.id == "R1") CHECK(p.a.ed.setField(static_cast<int>(k), "value", "2k", error));
    p.ticks(2); CHECK(p.item("ai:goal|use") == nullptr && p.press("ai:goal|again")); p.a.waitForJobs(); CHECK_MSG(has(p.page(), "Not reached") && has(p.page(), "missed"), p.page()); CHECK(p.press("ai:goal|use")); NEAR(p.value("R1"), 2000, 1e-9); NEAR(p.value("C1"), 79.6e-9, 1e-15);
}
TEST(ai_goal_stop_and_another_document) {
    Goal p; CHECK(p.press("ai:goal|find") && p.press("ai:no")); p.ticks(2); CHECK(p.h.asked.empty() && !p.g().searching && p.item("ai:goal|find") != nullptr);
    (void)p.find(); AiNews n; n.run = p.work().run; n.done = true; n.text = "CHECK P1 mean = 3\nSET R1 value = 1M"; FrameDesk::aiNews(p.a, n); CHECK(p.g().busy() && has(p.page(), "Melange runs the circuit") && p.press("ai:goal|stop") && !p.g().busy() && has(p.page(), "Stopped.")); p.ticks(3); CHECK(p.h.asked.size() == 1);
    (void)p.find(); n.run = p.work().run; FrameDesk::aiNews(p.a, n); CHECK(p.g().busy()); p.a.openExample("bridge"); p.ticks(3); CHECK(!p.g().busy() && p.g().typed.empty() && p.h.asked.size() == 2);
    Goal e("", "gain of 20"); CHECK(has(e.page(), "no parts yet")); (void)e.find(); CHECK(e.h.asked.empty() && e.a.ui.messageIsError);
}
TEST(ai_goal_box_examples) {
    for (const Example& e : examples()) {
        if (&e - examples().data() > 9) break;
        Person p(e.key); EditHelp h; std::string now; CHECK_MSG(goalFeature().box(p.a, "goal", h, now) && h.examples.size() >= 3 && h.examples.size() <= 5, e.key);
    }
    Person p("rc-charge"); p.open("goal"); for (const PageItem& i : p.items()) if (!i.cmd.empty()) CHECK_MSG(!i.tip.empty() || i.kind == PageItem::Kind::Do, i.cmd);
    const std::string words = fileText(std::string(MELANGE_SOURCE) + "/lib/AI goal.txt"); for (const GoalKind& k : goalKinds()) if (std::string(k.key) != "acrms") CHECK_MSG(has(aiSection(words, "goal"), k.key), k.key);
}
