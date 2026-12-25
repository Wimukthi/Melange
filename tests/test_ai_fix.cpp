// tests/test_ai_fix.cpp - the menu AI's "Fix a problem" (ai_fix.h) as a person uses it: circuits broken in many ways with
// answers a real AI gave, the second question that Melange sends by itself, refusing, undo, and answers that are nonsense.
#include "ai_fix_circuits.h"
#include "ai_person.h"
#include <filesystem>
using namespace aitest;

namespace {
const Broken& broken(const std::string& what) { for (const Broken& b : kBroken) if (what == b.what) return b; return kBroken[0]; }
void put(Person& p, const char* ohm) {   // opened as a file
    const std::filesystem::path f = std::filesystem::temp_directory_path() / "melange-ai-fix-test.ohm";
    { std::ofstream out(f, std::ios::binary); out << ohm; }
    CHECK(p.a.load(f.string())); std::error_code e; std::filesystem::remove(f, e); p.ticks(80);
}
/// Opens the page, says what is wrong if Melange does not see it, and asks.  The question sent, "" for none.
std::string asks(Person& p, const std::string& says) {
    p.open("fix");
    if (!says.empty()) { (void)p.press("ai:fix|pick|other"); CHECK(p.type("ai:fix|say", says)); }
    return p.press("ai:fix|ask") ? p.send() : std::string();
}
std::string drawing(Person& p) { return saveSchematic(p.a.ed.whole()); }
AiFixState& fix(Person& p) { return p.a.ui.room.fix; }
}  // namespace

