// tests/test_ai_tip.cpp - "Teach Melange a tip" and the assistant's "Ask the AI": a drafted rule is read, tried on the
// examples and on the sheet, told back when it is wrong, and kept only by a click.  Nothing is sent.
#include "../src/app/ai_tip.h"
#include "../src/app/ai_write.h"
#include "../src/app/assist.h"
#include "../src/core/answer.h"
#include "ai_person.h"

using namespace ohm;
using aitest::has;
using aitest::Person;

namespace {
std::string rules() { return aitest::fileText(std::string(MELANGE_SOURCE) + "/lib/Hints.txt"); }
std::string words(const std::string& section) { return aiSection(aitest::fileText(std::string(MELANGE_SOURCE) + "/lib/AI tip.txt"), section); }
/// 12 V, 100 ohm, an LED: about 100 mA.
Schematic led() {
    std::string error;
    Schematic s = assistBlock({ "V 0 2 1 12", "R 2 0 0 100", "D 6 0 0 LED-RED", "GROUND 0 4", "GROUND 8 0" }, false, standardLibrary(), error);
    CHECK_MSG(error.empty(), error);
    s.dt = 1e-6; s.secondsPerDiv = 1e-3;
    return s;
}
AiTipCheck check(const std::string& text) { return aiTipCheck(text, rules(), standardLibrary(), led(), "", {}); }
}  // namespace

TEST(tip_words_hold_rules_that_work) {
    const std::string first = words("first");
    CHECK(has(first, "[LANGUAGE]") && has(first, "[CIRCUIT]") && has(first, "[WISH]") && has(words("again"), "[PROBLEM]") && has(words("change"), "[WISH]"));
    const std::string language = aiTipLanguage(rules());
    CHECK(has(language, "do: INSERT R") && has(language, "kind: LED") && !has(language, "[no-ground]"));
    const AiWritten w = aiWritten(first.substr(0, first.find("How to think")));
    CHECK(w.texts.size() == 3);
    for (const std::string& t : w.texts) { const AiTipCheck c = check(t); CHECK_MSG(c.problem.empty(), t.substr(0, 30) + ": " + c.problem); }
}

TEST(tip_check_refuses_what_is_wrong) {
    const std::string good = "name: N\nfind: LED d(a k)\nabout d: {d} shines\nwhy: Because.\n";
    CHECK_MSG(check("[my-tip]\n" + good).problem.empty(), check("[my-tip]\n" + good).problem);
    CHECK(has(check("[divider]\n" + good).problem, "already"));
    CHECK(has(check("[My tip]\n" + good).problem, "small letters"));
    CHECK(has(check("[../../x]\n" + good).problem, "small letters"));
    CHECK(has(check("[a]\n" + good + "[b]\n" + good).problem, "more than one"));
    CHECK(has(check(good).problem, "") && !check(good).problem.empty());
    CHECK(!check("[a]\nname: N\nfind: WHEEL d(a k)\nabout d: x\nwhy: y\n").problem.empty());
    CHECK(has(check("[a]\nname: N\nfind: LED d(a k)\nabout d: x\n").problem, "why"));
    CHECK(has(check("kind: LED = R\n[a]\n" + good).problem, "kinds"));
    CHECK(has(check("[a]\nname: N\nfind: R r(a b)\nadvice: {r} is a resistor\nwhy: y\n").problem, "example"));   // marks good circuits
    CHECK(has(check("[a]\nname: N\nfind: R r(p j), LED d(j 0)\nwhen: r.value <= 100\nwhen: dc(p) == 12\nadvice d: too much\nwhy: y\nmeasure: i(d) current\nfix: More\ndo: SET {r} value = 90\n").problem, "does not help"));
}

TEST(tip_drafted_mended_and_kept) {
    Person p;
    aiAdopt(p.a, led(), "");
    p.ticks(3);
    p.open("tip");
    CHECK(!p.press("ai:tip|go"));   // nothing to ask yet
    CHECK(p.type("ai:tip|wish", "warn when an LED gets more than 20 mA"));
    CHECK(p.press("ai:tip|go"));
    CHECK(p.h.asked.empty() && p.work().confirm);   // the yes first
    const std::string sent = p.send();
    CHECK(has(sent, "more than 20 mA") && has(sent, "LED-RED") && has(sent, "kind: LED"));
    p.answer("```\n[any]\nname: N\nfind: R r(a b)\nadvice: {r} is there\nwhy: y\n```\nHere.");
    CHECK(p.h.asked.size() == 2 && has(p.h.asked.back().rest, "does not work"));   // told back by itself
    p.answer(words("first").substr(words("first").find("```"), words("first").find("An explanation:") - words("first").find("```")) + "\nIt appears for LEDs.");
    CHECK_MSG(has(p.page(), "What Melange found") && has(p.page(), "tested: current through D1"), p.page());
    CHECK(p.h.tips.empty());   // not before the click
    CHECK(p.press("ai:tip|keep"));
    CHECK(has(p.h.tips, "[led-over-current]"));
    CHECK(!p.press("ai:tip|keep"));
    p.a.waitForJobs();
    CHECK(p.a.ui.assist.book->rule("led-over-current") != nullptr);
    CHECK_MSG(p.a.ui.assist.markOf("D1") != nullptr && p.a.ui.assist.markOf("D1")->id.rfind("led-over-current", 0) == 0, "D1 has another mark");
}

TEST(tip_ask_the_ai_from_a_card) {
    Person p;
    aiAdopt(p.a, led(), "");
    p.a.waitForJobs();
    const AssistMark* m = p.a.ui.assist.markOf("D1");
    CHECK(m != nullptr);
    if (m == nullptr) return;
    const std::string says = m->text;
    FrameDesk::run(p.a, "hint:mark|D1", 0, 0);
    const auto row = [&](const std::string& cmd) { for (const auto& [r, w] : assistGeom(p.a.ui, p.a.ed).rows) if (w.cmd == cmd) return true; return false; };
    CHECK(row("hint:ask"));
    CHECK(p.h.asked.empty());
    FrameDesk::run(p.a, "hint:ask", 0, 0);
    CHECK(p.h.asked.empty() && p.work().confirm);   // the page asks before it sends
    CHECK(has(p.send(), says));
    p.a.ui.prefs.aiProvider.clear();   // no AI: no such row
    FrameDesk::run(p.a, "hint:about|R1", 0, 0);
    CHECK(p.a.ui.assist.card.open() && !row("hint:ask"));
}

/// The rule that docs/assistant.md shows can be copied as it stands, and explains a button with its pull-up.
TEST(tip_rule_of_the_guide_works) {
    const std::string page = aitest::fileText(std::string(MELANGE_SOURCE) + "/docs/assistant.md");
    const size_t at = page.find("```\n[");
    CHECK(at != std::string::npos);
    std::string error;
    const Schematic s = assistBlock({ "V -4 2 1 5", "R 0 2 1 10k", "Switch 0 6 1", "WIRE -4 0 0 0", "GROUND -4 4", "GROUND 0 8" }, false, standardLibrary(), error);
    CHECK_MSG(error.empty(), error);
    const AiTipCheck c = aiTipCheck(page.substr(at + 4, page.find("```", at + 4) - at - 4), rules(), standardLibrary(), s, "", {});
    std::string all;
    for (const std::string& l : c.lines) all += l + "\n";
    CHECK_MSG(c.problem.empty() && has(all, "R1 holds this wire at 5 V until S1 is pressed"), c.problem + all);
}
