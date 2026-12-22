// tests/test_answer.cpp - a component filled in by an AI chat: the question names everything the kinds ask, and answers are
// read however a chat dresses them up; what cannot be used is said.
#include "../src/core/answer.h"
#include "check.h"
#include <fstream>
#include <sstream>
using namespace ohm;
namespace {
std::string file() { std::ifstream in(std::string(MELANGE_SOURCE) + "/lib/AI question.txt", std::ios::binary); std::ostringstream s; s << in.rdbuf(); return s.str(); }
bool has(const std::string& s, const std::string& t) { return s.find(t) != std::string::npos; }
}  // namespace

TEST(answer_question) {
    const std::string q = aiQuestion(file(), "OPA1656", "");
    CHECK(has(q, "model of the OPA1656.") && !has(q, "[KINDS]") && !has(q, "=== ") && q.size() < 40000);
    for (const ComponentKind& k : componentKinds()) { CHECK_MSG(has(q, "kind = " + k.name + "\n"), k.name); for (const KindValue& v : k.values) CHECK_MSG(has(q, "  " + v.key + ": " + v.ask), k.name + " " + v.key); }
    CHECK(has(q, "pin names: IN") && has(q, "code = begin\n"));
    const std::string one = aiQuestion(file(), "", "Diode"); CHECK(has(one, "the part in the datasheet") && has(one, "kind = Diode") && !has(one, "kind = Zener"));
    const std::string c = aiCorrection(file(), { "gbw is wrong", "sr too" }); CHECK(has(c, "- gbw is wrong\n- sr too\n") && !has(c, "[PROBLEMS]"));
}
TEST(answer_question_examples_are_true) {   // what the question shows is itself an answer Melange can read
    const std::string q = file(); size_t at = q.find("```\nMELANGE COMPONENT"); const AiAnswer a = readAnswer(q.substr(at, q.find("\n```", at) - at));
    CHECK_MSG(a.error.empty() && a.problems.empty() && a.given.size() == 3 && a.given.at("iq").page == "guess" && a.pins.size() == 1, a.error + (a.problems.empty() ? "" : a.problems[0]));
    at = q.find("```\nMELANGE COMPONENT", at + 5); const AiAnswer b = readAnswer(q.substr(at, q.find("\n```", at) - at));
    ComponentDraft d; d.text = b.model; readComponent(d); CHECK_MSG(b.error.empty() && b.kind.empty() && d.ready() && d.pins.size() == 3, b.error + d.error);
}
TEST(answer_every_kind) {
    for (const ComponentKind& k : componentKinds()) {
        std::string t = "MELANGE COMPONENT\nkind = " + k.name + "\nname = X1\n"; size_t n = 0;
        for (const KindValue& q : k.values) { const std::string v = !k.examples.empty() && k.examples[0].values.count(q.key) ? k.examples[0].values.at(q.key) : q.typical; if (v.empty()) continue; ++n; t += q.key + " = " + (q.lines > 1 ? "begin\n" + v + "\nend" : v + (q.unit.empty() ? "" : " " + q.unit) + " ; page 3") + "\n"; }
        const AiAnswer a = readAnswer(t + "END\n"); CHECK_MSG(a.error.empty() && a.problems.empty() && a.given.size() == n, k.name + ": " + a.error + (a.problems.empty() ? "" : a.problems[0])); EQ(kindWrong(k, a.given), "");
    }
}
TEST(answer_dressed_up) {
    const AiAnswer a = readAnswer("Sure! Here is the form:\r\n\r\n```text\r\nMelange Component\r\n- **kind**: op-amp\r\n* name = OPA1656IDR/NOPB\r\n> gbw = `53 MHz` ; p. 5\r\nsr = ~24 V/\xC2\xB5s typ (page 6)\r\niq = 14 ; estimate from Fig. 3\r\nvs = 36 ; Fig. 12\r\nvos = \xE2\x80\x94\r\npin 3 = IN+\r\npin IN- = 2\r\nremark = Good for audio.\r\nEND\r\n```\r\nNote: check gbw = 99.");
    CHECK_MSG(a.error.empty(), a.error); EQ(a.kind, "Op-amp"); EQ(a.name, "OPA1656IDR_NOPB"); EQ(a.remark, "Good for audio.");
    const auto is = [&](const char* k, const char* v, const char* p) { CHECK_MSG(a.given.count(k) && a.given.at(k).text == v && a.given.at(k).page == p, std::string(k) + (a.given.count(k) ? "=" + a.given.at(k).text + "|" + a.given.at(k).page : " missing")); };
    is("gbw", "53", "5"); is("sr", "24", "6"); is("iq", "14", "guess"); is("vs", "36", "Fig. 12"); CHECK(a.given.count("vos") == 0 && a.pins.size() == 2);
    ComponentDraft d; d.kind = a.kind; d.given = a.given; d.text = kindText(*findKind(a.kind), d); readComponent(d); numberPins(d, a.pins); int n = 0; for (const PinSpot& p : d.drawing.pins) n += p.number == "2" || p.number == "3"; CHECK(n == 2);
    std::string kind; std::map<std::string, GivenValue> g; CHECK(readKindText(d.text, kind, g) && g["iq"].page == "guess" && g["gbw"].page == "5");   // the file keeps it
}
TEST(answer_whole_chat_and_wrong_text) {
    const std::string q = aiQuestion(file(), "X", "");
    CHECK(has(readAnswer(q).error, "That is the question")); const AiAnswer a = readAnswer(q + "\nHere you are\nMELANGE COMPONENT\nkind = LED\nvf = 2.1\nEND"); EQ(a.kind, "LED");
    CHECK(has(readAnswer("I need the datasheet first, please.").error, "no filled-in form") && !readAnswer("").error.empty() && has(readAnswer("kind = Toaster\npower = 3").error, "Toaster"));
    CHECK(has(readAnswer("kind = LED\nvf = not given").error, "no value"));
    CHECK(!looksLikeAnswer(".SUBCKT A B C\n.ENDS") && looksLikeAnswer("x\nMelange Component\n"));
}
TEST(answer_with_problems) {
    const AiAnswer a = readAnswer("MELANGE COMPONENT\nkind = Op-amp\ngbw = fast ; page 5\nsr = 24\ncolour = red\nEND");
    CHECK(a.error.empty() && a.given.size() == 1 && a.problems.size() == 2 && has(a.problems[0], "gbw = fast") && has(a.problems[1], "colour"));
    const AiAnswer b = readAnswer("kind = Logic chip\nin = CLK D ; page 2\nout = Q\ncode = begin ; page 4\nif (rise(CLK)) Q = D\n* no\n"); CHECK(!b.problems.empty() && has(b.problems[0], "cut off") && b.given.at("in").page == "2");
    const AiAnswer c = readAnswer("kind = Logic chip\nin = A B\nout = Y\ncode = Y = A && B ; page 3\ntable = begin\nL L = L\nH H = H\nend\nEND"); CHECK(c.given.at("code").text == "Y = A && B" && c.given.at("code").page == "3" && c.given.at("table").text == "0 0 = 0\n1 1 = 1");
}