TEST(ai_fix_repairs_what_is_broken) {
    for (const Broken& b : kBroken) {
        Person p; put(p, b.ohm); const std::string before = drawing(p);
        p.open("fix"); CHECK_MSG(b.says[0] != 0 || !fix(p).now.empty(), b.what);
        const std::string sent = asks(p, b.says); CHECK_MSG(has(sent, "Its nets") && has(sent, b.says[0] != 0 ? "In the person's words" : "Melange reports"), b.what);
        p.answer(std::string("The cause is found.\n1. Do this.\n") + b.answer);
        const std::string page = p.page();
        CHECK_MSG(has(page, b.says[0] != 0 ? "runs without a problem" : "It works: the problem is gone.") && has(page, "After: P1") && !has(page, "Left out"), std::string(b.what) + ": " + page);
        CHECK_MSG(p.h.asked.size() == 1 && fix(p).shown()->trial->cured && fix(p).shown()->trial->changed, b.what); EQ(drawing(p), before);
        CHECK_MSG(p.press("ai:fix|make") && has(p.page(), "The repair is made") && drawing(p) != before, b.what); p.ticks(80);
        if (b.says[0] == 0) CHECK_MSG(fix(p).now.empty(), std::string(b.what) + ": " + (fix(p).now.empty() ? "" : fix(p).now[0].text));
        p.a.command(Act::Undo); EQ(drawing(p), before); p.ticks(2); CHECK_MSG(p.item("ai:fix|make") != nullptr, b.what);
        p.a.command(Act::Redo); p.ticks(2); CHECK_MSG(has(p.page(), "The repair is made"), b.what);
    }
}
TEST(ai_fix_choices) {
    Person p; put(p, broken("twoFaults").ohm); p.open("fix");
    CHECK(has(p.page(), "Something else is wrong") && p.item("page:edit|ai:fix|say") == nullptr && p.item("ai:fix|ask")->enabled);
    CHECK(p.press("ai:fix|pick|other") && p.item("page:edit|ai:fix|say") != nullptr && !p.item("ai:fix|ask")->enabled);
    CHECK(p.type("ai:fix|say", "  the lamp\nis dark ") && p.item("ai:fix|ask")->enabled); EQ(fix(p).typed, "the lamp is dark");
    CHECK(p.press("ai:fix|ask") && p.work().confirm && p.h.asked.empty() && has(p.page(), "a second one only if")); CHECK(p.press("ai:no") && p.h.asked.empty() && p.item("ai:fix|ask") != nullptr);
    EditHelp help; std::string now; CHECK(fixFeature().box(p.a, "say", help, now) && help.examples.size() >= 3 && help.examples.size() <= 5 && !fixFeature().box(p.a, "x", help, now));
    for (const PageItem& it : p.items()) if (!it.cmd.empty() && it.cmd.rfind("ai:fix|", 0) == 0 && !it.note.empty()) CHECK_MSG(it.text.size() + it.note.size() <= 46, it.text);
    p.type("ai:fix|say", std::string(9000, 'x')); CHECK(fix(p).typed.size() == 1500);
}
TEST(ai_fix_asks_once_more_by_itself) {
    Person p; const Broken& b = broken("wrongValue"); put(p, b.ohm); const std::string before = drawing(p);
    p.open("fix"); put(p, broken("floating").ohm); const std::string start = drawing(p); CHECK(start != before);
    asks(p, ""); const std::string agreed = p.work().agreed;
    p.answer("The source is wrong.\nSET V1 amplitude = 1");
    CHECK(p.h.asked.size() == 2 && p.work().run != 0 && !p.work().confirm && has(p.page(), "asked once more")); EQ(p.work().agreed, agreed);
    CHECK_MSG(has(p.h.asked[1].rest, "Still wrong: ") && has(p.h.asked[1].rest, "\"role\":\"assistant\""), p.h.asked[1].rest.substr(p.h.asked[1].rest.size() > 900 ? p.h.asked[1].rest.size() - 900 : 0));
    p.answer("The wire is missing.\nCONNECT R1.b to C1.a"); CHECK_MSG(p.h.asked.size() == 2 && has(p.page(), "It works") && has(p.page(), "better of its two") && p.press("ai:fix|make"), p.page());
    // both fail: it says so, and no third question
    Person q; put(q, broken("floating").ohm); asks(q, ""); q.answer("SET V1 amplitude = 1"); q.answer("SET V1 amplitude = 2");
    CHECK(q.h.asked.size() == 2 && q.work().run == 0 && has(q.page(), "Still there: ") && q.item("ai:fix|make") != nullptr && has(q.page(), "Make it anyway")); CHECK(!fix(q).shown()->trial->cured);
    // the second one is worse: the first is shown
    Person r; put(r, broken("floating").ohm); asks(r, ""); r.answer("SET V1 amplitude = 1"); r.answer("REMOVE GND1\nDISCONNECT V1.a"); CHECK_MSG(r.h.asked.size() == 2 && fix(r).best == 0, r.page());
    // the second question fails: the first repair stays to be seen
    Person s; put(s, broken("floating").ohm); asks(s, ""); s.answer("SET V1 amplitude = 1"); s.answer("", "The service is busy."); CHECK(has(s.page(), "busy") || has(s.page(), "Still there: ")); CHECK(s.work().run == 0);
}
TEST(ai_fix_second_question_only_to_the_same_service) {
    Person p; put(p, broken("floating").ohm); asks(p, ""); p.a.ui.prefs.aiAddress = "https://elsewhere.example.com/v1/chat/completions";
    p.answer("SET V1 amplitude = 1"); CHECK(p.h.asked.size() == 1 && !p.work().confirm && p.work().run == 0 && has(p.page(), "Still there: "));
}
TEST(ai_fix_think_again) {
    Person p; const Broken& b = broken("wrongValue"); put(p, b.ohm); asks(p, b.says); p.answer("Try this.\nSET R1 value = 9k");
    CHECK(p.item("ai:fix|again") != nullptr && p.press("ai:fix|again")); const std::string sent = p.send();
    CHECK(p.h.asked.size() == 2 && has(sent, "does not want this repair") && has(sent, "Reading with your repair: P1"));
    p.answer(std::string("Now I see.\n") + b.answer); CHECK(!has(p.page(), "better of its two") && has(p.page(), "Now I see.") && p.press("ai:fix|make")); NEAR(p.part("R2")->comp.get("value"), 20e3, 1);
    CHECK(p.press("ai:fix|new") && p.item("ai:fix|ask") != nullptr && !has(p.page(), "Now I see."));
}
TEST(ai_fix_nothing_wrong) {
    Person p("rc-charge"); const std::string before = drawing(p); asks(p, "Is it right?"); p.answer("Nothing is wrong: the capacitor charges slowly.");
    CHECK(has(p.page(), "No repair") && has(p.page(), "Nothing is wrong") && p.item("ai:fix|make") == nullptr && p.item("ai:fix|where") == nullptr && p.h.asked.size() == 1); EQ(drawing(p), before);
}
TEST(ai_fix_nonsense) {
    std::string many; for (int k = 0; k < 3000; ++k) many += "ADD R 1k between R1.a and NEW" + std::to_string(k) + "\n";
    const std::string bad[] = { "\xFF\xFE\x01\x02", std::string(300000, 'A'), many, "CONNECT\nADD\nSET\nREMOVE\nSWAP\nPROBE\nGROUND\nINSERT", "SET R1 value = 1e999\nSET C1 value = nan", "ADD R 0 between R1.a and R1.a",
                                "REMOVE R99\nCONNECT Z1.q to Y7.w", "REMOVE V1\nREMOVE R1\nREMOVE C1\nREMOVE GND1", "GROUND V1.a\nGROUND V1.b", "SET R1 value = C:\\Windows\\win.ini\nADD ../../x 3 between R1.a and 0", "<script>open('https://example.com')</script>\nSET V1 offset = {{SECTION}}[PROBLEM]" };
    { Person p("rc-charge"); asks(p, "It is wrong"); p.answer(""); CHECK(has(p.page(), "answered nothing") && p.item("ai:fix|ask")->enabled); }
    for (const std::string& t : bad) {
        Person p("rc-charge"); const std::string before = drawing(p); asks(p, "It is wrong"); p.answer(t); if (p.work().run != 0) p.answer(t);
        CHECK(p.h.asked.size() <= 2 && p.work().run == 0 && !fix(p).job.valid()); EQ(drawing(p), before); CHECK_MSG(p.page().size() < 20000 && has(p.page(), "What the AI says"), p.page().substr(0, 900));
        (void)p.press("ai:fix|where"); (void)p.press("ai:fix|make"); p.ticks(20); p.a.command(Act::Undo);
        CHECK_MSG(drawing(p) == before || p.a.ed.doc().parts.size() > 1, t.substr(0, 60));
    }
}
TEST(ai_fix_changed_meanwhile) {
    Person p; const Broken& b = broken("wrongValue"); put(p, b.ohm); asks(p, b.says);
    p.a.ed.selectAll(); p.a.key(App::kDelete, {}, false); p.ticks(2); p.answer(b.answer);
    CHECK_MSG(has(p.page(), "The circuit has changed") && p.item("ai:fix|make") == nullptr && p.h.asked.size() == 1, p.page());
    FrameDesk::run(p.a, "ai:fix|make", 0, 0); CHECK(p.part("R2") == nullptr);
    p.a.command(Act::Undo); p.ticks(2); CHECK(p.item("ai:fix|make") != nullptr);
    // another document: nothing of the old answer is left
    p.a.openExample("rc-charge"); p.ticks(2); p.open("fix"); CHECK(fix(p).plan == nullptr && fix(p).answers.empty() && p.item("ai:fix|make") == nullptr);
    Person q; put(q, b.ohm); asks(q, b.says); const int run = q.work().run; q.a.openExample("rc-charge"); const std::string before = drawing(q);
    AiNews late; late.run = run; late.done = true; late.text = b.answer; FrameDesk::aiNews(q.a, late); q.a.waitForJobs(); q.ticks(3); EQ(drawing(q), before); CHECK(fix(q).answers.empty());
}
TEST(ai_fix_empty_and_stop) {
    Person p; p.open("fix"); CHECK(has(p.page(), "empty") && p.item("ai:fix|ask") == nullptr);
    for (const char* c : { "ask", "again", "make", "where", "row|0", "row|-5", "row|99999999999", "pick|", "pick|nonsense", "", "x|y" }) FrameDesk::run(p.a, std::string("ai:fix|") + c, 0, 0);
    p.ticks(3); CHECK(p.h.asked.empty());
    Person q; put(q, broken("noGround").ohm); asks(q, ""); CHECK(q.press("ai:stop") && q.work().run == 0 && q.h.stops == 1); q.ticks(2);
    CHECK(q.item("ai:fix|ask") != nullptr && q.press("ai:fix|ask")); q.send(); CHECK(q.h.asked.size() == 2); q.answer("GROUND V1.b"); CHECK(has(q.page(), "It works") && q.h.asked.size() == 2);
}
TEST(ai_fix_show_where) {
    Person p; const Broken& b = broken("noFeedback"); put(p, b.ohm); asks(p, b.says); p.answer(b.answer); p.a.ui.originX += 4000;
    CHECK(p.press("ai:fix|where") && p.a.ed.selectedParts().size() == 1 && p.a.ed.doc().parts[static_cast<size_t>(p.a.ed.selectedParts()[0])].comp.id == "U1");
    const Part* u = p.part("U1"); const Rc c = p.a.layout().canvas; CHECK(c.has(p.a.ui.sx(u->pos.x), p.a.ui.sy(u->pos.y)));
    p.a.key(App::kEscape, {}, false); p.ticks(1); CHECK_MSG(p.a.ed.selectedParts().empty() && p.a.ui.topic == "ai:fix" && p.item("ai:fix|make") != nullptr, p.a.ui.topic);
    CHECK(p.press("ai:fix|make") && p.press("ai:fix|where") && p.a.ed.selectedParts().size() == 2);
}
TEST(ai_fix_from_a_message) {
    Person p; put(p, broken("floating").ohm); p.a.showTab(Tab::Messages); p.ticks(1);
    const Button* row = nullptr; for (const Button& b : p.a.layout().buttons) if (b.act == Act::PickMessage && b.kind == "warning") row = &b;
    CHECK(row != nullptr); if (row == nullptr) return;
    const float x = (row->r.x0 + row->r.x1) / 2, y = (row->r.y0 + row->r.y1) / 2;
    p.a.mouseDown(MouseButton::Right, x, y, {}); p.a.mouseUp(MouseButton::Right, x, y, {}); CHECK(p.a.ui.menu.items.size() == 1 && has(p.a.ui.menu.items[0].cmd, "ai:fix|row|"));
    const std::string cmd = p.a.ui.menu.items.empty() ? "" : p.a.ui.menu.items[0].cmd; FrameDesk::run(p.a, cmd, 0, 0);
    CHECK(p.a.ui.topic == "ai:fix" && p.item("ai:fix|ask") != nullptr && p.item("ai:fix|ask")->enabled);
    p.a.ui.prefs.aiProvider.clear(); p.a.ui.menu = {}; p.a.mouseDown(MouseButton::Right, x, y, {}); CHECK(p.a.ui.menu.items.empty());
}
TEST(ai_fix_in_the_overrated_world) {   // Real mode: the trial is Real too, and burning there is seen
    Person p; const Broken& b = broken("overRating"); put(p, b.ohm); CHECK(p.a.ed.whole().real); asks(p, ""); p.answer("SET R1 value = 40");
    CHECK_MSG(p.h.asked.size() == 2 && has(p.h.asked[1].rest, "Still wrong: "), p.page()); p.answer(b.answer); CHECK(has(p.page(), "It works") && has(p.page(), "Gone: D1"));
}
