// tests/test_ai_write.cpp - the menu AI's "Write it for me": every text its words teach goes through Melange's parsers, and
// a person's way from a wish to a formula, a program, an expression and a waveform in their place.
#include "ai_person.h"
#include "../src/core/answer.h"
#include "../src/core/sim_expr.h"
#include "../src/core/sim_mcu.h"
using namespace aitest;
using Kind = AiWriteKind;

namespace {
const std::string kRoot = MELANGE_SOURCE;
const AiNames kNames = { { "P1", "P1" }, { "P2", "P2" }, { "P3", "P3" }, { "in", "in" }, { "out", "out" }, { "gnd", "0" }, { "i:V1", "V1" } };
std::string fenced(const std::string& t, const std::string& after = "It does that.") { return "```\n" + t + "\n```\n" + after; }
struct Lab : Person {
    Lab() { CHECK_MSG(a.load(kRoot + "/tools/doc-shots/ai-write-lab.ohm"), a.ui.message); FrameDesk::aiReady(a); ticks(60); CHECK_MSG(a.eng.error().empty(), a.eng.error()); }
    AiWriteState& w() { return a.ui.room.write; }
    void select(const std::string& id) { for (size_t n = 0; n < a.ed.doc().parts.size(); ++n) if (a.ed.doc().parts[n].comp.id == id) a.ed.selectPart(static_cast<int>(n)); }
    void openFor(const std::string& id) { select(id); open("write"); }
    std::string wish(const std::string& text) { CHECK(type("ai:write|wish", text) && press("ai:write|go")); return send(); }
};
std::string replaced(std::string s, const std::string& a, const std::string& b) { for (size_t k; (k = s.find(a)) != std::string::npos;) s.replace(k, a.size(), b); return s; }
}  // namespace

