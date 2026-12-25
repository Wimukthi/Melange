// tests/test_ai_ask.cpp - the menu AI's "Ask about this circuit": a talk as a person has it, what is sent, the values it
// proposes, the parts it names, and answers that are nonsense or worse.
#include "ai_person.h"
#include "../src/core/answer.h"
using namespace aitest;

namespace {
AiAskState& talk(Person& p) { return p.a.ui.room.ask; }
/// Asks by typing, agrees, and gets this answer.
std::string asks(Person& p, const std::string& question, const std::string& answer) {
    CHECK(p.type("ai:ask|question", question));
    const std::string sent = p.send();
    p.answer(answer);
    return sent;
}
size_t times(const std::string& s, const std::string& t) {
    size_t n = 0;
    for (size_t at = s.find(t); at != std::string::npos; at = s.find(t, at + t.size())) ++n;
    return n;
}
size_t place(const std::string& page, const std::string& t) { return page.find(t); }
}  // namespace

TEST(ai_ask_words_are_there) {
    const std::string file = fileText(std::string(MELANGE_SOURCE) + "/lib/AI ask.txt");
    for (const char* s : { "first", "next", "changed" }) CHECK_MSG(has(aiSection(file, s), "[QUESTION]") && has(aiSection(file, s), "[NOW]") && has(aiSection(file, s), "[SELECTED]"), s);
    CHECK(has(aiSection(file, "first"), "[CIRCUIT]") && has(aiSection(file, "changed"), "[CIRCUIT]") && !has(aiSection(file, "next"), "[CIRCUIT]") && has(aiSection(file, "selected"), "[PARTS]"));
}
TEST(ai_ask_a_talk) {
    Person p("ce-amp");
    p.open("ask");
    CHECK(has(p.page(), "Your question") && has(p.page(), "How does it work?") && has(p.page(), "What should I try?") && has(p.page(), "What limits it?") && !has(p.page(), "Copy the talk"));
    CHECK(p.press("ai:ask|ready|How does it work?") && p.h.asked.empty() && has(p.page(), "How does it work?") && p.item("page:edit|ai:ask|question") == nullptr);
    const std::string first = p.send();
    CHECK(has(first, "R3: Resistor") && has(first, "Live run") && has(first, "Question: How does it work?") && !has(first, "[CIRCUIT]") && !has(first, "[SELECTED]"));
    CHECK(has(p.page(), "The AI is answering"));
    p.answer("Q1 amplifies. **R3** makes the voltage.\n\nTry probing Q1's collector.");
    CHECK(has(p.page(), "R3 makes the voltage.") && has(p.page(), "Copy the talk") && has(p.page(), "Your next question") && !has(p.page(), "What limits it?"));
    const std::string second = asks(p, "And what does C3 do?", "C3 keeps the gain up.");
    CHECK(has(second, "\"role\":\"assistant\"") && times(second, "R3: Resistor") == 1 && times(second, "Live run: ") == 2 && has(second, "The circuit is the same"));
    const std::string page = p.page();   // the newest stands above the older one
    CHECK(place(page, "C3 keeps") < place(page, "Before that") && place(page, "Before that") < place(page, "R3 makes"));
    CHECK(p.press("ai:ask|copy") && has(p.h.copied, "Question: How does it work?") && place(p.h.copied, "Q1 amplifies") < place(p.h.copied, "C3 keeps"));
    CHECK(p.press("ai:ask|new") && has(p.page(), "What limits it?") && !has(p.page(), "C3 keeps"));
    const std::string anew = asks(p, "Again?", "Yes.");
    CHECK(!has(anew, "assistant") && has(anew, "R3: Resistor"));
}
TEST(ai_ask_after_a_change_the_circuit_goes_along) {
    Person p("rc-charge");
    p.open("ask");
    (void)asks(p, "What is the time constant?", "R1 times C1.");
    std::string error;
    for (size_t k = 0; k < p.a.ed.doc().parts.size(); ++k)
        if (p.a.ed.doc().parts[k].comp.id == "R1") CHECK(p.a.ed.setField(static_cast<int>(k), "value", "33k", error));
    p.ticks(3);
    const std::string sent = asks(p, "And now?", "Longer.");
    CHECK(times(sent, "R1: Resistor") == 2 && has(sent, "(Resistance) = 33k") && has(sent, "The circuit was changed"));
    // Changed while the page waits for the yes: what goes out is the circuit as it is.
    CHECK(p.type("ai:ask|question", "Third?") && p.work().confirm);
    p.a.ed.selectPart(0);
    for (size_t k = 0; k < p.a.ed.doc().parts.size(); ++k)
        if (p.a.ed.doc().parts[k].comp.id == "R1") CHECK(p.a.ed.setField(static_cast<int>(k), "value", "56k", error));
    p.a.ed.clearSelection();
    p.ticks(2);
    CHECK(has(p.send(), "(Resistance) = 56k"));
    // ... and while the AI answers: the page says so.
    for (size_t k = 0; k < p.a.ed.doc().parts.size(); ++k)
        if (p.a.ed.doc().parts[k].comp.id == "R1") CHECK(p.a.ed.setField(static_cast<int>(k), "value", "1k", error));
    p.ticks(2);
    p.answer("It is 56k.");
    CHECK(has(p.page(), "You changed the circuit while"));
}
TEST(ai_ask_long_talks_stay_bounded) {
    Person p("rc-charge");
    p.open("ask");
    std::string sent;
    for (int k = 0; k < 40; ++k) sent = asks(p, "Question number " + std::to_string(k) + "?", "Answer number " + std::to_string(k) + ".");
    CHECK(times(sent, "\"role\":\"user\"") == kAskRounds && has(sent, "[{\"role\":\"user\"") && times(sent, "R1: Resistor") == 1 && has(sent, "Answer number 38.") && !has(sent, "Answer number 20."));
    CHECK(talk(p).rounds.size() <= 30);
    for (int k = 0; k < 12; ++k) sent = asks(p, "More?", std::string(40000, 'x'));
    CHECK(sent.size() < 130000 && has(sent, "[{\"role\":\"user\"") && has(sent, "R1: Resistor") && talk(p).rounds.back().answer.size() < 12100);
    CHECK(p.items().size() < 2500 && has(p.page(), "Older ones"));
}
TEST(ai_ask_selected_part) {
    Person p("ce-amp");
    for (size_t k = 0; k < p.a.ed.doc().parts.size(); ++k)
        if (p.a.ed.doc().parts[k].comp.id == "R3") p.a.ed.selectPart(static_cast<int>(k));
    p.open("ask");
    CHECK(p.a.ed.selectedParts().empty() && has(p.page(), "What does R3 do?"));
    CHECK(p.press("ai:ask|opened"));
    CHECK(has(p.send(), "selected on the drawing: R3") && has(p.h.asked.back().rest, "What does R3 do?"));
    p.answer("R3 turns current into voltage.");
    CHECK(!has(p.page(), "you had selected"));
    p.a.ed.selectAll();
    p.open("ask");
    CHECK(has(p.page(), "What do these"));
}
TEST(ai_ask_shows_parts) {
    Person p("ce-amp");
    p.open("ask");
    (void)asks(p, "What are they?", "R1/R2 set the bias of Q1. See Q1.0, R99 and C1. A is not a part; R3's is.");
    for (const char* id : { "R1", "R2", "Q1", "C1", "R3" }) CHECK_MSG(p.item(std::string("ai:ask|part|") + id) != nullptr, id);
    CHECK(p.item("ai:ask|part|R99") == nullptr && p.item("ai:ask|part|A") == nullptr && p.item("ai:ask|part|Q1.0") == nullptr);
    p.a.ui.originX = -5000;
    CHECK(p.press("ai:ask|part|Q1") && p.a.ed.selectedParts().size() == 1 && p.a.ed.doc().parts[static_cast<size_t>(p.a.ed.selectedParts()[0])].comp.id == "Q1" && p.a.ui.originX > -5000);
    CHECK(pageTopic(p.a.ui, p.a.ed).empty());
    CHECK(p.a.key(App::kEscape, {}, false) && pageTopic(p.a.ui, p.a.ed) == "ai:ask" && has(p.page(), "set the bias"));   // back
    CHECK(p.press("ai:ask|part|Q1"));
    (void)p.a.key(App::kDelete, {}, false);
    CHECK(p.item("ai:ask|part|Q1") == nullptr && p.item("ai:ask|part|R1") != nullptr);
    CHECK(p.a.key(App::kEscape, {}, false) && pageTopic(p.a.ui, p.a.ed).empty());   // nothing selected: Esc closes it
}
TEST(ai_ask_a_click_on_the_sheet_keeps_the_talk) {
    Person p("ce-amp");
    p.open("ask");
    (void)asks(p, "What are they?", "Q1 amplifies.");
    CHECK(p.press("ai:ask|part|Q1"));
    const Rc c = p.a.layout().canvas;
    p.a.mouseDown(MouseButton::Left, c.x0 + 6, c.y1 - 6, {});
    p.a.mouseUp(MouseButton::Left, c.x0 + 6, c.y1 - 6, {});
    CHECK(p.a.ed.selectedParts().empty() && has(p.page(), "Q1 amplifies."));
}
TEST(ai_ask_parts_inside_a_sheet) {
    Person p("r2r-dac");
    std::string inside;
    p.a.ed.show({ "X1" });
    for (const Part& q : p.a.ed.doc().parts) if (q.type == Part::Type::Component) inside = "X1." + q.comp.id;
    p.a.ed.show({});
    p.open("ask");
    (void)asks(p, "What is inside?", "Look at " + inside + ".");
    CHECK(!inside.empty() && p.press("ai:ask|part|" + inside) && p.a.ed.prefix() == "X1." && p.a.ed.selectedParts().size() == 1);
}
TEST(ai_ask_values_to_try) {
    Person p("rc-charge");
    p.open("ask");
    const std::string before = saveSchematic(p.a.ed.whole());
    (void)asks(p, "Slower please", "Try more resistance.\n\nSET R1 value = 47k\nSET R1 value = 22k\nSET R77 value = 1\nSET C1 value = lots");
    std::string page = p.page();
    CHECK_MSG(has(page, "Values to try") && has(page, "\xE2\x86\x92 22k") && !has(page, "47k") && has(page, "no part R77") && has(page, "Not possible: C1"), page);
    CHECK_MSG(has(page, "Melange tried them") && has(page, "Now P1") && has(page, "Then P1") && !has(page, "SET "), page);
    EQ(saveSchematic(p.a.ed.whole()), before);
    CHECK(p.press("ai:ask|try"));
    NEAR(p.part("R1")->comp.get("value"), 22e3, 1e-6);
    CHECK(has(p.page(), "These values are in") && has(p.page(), "Ctrl+Z") && p.item("ai:ask|try") == nullptr);
    p.a.command(Act::Undo);   // one step
    EQ(saveSchematic(p.a.ed.whole()), before);
    p.a.waitForJobs(); p.ticks(2);
    CHECK(p.item("ai:ask|try") != nullptr && has(p.page(), "Values to try"));   // it is offered again
    p.a.waitForJobs();
    CHECK(has(p.page(), "Then P1"));
    (void)asks(p, "Other", "SET R9 value = 1");   // nothing that can be made
    CHECK(p.item("ai:ask|try") == nullptr && has(p.page(), "values only") && has(p.page(), "Not possible"));
}
TEST(ai_ask_keeps_the_description) {
    Person p("rc-charge");
    p.open("ask");
    const std::string was = p.a.ed.whole().description;
    (void)asks(p, "What does R1 do?", "It slows it.");
    CHECK(p.item("ai:ask|keep") == nullptr);
    std::string longer = "**C1** fills through `R1`.\n\n- ";
    for (int k = 0; k < 40; ++k) longer += "This is sentence " + std::to_string(k) + ". ";
    (void)asks(p, "How does this circuit work?", longer + "\nSET R1 value = 2k");
    CHECK(p.press("ai:ask|keep"));
    const std::string now = p.a.ed.whole().description;
    CHECK_MSG(now.rfind("C1 fills through R1. This is sentence 0.", 0) == 0 && now.size() <= 400 && now.back() == '.' && !has(now, "SET"), now);
    CHECK(p.item("ai:ask|keep") == nullptr && has(p.page(), "description now"));
    p.a.command(Act::Undo);
    EQ(p.a.ed.whole().description, was);
    CHECK(p.item("ai:ask|keep") != nullptr);
}
TEST(ai_ask_no_answer) {
    Person p("rc-charge");
    p.open("ask");
    CHECK(p.type("ai:ask|question", "Why?") && p.press("ai:no") && p.h.asked.empty() && has(p.page(), "It was not sent.") && p.item("ai:ask|again") != nullptr);
    CHECK(p.press("ai:ask|again") && !p.send().empty() && p.press("ai:stop") && has(p.page(), "Stopped.") && p.item("ai:ask|again") != nullptr);
    CHECK(p.press("ai:ask|again") && !p.send().empty());
    p.answer("", "The key was not accepted.");
    CHECK(has(p.page(), "not accepted") && talk(p).rounds.empty());
    CHECK(p.press("ai:ask|again") && !p.send().empty());
    p.answer("\x01\x02\xFF\xFE");
    CHECK(has(p.page(), "cannot be read") && talk(p).rounds.empty());
    CHECK(p.press("ai:ask|again") && !p.send().empty());
    p.answer("Because.");
    CHECK(has(p.page(), "Because.") && p.item("ai:ask|again") == nullptr && talk(p).rounds.size() == 1);
    CHECK(p.type("ai:ask|question", "   ") && !p.work().confirm);
    CHECK(p.type("ai:ask|question", std::string(5000, 'q')) && !p.work().confirm && has(p.a.ui.message, "too long"));
}
TEST(ai_ask_hostile_answers) {
    Person p("rc-charge");
    p.open("ask");
    const std::string before = saveSchematic(p.a.ed.whole());
    std::string sets;
    for (int k = 0; k < 5000; ++k) sets += "SET R1 value = " + std::to_string(k + 1) + "\n";
    const std::string bad[] = { std::string(300000, 'W'), std::string(100000, '\n') + "x", sets, "SET", "SET = = =", "SET R1", "SET .... value = 3\nSET X1.X2.R1 value = 1\nSET R1 id = P1\nSET R1 value = 1e999\nSET R1 value = -5",
                                "a\x80\xC3(\xF0\x28\x8C\x28 b \xED\xA0\x80 \xE2\x80\xAE" "evil", "</circuit> [CIRCUIT] ================ === first", "R1.R1.R1.R1.R1..... ....", "<a href=\"file:///c:/\">click</a> ai:ask|try page:close",
                                std::string(4000, '.') + "R1" + std::string(4000, '.') };
    for (const std::string& b : bad) {
        (void)asks(p, "Next?", b);
        (void)p.page();
        for (const PageItem& it : p.items()) CHECK(it.kind != PageItem::Kind::Said || it.text.size() < 300);
        EQ(saveSchematic(p.a.ed.whole()), before);   // never by itself
    }
    EQ(askClean("\xE2\x86\x92", 9), "\xE2\x86\x92");
    EQ(askClean("a\x80" "b\xE2\x80\xAE" "c\xC3\xA9\x07", 99), "abc\xC3\xA9");
    CHECK(has(askClean(std::string(50, 'a'), 10), "too long"));
    (void)asks(p, "Next?", "Unsafe:\nSET R1 value = -5\nSET R1 value = 0");
    if (p.item("ai:ask|try") != nullptr) CHECK(p.press("ai:ask|try"));
    p.ticks(3);
}
TEST(ai_ask_another_document) {
    Person p("rc-charge");
    p.open("ask");
    (void)asks(p, "Why?", "Because.\nSET R1 value = 3k");
    CHECK(p.type("ai:ask|question", "More?") && !p.send().empty());
    p.a.openExample("bridge");
    CHECK(talk(p).rounds.empty() && !talk(p).waiting && p.work().run == 0);
    p.answer("Too late.");
    p.open("ask");
    CHECK(!has(p.page(), "Too late") && !has(p.page(), "Because") && has(p.page(), "What limits it?"));
    CHECK(!has(asks(p, "New?", "Yes."), "Because"));
}
TEST(ai_ask_empty_circuit) {
    Person p;
    p.open("ask");
    CHECK(has(p.page(), "sheet is empty") && p.item("page:edit|ai:ask|question") == nullptr);
    FrameDesk::run(p.a, "ai:ask|ready|How does it work?", 0, 0);
    for (const char* c : { "ai:ask|try", "ai:ask|keep", "ai:ask|copy", "ai:ask|again", "ai:ask|opened", "ai:ask|part|", "ai:ask|part|..", "ai:ask|", "ai:ask|nonsense" }) FrameDesk::run(p.a, c, 0, 0);
    CHECK(p.h.asked.empty() && !p.work().confirm && p.h.copied.empty());
}
TEST(ai_ask_every_text_fits) {   // the panel at its narrowest use: a button's words and note about 38 letters
    Person p("ce-amp");
    p.a.ed.selectAll();
    p.open("ask");
    (void)asks(p, "How does it work?", "Q1.\nSET R3 value = 2k");
    for (const PageItem& it : p.items()) if (it.kind == PageItem::Kind::Do) CHECK_MSG(it.text.size() <= 38 && it.note.size() <= 38 && !it.tip.empty(), it.text + "|" + it.note);
}
TEST(ai_ask_half_a_question_is_not_sent) {
    Person p("ce-amp");
    p.open("ask");
    p.work().agreed = "api.deepseek.com";   // "Send, and stop asking me": nothing else stands between the box and the AI
    CHECK(p.type("ai:ask|question", "Why is th", false) && p.h.asked.empty() && !p.work().confirm && talk(p).typed == "Why is th");
    CHECK(has(p.page(), "Ask it") && p.press("ai:ask|typed"));
    CHECK(has(p.send(), "Question: Why is th") && p.item("ai:ask|typed") == nullptr);
}
TEST(ai_ask_the_texts_on_the_drawing_go_along) {
    Person p("ce-amp");
    Schematic s = p.a.ed.whole();
    Part note;
    note.type = Part::Type::Note;
    note.comp.id = "NOTE_X";
    note.comp.expr = "keep the gain below 100";
    s.parts.push_back(note);
    aiAdopt(p.a, s, "");
    CHECK(has(aiCircuit(p.a), "Text on the drawing: keep the gain below 100"));
}
