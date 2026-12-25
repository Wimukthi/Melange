// tests/test_ai_draw.cpp - the menu AI's "Draw a circuit": a wish drawn, tried out and opened as a person does it, the
// rounds that go back by themselves, a further wish, putting it beside a drawing, and answers that are nonsense or hostile.
#include "ai_person.h"
#include "../src/app/ai_draw.h"
#include "../src/core/sch_deck.h"
#include <atomic>
#include <set>
using namespace aitest;

namespace {
const std::string kDivider = "TITLE: Pulsed divider\nABOUT: R1 and R2 halve the pulses.\nPROBE: out moves 0 to 5\nPROBE: I(R1) moves 0 to 5m\nDIV: 500u\nNOTE: 10 V were assumed\n```\n* divider\nV1 in 0 PULSE(0 10 0 1u 1u 0.5m 1m)\nR1 in out 1k\nR2 out 0 1k\n.end\n```\n";
const std::string kBlinker = "TITLE: Blinker\nABOUT: It blinks.\nPROBE: out moves 0 to 9\nDIV: 200m\n```\n* blinker\nVCC vcc 0 9\nR1 vcc out 2.2k\nR2 vcc out2 2.2k\nR3 vcc led 1k\nD1 led out LED-RED\nR4 vcc b1 47k\nR5 vcc b2 47k\nC1 out b2 10u IC=1\nC2 out2 b1 10u\nQ1 out b1 0 BC547B\nQ2 out2 b2 0 BC547B\n.end\n```\n";
std::string listing(const std::string& lines, const std::string& head = "TITLE: T\nDIV: 1m\n") { return head + "```\n* t\n" + lines + "\n.end\n```\n"; }
std::string all(const std::vector<std::string>& v) { std::string s; for (const std::string& x : v) s += x + "\n"; return s; }
AiDrawing read(const std::string& answer) { return readDrawing(answer, standardLibrary()); }
/// The wish typed and sent; the last question's text.
std::string wish(Person& p, const std::string& text) { p.open("draw"); CHECK(p.type("ai:draw|wish", text)); CHECK(p.press("ai:draw|go")); return p.send(); }
size_t parts(const Person& p) { return p.a.ed.whole().parts.size(); }
}  // namespace

