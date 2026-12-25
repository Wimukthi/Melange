// tests/test_ai_work.cpp - what the features of the menu AI share (ai_work.h): the yes before anything is sent, stopping,
// answers that come too late, the circuit in words, changes of values as one undo step, a trial in the background.
#include "ai_person.h"
#include "../src/core/answer.h"
#include "../src/core/sch_deck.h"
using namespace aitest;

TEST(ai_work_not_set_up) {
    Person p("rc-charge"); p.a.ui.prefs.aiProvider.clear();
    CHECK(!aiThere(p.a.ui));
    for (const AiFeature& f : aiFeatures()) { p.open(f.key); CHECK_MSG(has(p.page(), "Set up an AI") && has(p.page(), f.title), f.key); }
    CHECK(!aiStart(p.a, "ask", { "hello" }) && p.a.ui.messageIsError && p.h.asked.empty());
    CHECK(p.press("ai:settings") && p.a.ui.settings.open);
    p.a.key(App::kEscape, {}, false); p.a.ui.prefs.aiProvider = "DeepSeek"; p.a.ui.ai.keyKept = false; p.open("ask"); CHECK(has(p.page(), "key"));
}
TEST(ai_work_asks_before_it_sends) {
    Person p("rc-charge"); p.open("ask");
    CHECK(aiStart(p.a, "ask", { "hello there" }) && p.work().confirm && p.h.asked.empty() && has(p.page(), "api.deepseek.com"));
    CHECK(p.press("ai:no") && !p.work().confirm && p.h.asked.empty());
    CHECK(aiStart(p.a, "ask", { "one", "two", "three" }) && p.press("ai:always") && p.h.asked.size() == 1 && p.work().run == 1);
    CHECK(has(p.h.asked[0].rest, "{\"role\":\"user\",\"content\":\"one\"},{\"role\":\"assistant\",\"content\":\"two\"},{\"role\":\"user\",\"content\":\"three\"}"));
    CHECK(!aiStart(p.a, "goal", { "x" }) && p.a.ui.messageIsError);   // one at a time
    CHECK(p.press("ai:stop") && p.work().run == 0 && p.h.stops == 1 && has(p.page(), "may still charge"));
    AiNews late; late.run = 1; late.done = true; late.text = "too late"; FrameDesk::aiNews(p.a, late); CHECK(!has(p.page(), "too late"));
    CHECK(aiStart(p.a, "ask", { "again" }) && p.h.asked.size() == 2);   // agreed: at once
    p.answer("", "The key was not accepted."); CHECK(has(p.page(), "not accepted") && p.work().run == 0);
    p.a.ui.prefs.aiAddress = "https://elsewhere.example.com/v1/chat/completions"; CHECK(aiStart(p.a, "ask", { "x" }) && p.work().confirm);   // another host: asked again
    p.press("ai:no"); p.a.ui.prefs.aiProvider = "This PC: llama.cpp"; p.a.ui.prefs.aiAddress.clear(); CHECK(aiStart(p.a, "ask", { "x" }) && p.h.asked.size() == 3);   // nothing leaves the computer
    p.a.openExample("bridge"); CHECK(p.work().run == 0 && !p.work().confirm);
}
TEST(ai_work_circuit_in_words) {
    Person p("rc-charge"); const std::string w = aiCircuit(p.a);
    CHECK_MSG(has(w, "R1: Resistor; pins ") && has(w, "value (Resistance) = ") && has(w, "P1") && has(w, "Voltages at this moment"), w);
    for (const Example& e : examples()) { Person q(e.key); CHECK_MSG(aiCircuit(q.a).size() > 100 && !has(aiCircuit(q.a), "E:\\"), e.key); if (&e - examples().data() > 12) break; }
}
TEST(ai_work_changes) {
    Person p("rc-charge"); const std::string before = saveSchematic(p.a.ed.whole());
    std::vector<AiChange> c = aiChanges("Make it slower:\n```\nSET R1 value = 47k\n- SET C1 Capacitance = 2.2u F\nSET R99 value = 1\nSET R1 colour = red\nSET R1 value = lots\n```\nThat is all.");
    CHECK(c.size() == 5); const Schematic s = aiChanged(p.a.ed, c);
    CHECK_MSG(c[0].error.empty() && c[1].error.empty() && c[1].field == "value" && !c[2].error.empty() && !c[3].error.empty() && !c[4].error.empty(), c[0].error + "|" + c[1].error);
    EQ(c[0].value, "47k"); CHECK(!c[0].was.empty()); EQ(saveSchematic(p.a.ed.whole()), before);
    aiAdopt(p.a, s, "done"); NEAR(p.part("R1")->comp.get("value"), 47e3, 1e-6); NEAR(p.part("C1")->comp.get("value"), 2.2e-6, 1e-15);
    p.a.command(Act::Undo); EQ(saveSchematic(p.a.ed.whole()), before); p.a.command(Act::Redo); NEAR(p.part("R1")->comp.get("value"), 47e3, 1e-6);
    EQ(aiProse("Do this:\nSET R1 value = 3\nThen look."), "Do this:\nThen look.");
}
TEST(ai_work_trial) {
    Person p("rc-charge"); Job<AiTrial> j = aiTryLater(p.a, p.a.ed.whole()); j.wait();
    CHECK(j.ok() && j.result().error.empty() && !j.result().readings.empty() && j.result().seconds > 0); CHECK(has(aiReadingText(j.result().readings[0]), "P1"));
    Schematic none; CHECK(!aiTry(none, nullptr).error.empty() || aiTry(none, nullptr).readings.empty());
}
TEST(ai_work_words) {
    Person p; const std::string about = aiSection(fileText(std::string(MELANGE_SOURCE) + "/lib/AI about.txt"), "about"); CHECK(about.size() > 200);
    EQ(aiWords(p.a, "nothing", "x"), ""); CHECK(p.a.ui.messageIsError);
}
TEST(ai_work_netlist_reads_no_files) {   // an AI's netlist is a stranger's
    const KicadImport k = importNetlistText("* divider\nV1 in 0 10\nR1 in out 1k\nR2 out 0 1k\n.include C:\\Windows\\win.ini\n.lib other.lib\n.end\n", "", "AI", standardLibrary());
    CHECK(k.parts == 3 && k.schematic.title == "divider");
}