TEST(ai_write_words_teach_only_what_reads) {
    const std::string file = fileText(kRoot + "/lib/AI write.txt");
    const char* sections[] = { "formula", "program", "expression", "waveform" }; const size_t least[] = { 5, 6, 6, 4 };
    for (int k = 0; k < 4; ++k) {
        const std::string s = aiSection(file, sections[k]); CHECK_MSG(has(s, "[WISH]") && has(s, "[HERE]") && has(s, "[CIRCUIT]"), sections[k]);
        const std::string examples = s.substr(s.find("\nExamples")); const size_t end = examples.find("\nAnswer in this form"); CHECK(end != std::string::npos);
        const AiWritten w = aiWritten(examples.substr(0, end)); CHECK_MSG(w.texts.size() >= least[k], sections[k]);
        for (std::string t : w.texts) { const std::string wrong = aiWriteProblem(static_cast<Kind>(k), t, kNames); CHECK_MSG(wrong.empty(), t + " -> " + wrong); }
    }
    // The functions it names are there, with that many values.
    for (int k = 0; k < 3; ++k) {
        const std::string s = aiSection(file, sections[k]); const size_t at = s.find("- Functions: ") + 13; std::string list = s.substr(at, s.find('\n', at) - at) + ","; int n = 0;
        for (size_t from = 0; from < list.size();) {
            const size_t close = list.find(')', from); if (close == std::string::npos) break;
            std::string f = list.substr(from, close + 1 - from); from = close + 3; ++n;
            const size_t open = f.find('('); std::string args = replaced(replaced(replaced(f.substr(open), "x", "1"), "y", "2"), "z", "3"); f = f.substr(0, open) + args;
            try { if (k == 1) sim::McuProgram("out1 = " + f); else sim::Expression e(f); } catch (const CircuitError& e) { CHECK_MSG(false, f + ": " + e.what()); }
        }
        CHECK(n > 15);
    }
}
TEST(ai_write_answers_taken_apart) {
    AiWritten w = aiWritten("Sure!\n```text\n  out1 = 1\n\tout2 = 0  \n```\nWATCH: 20 ms\n**It** is on.\n"); CHECK(w.texts.size() == 1 && w.says == "Sure!\n**It** is on."); EQ(w.texts[0], "  out1 = 1\n    out2 = 0"); NEAR(w.watch, 0.02, 1e-12);
    w = aiWritten("```\n0 0 1m 5\n```\nREPEAT\nUp and up."); CHECK(w.repeat && w.says == "Up and up."); CHECK(!aiWritten("```\n0 0 1 1\n```\nREPEAT: no").repeat);
    CHECK(aiWritten("CANNOT: there is no probe").cannot == "there is no probe" && aiWritten("CANNOT: there is no probe").texts.empty());
    w = aiWritten("```\nCANNOT: the input has no trace\n```\nPut a probe there."); CHECK(w.texts.empty() && w.cannot == "the input has no trace" && w.says == "Put a probe there.");
    CHECK(aiWritten("Use `P1` or better `P1 - P2`.").texts[0] == "P1 - P2"); CHECK(aiWritten("P1*2").texts[0] == "P1*2"); CHECK(aiWritten("").texts.empty() && aiWritten("```\n\n```").texts.empty());
    CHECK(aiWritten("```\nout1 = 1").texts[0] == "out1 = 1"); NEAR(aiWritten("WATCH 1e99").watch, 10, 1e-9); NEAR(aiWritten("WATCH nan").watch, 0, 0); NEAR(aiWritten("WATCH 50u").watch, 5e-5, 1e-12);
    std::string many; for (int k = 0; k < 500; ++k) many += "```\nx\n```\n"; CHECK(aiWritten(many).texts.size() <= 8); CHECK(aiWritten(std::string(500000, 'a')).says.size() < 1000);
}
TEST(ai_write_checks) {
    const auto wrong = [](Kind k, std::string t) { return aiWriteProblem(k, t, kNames); };
    std::string t = "M1 = P1 - P2;"; CHECK(aiWriteProblem(Kind::Formula, t, kNames).empty()); EQ(t, "P1 - P2");
    t = "V(out) = v(IN)\n * 2 + i(v1) + V(GND)"; CHECK_MSG(aiWriteProblem(Kind::Expression, t, kNames).empty(), t); EQ(t, "V(in)  * 2 + I(V1) + V(0)");
    t = "P1 == P2 ? 1 : 0"; CHECK(aiWriteProblem(Kind::Formula, t, kNames).empty() && t == "P1 == P2 ? 1 : 0");
    CHECK(has(wrong(Kind::Formula, "P9 * 2"), "p9") && has(wrong(Kind::Expression, "V(nowhere)"), "no net nowhere") && has(wrong(Kind::Expression, "I(R7)"), "R7") && !wrong(Kind::Expression, "integral(V(in))").empty());
    CHECK(has(wrong(Kind::Formula, "P1 / 1M"), "thousandth") && has(wrong(Kind::Program, "out1 = mod(time, 2.5M) < 1"), "2.5M") && wrong(Kind::Formula, "P1 / 1Meg").empty() && wrong(Kind::Formula, "P1 / 1MEG").empty());
    CHECK(has(wrong(Kind::Program, "x = 1"), "no output") && has(wrong(Kind::Program, "if (out1 == 1) x = 1"), "no output") && !wrong(Kind::Program, "void loop() { digitalWrite(1, HIGH); }").empty() && !wrong(Kind::Program, "out1 = y").empty());
    CHECK(!wrong(Kind::Waveform, "0 0 1m").empty() && !wrong(Kind::Waveform, "0 5").empty() && !wrong(Kind::Waveform, "1m 0 0 5").empty() && !wrong(Kind::Waveform, "sin(1)").empty() && wrong(Kind::Waveform, "(0, 0), (1m, 5)").empty());
    for (const Kind k : { Kind::Formula, Kind::Program, Kind::Expression, Kind::Waveform }) for (const std::string s : { std::string(), std::string("(((("), std::string(5000, '('), std::string("\xFF\xFE)\n"), std::string("v("), std::string("i(,)"), std::string("1e999*x") }) CHECK(!wrong(k, s).empty());
}
TEST(ai_write_a_formula) {
    Lab p; p.open("write"); CHECK(has(p.page(), "What to write") && p.item("ai:write|go") != nullptr && !p.item("ai:write|go")->enabled);
    const std::string q = p.wish("the difference of P1 and P2 in dB"); CHECK(has(q, "the difference of P1 and P2 in dB") && has(q, "P1: the voltage of the net sig") && has(q, "R3: Resistor") && !has(q, "[HERE]"));
    p.answer(fenced("20*log10(max(abs(P2),1n)/max(abs(P1),1))", "The gain in **dB**.")); const std::string page = p.page();
    CHECK_MSG(has(page, "What Melange measured") && has(page, "lowest") && has(page, "The gain in dB.") && p.item("ai:write|use") != nullptr, page);
    CHECK(p.press("ai:write|copy")); EQ(p.h.copied, "20*log10(max(abs(P2),1n)/max(abs(P1),1))");
    p.a.ui.tab = Tab::Results; CHECK(p.a.ui.maths.empty() && p.press("ai:write|use")); CHECK(p.a.ui.maths.size() == 1 && p.a.ui.maths[0].op == ScopeMath::Op::Formula && p.a.ui.tab == Tab::Scope && p.a.ui.topic == "math:M1" && pageTopic(p.a.ui, p.a.ed) == "math:M1");
    p.open("write"); CHECK(p.item("ai:write|use") == nullptr && has(p.page(), "new trace")); p.press("ai:write|use"); CHECK(p.a.ui.maths.size() == 1);
    // From the page of a new formula.
    FrameDesk::open(p.a, "math"); CHECK(p.press("ai:write|new") && p.a.ui.topic == "ai:write" && p.w().kind == Kind::Formula);
}
TEST(ai_write_mends_by_itself_three_questions_at_most) {
    Lab p; p.open("write"); p.type("ai:write|wish", "the mean of P1"); p.press("ai:write|go"); CHECK(p.h.asked.empty() && has(p.page(), "up to 3 questions")); p.send(); CHECK(p.h.asked.size() == 1);
    p.answer(fenced("average(P1)")); CHECK(p.h.asked.size() == 2 && p.work().run != 0 && has(p.h.asked[1].rest, "does not know the function average") && has(p.h.asked[1].rest, "\"role\":\"assistant\"")); CHECK(has(p.page(), "Question 2 of at most 3") && has(p.page(), "average"));
    p.answer(fenced("log10(0-1-abs(P1))")); CHECK(p.h.asked.size() == 3 && has(p.h.asked[2].rest, "no number at any moment"));
    p.answer(fenced("P77")); CHECK(p.h.asked.size() == 3 && p.work().run == 0); CHECK(has(p.page(), "does not work yet") && has(p.page(), "P77") && p.item("ai:write|use") == nullptr);
    p.type("ai:write|change", "use P1 only"); CHECK(p.press("ai:write|again")); p.send(); CHECK(p.h.asked.size() == 4 && has(p.h.asked[3].rest, "use P1 only")); p.answer(fenced("P1/2")); CHECK(p.item("ai:write|use") != nullptr && p.item("ai:write|again") != nullptr && !p.item("ai:write|again")->enabled);
    // Not sent: what was there stays.
    p.type("ai:write|change", "twice that"); p.press("ai:write|again"); CHECK(p.press("ai:no")); CHECK(p.item("ai:write|use") != nullptr && has(p.page(), "P1/2"));
}
TEST(ai_write_stop_and_cannot) {
    Lab p; p.open("write"); p.wish("the RMS of P1"); CHECK(p.press("ai:stop") && p.work().run == 0 && p.h.stops == 1 && has(p.page(), "Stopped"));
    p.press("ai:write|go"); p.send(); p.answer("CANNOT: a formula knows no average. Use Measure."); CHECK(p.h.asked.size() == 2 && has(p.page(), "cannot be done") && has(p.page(), "Use Measure") && p.item("ai:write|use") == nullptr);
    p.press("ai:write|go"); p.send(); p.answer("", "The key was not accepted."); CHECK(has(p.page(), "not accepted"));
    p.openFor("U1"); p.wish("x"); AiNews n; n.run = p.work().run; n.done = true; n.text = fenced("out1 = 1"); FrameDesk::aiNews(p.a, n);   // the trial is stopped
    CHECK(p.w().trying && p.press("ai:write|stop") && !p.w().trying); p.a.waitForJobs(); p.ticks(3); CHECK(!p.w().ready && has(p.page(), "stopped"));
}
TEST(ai_write_a_program) {
    Lab p; const std::string before = saveSchematic(p.a.ed.whole()); p.openFor("U1"); CHECK(p.w().kind == Kind::Program && p.w().part == "U1" && has(p.page(), "For U1"));
    const std::string q = p.wish("blink out1 twice a second while in1 is high"); CHECK_MSG(has(q, "in1: on the net with") && has(q, "in3: connected to nothing") && has(q, "Runs per second: 10k") && has(q, "What it has now: out1 = in1"), q);
    p.answer(fenced("# blinks\nif (in1) n = 1\nif (!in1) n = 0   // off\n\nout1 = n && mod(time, 0.1) < 0.05;", "WATCH 0.5 s\nIt blinks."));
    const std::string page = replaced(p.page(), "\n", " "); CHECK_MSG(has(page, "In its first 500 ms") || has(page, "In its first 500ms"), page); CHECK_MSG(has(page, "U1 out1, P4: 0 V to 4.762 V") && has(page, "10 Hz") && has(page, "Before: ") && has(page, "As before: P1, P2, P3.") && has(page, "# blinks") && has(page, "It blinks."), page);
    EQ(saveSchematic(p.a.ed.whole()), before); CHECK(p.press("ai:write|use")); EQ(p.part("U1")->comp.expr, "if (in1) n = 1; if (!in1) n = 0; out1 = n && mod(time, 0.1) < 0.05"); CHECK(p.a.ed.doc().parts.size() == loadSchematic(before).parts.size() && p.a.eng.error().empty());
    p.a.command(Act::Undo); EQ(saveSchematic(p.a.ed.whole()), before);
}
TEST(ai_write_an_expression) {
    Lab p; p.openFor("B1"); CHECK(p.w().kind == Kind::Expression); const std::string q = p.wish("the positive half of P1, doubled"); CHECK_MSG(has(q, "V(sig): ") && has(q, "probe P1") && has(q, "I(V4)") && !has(q, "I(R3)"), q);
    p.answer(fenced("max(2*V(p1), 0)", "WATCH 40 ms\nHalf waves.")); CHECK_MSG(has(p.page(), "B1 at its + pin: 0 V to 6 V") || has(p.page(), "to 6 V"), p.page()); CHECK(p.press("ai:write|use")); EQ(p.part("B1")->comp.expr, "max(2*V(sig), 0)"); p.ticks(20); CHECK(p.a.eng.error().empty());
    // What stops the simulation goes back too.
    p.press("ai:write|go"); p.send(); const size_t n = p.h.asked.size(); p.answer(fenced("sqrt(0-1-time)/0")); CHECK_MSG(p.h.asked.size() == n + 1 && has(p.h.asked.back().rest, "stops the simulation") && !p.w().ready, p.page());
}
TEST(ai_write_a_waveform) {
    Lab p; p.openFor("V5"); CHECK(p.w().kind == Kind::Waveform); p.wish("ramp to 5 V in 2 ms, hold, then drop"); p.answer(fenced("0 0 2m 5\n5m 5 5.005m 0")); CHECK_MSG(has(p.page(), "V5 at its + pin, P3: 0 V to 5 V"), p.page());
    CHECK(p.press("ai:write|use")); const Component c = p.part("V5")->comp; CHECK(c.expr == "0 0 2m 5 5m 5 5.005m 0" && c.get("wave") == 5 && c.get("repeat") == 0); p.ticks(10); CHECK(p.a.eng.error().empty() && has(saveSchematic(p.a.ed.whole()), "0\\s0\\s2m\\s5"));
    p.press("ai:write|go"); p.send(); p.answer(fenced("0 0 1m 5 2m 0", "REPEAT\nUp and down.")); p.press("ai:write|use"); CHECK(p.part("V5")->comp.get("repeat") == 1); p.a.command(Act::Undo); CHECK(p.part("V5")->comp.get("repeat") == 0);
}
TEST(ai_write_choices_and_other_documents) {
    Lab p; p.openFor("R3"); CHECK(p.w().kind == Kind::Formula); CHECK(p.press("ai:write|kind|3") && has(p.page(), "For which part") && p.press("ai:write|part|V5")); p.wish("x"); CHECK(p.w().part == "V5");
    p.a.newFile(); CHECK(p.work().run == 0 && p.w().wish.empty()); for (int k = 0; k < 4; ++k) { p.open("write"); p.press("ai:write|kind|" + std::to_string(k)); CHECK(has(p.page(), "first") && p.item("ai:write|go") == nullptr); FrameDesk::run(p.a, "ai:write|go", 0, 0); }
    FrameDesk::run(p.a, "ai:write|kind|9", 0, 0); FrameDesk::run(p.a, "ai:write|use", 0, 0); FrameDesk::run(p.a, "ai:write|again", 0, 0); FrameDesk::run(p.a, "ai:write|", 0, 0); CHECK(p.h.asked.empty() || p.h.asked.size() == 1);
    // The part goes away while the AI thinks, and before it is used.
    Lab o; o.openFor("U1"); o.wish("x"); o.a.ed.selectPart(2); o.a.ed.deleteSelection(); o.answer(fenced("out1 = 1")); CHECK(has(o.page(), "not in the circuit"));
    Lab u; u.openFor("U1"); u.wish("x"); u.answer(fenced("out1 = 1")); u.a.ed.selectPart(2); u.a.ed.deleteSelection(); const std::string left = saveSchematic(u.a.ed.whole()); u.press("ai:write|use"); EQ(saveSchematic(u.a.ed.whole()), left);
}
TEST(ai_write_inside_a_sheet) {   // names and the undo step of a part in a block
    Lab p; Schematic s = p.a.ed.whole(); Sheet sh; sh.name = "inner"; Part b = *p.part("B1"), r = *p.part("R4"), g1 = *p.part("G8"), g2 = *p.part("G9"), l = *p.part("L5"); l.pos = { 20, 12 }; l.comp.expr = "own"; b.comp.expr = "1"; sh.parts = { b, r, g1, g2, l }; sh.wires = { { { 14, 12 }, { 20, 12 } } };
    Part x; x.comp.type = "X"; x.comp.model = "sheet"; x.comp.subckt = "inner"; x.comp.id = "X1"; x.pos = { 60, 0 }; s.sheets.push_back(sh); s.parts.push_back(x); aiAdopt(p.a, s, ""); p.ticks(5); CHECK_MSG(p.a.eng.error().empty(), p.a.eng.error());
    CHECK(p.a.ed.show({ "X1" })); p.openFor("B1"); EQ(p.w().part, "X1.B1"); const std::string q = p.wish("x"); CHECK_MSG(has(q, "V(own): "), q); p.answer(fenced("3*time", "WATCH 1 s")); CHECK_MSG(has(p.page(), "X1.B1 at its + pin: 0 V to 3 V") || has(p.page(), "to 3 V"), p.page());
    CHECK(p.press("ai:write|use")); Schematic now = p.a.ed.whole(); EQ(aiWritePart(now, "X1.B1")->comp.expr, "3*time"); EQ(aiWritePart(now, "B1")->comp.expr, "V(sig)"); CHECK(p.a.ed.prefix() == "X1.");
}
TEST(ai_write_from_a_right_click) {
    Lab p; const auto offers = [&](const std::string& id) { const Part q = *p.part(id); p.select(id); for (const MenuItem& m : sheetMenuItems(p.a.ed, { q.pos.x + 0.0, q.pos.y + 0.0 }, false)) if (m.cmd == "ai:open|write") return true; return false; };
    CHECK(offers("U1") && offers("B1") && !offers("R3")); CHECK(offers("B1")); FrameDesk::run(p.a, "ai:open|write", 0, 0); CHECK(p.w().kind == Kind::Expression && p.w().part == "B1" && pageTopic(p.a.ui, p.a.ed) == "ai:write");
}
TEST(ai_write_code_rows) {   // blanks at the front stay, long lines go on, nothing is lost
    Lab p; p.openFor("U1"); p.wish("x"); p.answer(fenced("out1 = in1\n    out2 = in1 && in2 && in3 && in4 && mod(time, 0.5) < 0.25 && vin1 > 2.5 && vin2 < 1.25")); std::string all; int rows = 0; bool blanks = false;
    for (const PageItem& it : p.items()) if (it.kind == PageItem::Kind::Code) ++rows, all += it.text, blanks = blanks || it.text.rfind("    out2", 0) == 0;
    CHECK(rows >= 3 && blanks); EQ(replaced(all, " ", ""), "out1=in1out2=in1&&in2&&in3&&in4&&mod(time,0.5)<0.25&&vin1>2.5&&vin2<1.25");
}