TEST(ai_draw_a_wish_opened) {
    Person p; p.open("draw"); CHECK(has(p.page(), "What should it do?") && p.item("ai:draw|go") != nullptr && !p.item("ai:draw|go")->enabled);
    CHECK(p.press("ai:draw|engineer"));
    const std::string q = wish(p, "a divider with pulses");
    CHECK_MSG(has(q, "a divider with pulses") && has(q, "experienced engineer") && has(q, "BC547B") && has(q, "NE555") && !has(q, "[PARTS]") && !has(q, "[ABOUT]"), q.substr(0, 400));
    CHECK(q.size() < 40000 && has(p.page(), "Question 1 of at most 3"));
    p.answer(kDivider);
    const std::string page = p.page();
    CHECK_MSG(has(page, "Pulsed divider") && has(page, "3 parts. It runs, and does what was expected") && has(page, "P1 at out: ") && has(page, "10 V were assumed"), page);
    CHECK(parts(p) == 0 && p.h.asked.size() == 1);   // nothing was drawn by itself
    CHECK(p.item("ai:draw|add") == nullptr);
    CHECK(p.press("ai:draw|open"));
    CHECK(p.part("R1") != nullptr && p.part("R2") != nullptr && p.part("P1") != nullptr && p.a.ed.doc().title == "Pulsed divider");
    NEAR(p.a.eng.secondsPerDiv(), 5e-4, 1e-9);
    CHECK_MSG(has(p.page(), "not saved yet") && has(p.page(), "What should be different?"), p.page());   // a further wish works
    p.ticks(60); CHECK(p.a.eng.error().empty() && p.a.eng.time() > 0);
}
TEST(ai_draw_opens_only_when_allowed) {
    struct No : Fake { Answer askUnsaved(const std::string&) override { return Answer::Cancel; } } h;
    App a(h); a.ui.prefs.aiProvider = "This PC: llama.cpp"; a.ui.prefs.aiModel = "m"; a.resize(1600, 1000); a.openExample("rc-charge");
    AiDrawState& d = a.ui.room.draw; d.last = read(kDivider); d.shown = true; CHECK(d.last.drawn);
    Schematic s = a.ed.whole(); s.title = "mine"; aiAdopt(a, s, "changed");
    const std::string before = saveSchematic(a.ed.whole()); drawOpen(a); EQ(saveSchematic(a.ed.whole()), before);
}
TEST(ai_draw_corrects_itself) {
    Person p; (void)wish(p, "a divider");
    p.answer("Here you are, it is easy!"); CHECK_MSG(p.h.asked.size() == 2 && has(p.page(), "Question 2 of at most 3") && has(p.h.asked[1].rest, "no netlist in a code block"), p.page());
    p.answer(listing("V1 in 0 5\nR1 in out 1k\nR2 out 0 1k", "TITLE: Still\nPROBE: out moves 0 to 5\nDIV: 1m\n"));
    CHECK_MSG(p.h.asked.size() == 3 && has(p.h.asked[2].rest, "should move but does not"), p.page());
    CHECK(p.press("ai:stop") || true); p.ticks(3);
    CHECK_MSG(p.h.asked.size() == 3 && has(p.page(), "Still") && p.item("ai:draw|go") != nullptr, p.page());   // what there is stays
    Person r; (void)wish(r, "x"); for (int k = 0; k < 3; ++k) r.answer("no idea"); CHECK(r.h.asked.size() == 3 && has(r.page(), "did not work out") && r.work().run == 0);
}
TEST(ai_draw_a_worse_try_is_not_shown) {
    Person p; (void)wish(p, "a divider");
    p.answer(listing("V1 in 0 5\nR1 in out 1k\nR2 out 0 1k", "TITLE: Good one\nPROBE: out steady 4\nDIV: 1m\n")); CHECK(p.h.asked.size() == 2);
    p.answer("nonsense"); p.answer("nonsense"); CHECK_MSG(has(p.page(), "Good one") && has(p.page(), "last try was worse") && p.press("ai:draw|open") && p.part("R2") != nullptr, p.page());
}
TEST(ai_draw_a_further_wish) {
    Person p; (void)wish(p, "a divider"); p.answer(kDivider); CHECK(!p.item("ai:draw|change")->enabled);
    CHECK(p.type("ai:draw|change", "make it 24 V") && p.press("ai:draw|change")); const std::string q = p.send();
    CHECK_MSG(p.h.asked.size() == 2 && has(q, "make it 24 V") && has(q, "R1 in out 1k") && has(q, "a divider"), q.substr(0, 300));
    p.answer("I will not."); p.answer("No."); p.answer("No."); CHECK_MSG(has(p.page(), "Pulsed divider"), p.page());   // the circuit there was
    CHECK(p.type("ai:draw|change", "make it 20 V") && p.press("ai:draw|change")); (void)p.send();
    std::string more = kDivider; more.replace(more.find("PULSE(0 10"), 10, "PULSE(0 20"); more.replace(more.find("0 to 5\n"), 7, "0 to 10\n"); more.replace(more.find("to 5m"), 5, "to 10m");
    p.answer(more); CHECK(p.press("ai:draw|open")); NEAR(p.part("V1")->comp.get("v2"), 20, 1e-9);
}
TEST(ai_draw_beside_a_drawing) {
    Person p("rc-charge"); const std::string before = saveSchematic(p.a.ed.whole()); const size_t n = parts(p);
    (void)wish(p, "a divider"); p.answer(kDivider); EQ(saveSchematic(p.a.ed.whole()), before);
    CHECK(p.press("ai:draw|add")); CHECK(parts(p) > n + 4);
    std::set<std::string> ids; for (const Part& q : p.a.ed.whole().parts) CHECK_MSG(ids.insert(q.comp.id).second, q.comp.id);
    p.ticks(40); CHECK(p.a.eng.error().empty());
    p.a.command(Act::Undo); EQ(saveSchematic(p.a.ed.whole()), before);
}
TEST(ai_draw_beside_keeps_the_nets_apart) {
    const AiDrawing d = read(listing("V1 in 0 SIN(0 1 1k)\nR1 in out 1k\nR2 out 0 1k\nB1 twice 0 V=2*v(out)+v(in,out)\nR3 twice 0 1k", "TITLE: T\nPROBE: out moves -0.5 to 0.5\nPROBE: I(R1) moves -1m to 1m\nDIV: 1m\n"));
    CHECK_MSG(d.drawn && d.wrong.empty(), all(d.wrong));
    Schematic both = drawingBeside(d.sheet, d.sheet); CHECK(both.parts.size() == 2 * d.sheet.parts.size() && both.wires.size() == 2 * d.sheet.wires.size());
    CHECK(buildNetlist(both).circuit.components.size() == 2 * buildNetlist(d.sheet).circuit.components.size());
    for (Part& q : both.parts) if (q.comp.id == "V1") q.comp.set("amplitude", 0);   // the first is silenced: the second must not notice
    const AiTrial t = aiTry(both, nullptr); CHECK_MSG(t.error.empty() && t.readings.size() == 4, t.error);
    int still = 0, moving = 0; for (const AiReading& r : t.readings) (r.m.max - r.m.min > 1e-4 ? moving : still)++;
    CHECK(still == 2 && moving == 2);
    bool renamedB = false; for (const Part& q : both.parts) renamedB = renamedB || (q.comp.type == "B" && has(q.comp.expr, "out_2") && has(q.comp.expr, "in_2")); CHECK(renamedB);
}
TEST(ai_draw_reads_no_files) {
    for (const char* bad : { ".include C:\\Windows\\win.ini", ".inc x", ".lib other.lib", ".control\nshell calc\n.endc", ".func f(x)={x}", ".subckt a b c\n.ends", "V2 x 0 PWL file=C:/x.txt", "V2 x 0 PWL FILE = \"x.txt\"", ".hdl x", ".wave x.wav" }) {
        const AiDrawing d = read(listing(std::string("V1 in 0 5\nR1 in 0 1k\n") + bad)); CHECK_MSG(!d.drawn && has(all(d.wrong), "not allowed"), std::string(bad) + ": " + all(d.wrong));
    }
}
TEST(ai_draw_says_what_is_wrong) {
    const auto wrong = [](const std::string& lines) { return all(read(listing(lines)).wrong); };
    CHECK(has(wrong("V1 a b 5\nR1 a b 1k"), "ground")); CHECK(has(wrong("V1 a 0 5\nR1 a b 1k\nR2 a 0 1k"), "node b is connected to one part only"));
    CHECK_MSG(has(wrong("V1 vcc 0 5\nXU1 vcc 0 vcc NE555\nR1 vcc 0 1k"), "pins, in this order: "), wrong("V1 vcc 0 5\nXU1 vcc 0 vcc NE555\nR1 vcc 0 1k"));
    CHECK(has(wrong("V1 a 0 5\nX1 a 0 NOSUCHCHIP"), "no part")); CHECK(has(wrong("V1 a 0 5\nR1 a 0 1\nplease draw it well"), "no element line")); CHECK(has(wrong(""), "no parts"));
    CHECK(has(wrong("V1 a 0 SIN(0 1 900MEG)\nR1 a 0 1k"), "cannot be seen"));
    std::string many = "V1 a 0 5\n"; for (int k = 0; k < 500; ++k) many += "R" + std::to_string(k) + " a 0 1k\n"; CHECK(has(wrong(many), "more than 90"));
    CHECK(has(wrong("V1 a 0 5\nR1 a 0 {" + std::string(5000, '(') + "1"), "too long"));
    const AiDrawing sorry = read("SORRY: that is a poem"); CHECK(!sorry.drawn && sorry.sorry == "that is a poem" && sorry.wrong.empty());
}
TEST(ai_draw_sorry_is_not_asked_again) { Person p; (void)wish(p, "a poem"); p.answer("SORRY: that is a poem"); CHECK(p.h.asked.size() == 1 && has(p.page(), "cannot draw this") && has(p.page(), "a poem") && p.item("ai:draw|open") == nullptr); }
TEST(ai_draw_reads_how_people_write) {
    const AiDrawing d = read("**TITLE:** Filter\nABOUT: One.\nTwo.\nPROBE: V(out) moves -1 V to 1 V\nDIV: 200 us\n```spice\n* f\nV1 in 0 SIN(0 1 1k)\nR1 in out 1.6M\nC1 out 0 100\xC2\xB5\nM1 out in 0 IRF540N\n.ends\n```\n");
    CHECK_MSG(!d.drawn && has(all(d.wrong), ".ends"), all(d.wrong));
    const AiDrawing f = read("**TITLE:** Filter\nABOUT: One.\nTwo.\nPROBE: V(out) moves -1 V to 1 V\nDIV: 200 us\n```spice\n* f\nV1 in 0 SIN(0 1 1k)\nR1 in out 1.6M\nC1 out 0 100\xC2\xB5\nM1 out in 0 IRF540N\n.end\n```\n");
    CHECK_MSG(f.drawn && f.title == "Filter" && f.about == "One. Two." && f.probes.size() == 1 && f.probes[0].ranged, all(f.wrong)); NEAR(f.sheet.secondsPerDiv, 2e-4, 1e-9);
    for (const Part& q : f.sheet.parts) { if (q.comp.id == "R1") NEAR(q.comp.get("value"), 1.6e6, 1); if (q.comp.id == "C1") NEAR(q.comp.get("value"), 1e-4, 1e-9); }
}
TEST(ai_draw_nonsense_never_hurts) {
    unsigned seed = 7; const auto next = [&] { return seed = seed * 1103515245u + 12345u, (seed >> 16) & 0x7fff; };
    for (int k = 0; k < 300; ++k) {   // a good answer with letters lost, doubled and changed
        std::string s = k % 2 == 0 ? kBlinker : kDivider;
        for (int n = 0; n < 1 + k % 12; ++n) { const size_t at = next() % s.size(); if (n % 3 == 0) s.erase(at, 1 + next() % 5); else if (n % 3 == 1) s.insert(at, s.substr(next() % s.size(), next() % 20)); else s[at] = static_cast<char>(next()); }
        const AiDrawing d = read(s); CHECK(d.drawn || !d.wrong.empty() || !d.sorry.empty());
    }
    (void)read(std::string(2000000, '`')); (void)read(std::string(100000, '\n')); (void)read("```\n"); (void)read(std::string("TITLE:\0x", 8));
}
TEST(ai_draw_trial_ends) {   // edges every picosecond on a slow screen: it gives up in time, and stops when told to
    DrawTried d; d.sheet = read(listing("V1 a 0 PULSE(0 5 0 1p 1p 1p 3p)\nR1 a b 1k\nC1 b 0 1p", "TITLE: T\n")).sheet; d.sheet.secondsPerDiv = 1; d.sheet.dt = 2e-3;
    std::atomic<bool> stop{ true }; bool cancelled = false; try { (void)tryDrawing(d, &stop); } catch (const Cancelled&) { cancelled = true; } CHECK(cancelled);
}
TEST(ai_draw_starts_settled) {   // the coupling capacitor would charge for a thousand screens
    DrawTried d; d.sheet = read(listing("VCC vcc 0 12\nV1 in 0 SIN(0 10m 1k)\nC1 in base 10u\nR1 vcc base 47k\nR2 base 0 10k\nQ1 col base em BC547B\nR3 vcc col 4.7k\nR4 em 0 1k\nC2 col out 100u\nR5 out 0 100k", "TITLE: T\nPROBE: out moves -45m to 45m\nDIV: 200u\n")).sheet;
    const AiTrial t = tryDrawing(d, nullptr); CHECK(t.error.empty() && d.charged && t.readings.size() == 1); NEAR(t.readings[0].m.mean, 0, 0.02); CHECK(t.readings[0].m.max - t.readings[0].m.min > 0.05);
    DrawTried b; b.sheet = read(kBlinker).sheet; const AiTrial u = tryDrawing(b, nullptr); CHECK(u.error.empty() && u.readings[0].m.max - u.readings[0].m.min > 7);
}
TEST(ai_draw_stop_and_other_documents) {
    Person p; (void)wish(p, "a divider"); CHECK(p.press("ai:stop")); p.ticks(3); CHECK_MSG(p.item("ai:draw|go") != nullptr && has(p.page(), "a divider"), p.page());
    CHECK(p.press("ai:draw|go")); (void)p.send(); p.a.openExample("bridge"); p.open("draw"); p.answer(kDivider);   // the wish has nothing to do with the sheet
    CHECK_MSG(has(p.page(), "Pulsed divider") && p.a.ed.doc().title != "Pulsed divider", p.page());
    Person q; (void)wish(q, "a divider"); AiNews n; n.run = q.work().run; n.done = true; n.text = kBlinker; FrameDesk::aiNews(q.a, n);   // stopped while it is tried out
    CHECK(q.press("ai:draw|stop")); q.ticks(3); CHECK_MSG(q.h.asked.size() == 1 && has(q.page(), "Stopped"), q.page());
    Person r; (void)wish(r, "x"); r.answer("", "No network."); r.ticks(3); CHECK(has(r.page(), "No network.") && r.press("ai:draw|go"));
}
TEST(ai_draw_parts_list) {
    const std::string s = drawParts(standardLibrary(), 9000); CHECK(s.size() <= 9000 && s.size() > 1000);
    for (const char* name : { "NE555", "TL072", "1N4148", "BC547B", "IRF540N", "LED-RED" }) CHECK_MSG(has(s, name), name);
    CHECK(drawParts(standardLibrary(), 300).size() <= 300 && drawParts(Library{}, 9000).size() < 200);
}
TEST(ai_draw_the_words_are_there) {
    Person p; for (const char* s : { "question", "simple", "engineer", "change", "correction" }) CHECK_MSG(aiWords(p.a, "draw", s, { { "WISH", "w" }, { "STYLE", "s" }, { "PARTS", "p" }, { "PROBLEMS", "x" } }).size() > 40, s);
    p.open("draw"); for (const char* b : { "wish" }) { EditHelp h; std::string now; CHECK(drawFeature().box(p.a, b, h, now) && h.examples.size() == 5); }
    for (const PageItem& i : p.items()) CHECK_MSG(i.note.empty() || (i.note.size() <= 40 && i.text.size() <= 40), i.text + "|" + i.note);
}
TEST(ai_draw_a_chip_wired_wrongly_goes_back) {   // the regulator's pins from memory instead of from the list
    Person p; (void)wish(p, "a regulator");
    p.answer(listing("V1 vcc 0 12\nX1 vcc out adj LM317\nR1 out adj 240\nR2 adj 0 1.48k\nC2 out 0 10u\nC3 adj 0 10u\nV2 ctrl 0 PULSE(0 5 0 1u 1u 250m 500m)\nR6 out sw 100\nM1 sw ctrl 0 0 AO3400", "TITLE: Wrong\nPROBE: out steady 9\nDIV: 200m\n"));
    CHECK_MSG(p.h.asked.size() == 2 && has(p.h.asked[1].rest, "adj=out vout=adj") && has(p.h.asked[1].rest, "expected was a steady 9 V"), p.page());
    p.answer(listing("V1 vcc 0 12\nX1 vcc adj out LM317\nR1 out adj 240\nR2 adj 0 1.48k\nC2 out 0 10u\nC3 adj 0 10u\nV2 ctrl 0 PULSE(0 5 0 1u 1u 250m 500m)\nR6 out sw 100\nM1 sw ctrl 0 0 AO3400", "TITLE: Right\nPROBE: out steady 9\nDIV: 200m\n"));
    CHECK_MSG(p.h.asked.size() == 2 && has(p.page(), "does what was expected"), p.page());
}
