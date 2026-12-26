// tests/test_ui_ask.cpp - the component editor with an AI chat: the question copied, the answer pasted, a correction asked
// for and taken, a SPICE model as the answer; the layout of the page.
#include "../src/app/app.h"
#include "../src/app/component_geom.h"
#include "check.h"
#include <fstream>
#include <sstream>
using namespace ohm;
namespace {
struct Fake : Host {
    std::string clip, saved, savedName; bool editing = false, busy = false;
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc&, const std::string&) override { editing = true; }
    void hideEdit() override { editing = false; }
    bool copyText(const std::string& t) override { if (!busy) clip = t; return !busy; }
    std::string modelText(ModelFrom from, const std::string&) override {
        if (from == ModelFrom::Clipboard) return clip;
        if (from != ModelFrom::Question) return {};
        std::ifstream in(std::string(MELANGE_SOURCE) + "/lib/AI question.txt", std::ios::binary); std::ostringstream s; s << in.rdbuf(); return s.str();
    }
    std::string saveComponent(const std::string& name, const std::string& t) override { savedName = name; saved = t; return {}; }
};
struct Person {
    Fake h; App a{h};
    Person() { a.resize(1600, 1000); a.newFile(); a.command(Act::NewComponent); form("ask"); }
    ComponentForm& f() { return a.ui.component; }
    void click(float x, float y) { a.mouseMove(x, y, {}); a.mouseDown(MouseButton::Left, x, y, {}); a.mouseUp(MouseButton::Left, x, y, {}); }
    bool form(const std::string& k) { for (const Button& b : componentGeom(a.ui).buttons) if (b.key == k) { click((b.r.x0 + b.r.x1) / 2, (b.r.y0 + b.r.y1) / 2); return true; } return false; }
    void answer(const std::string& t) { h.clip = t; CHECK(form("answer")); a.waitForJobs(); }
};
bool has(const std::string& s, const std::string& t) { return s.find(t) != std::string::npos; }
}  // namespace

TEST(ui_ask_question_and_answer) {
    Person p; CHECK(p.f().ask);
    p.form("part"); CHECK(p.h.editing); p.a.editDone("OPA1656", false); EQ(p.f().d.name, "OPA1656");
    p.form("question"); CHECK(has(p.h.clip, "the OPA1656") && has(p.h.clip, "kind = Logic chip") && p.f().asked && !p.a.ui.messageIsError);
    p.form("answer"); CHECK(p.f().ask && p.a.ui.messageIsError && has(p.a.ui.message, "That is the question"));   // pasted too early
    p.answer("```\nMELANGE COMPONENT\nkind = Op-amp\nname = OTHER\nnote = Audio op-amp\ngbw = 53 ; page 5\nsr = 24 ; page 5\niq = 3.9 ; guess\nvs = 36 ; page 5\npin 3 = IN+\nremark = Low noise.\nEND\n```");
    CHECK(!p.f().ask && p.f().values && p.f().d.kind == "Op-amp" && p.f().d.ready() && p.f().d.name == "OPA1656" && p.f().d.note == "Audio op-amp" && askProblems(p.f()).empty());
    CHECK(has(p.f().told, "4 values, 1 guessed") && has(p.f().told, "Low noise") && p.f().checks.size() == 10);
    int numbered = 0; for (const PinSpot& q : p.f().d.drawing.pins) numbered += q.number == "3"; CHECK(numbered == 1);
    p.form("value:iq"); p.a.editDone("4.5", false); CHECK(p.f().d.given["iq"].page.empty());   // no longer the AI's guess
    numbered = 0; for (const PinSpot& q : p.f().d.drawing.pins) numbered += q.number == "3"; CHECK(numbered == 1);
    p.form("save"); CHECK(p.h.savedName == "OPA1656" && has(p.h.saved, "* Audio op-amp\n.subckt OPA1656"));
}
TEST(ui_ask_correction) {
    Person p; p.answer("MELANGE COMPONENT\nkind = Diode\nname = D77\nvfb = 0.3 ; page 2\ntrr = quick\nEND");
    CHECK(p.f().ask && !p.f().d.ready() && askProblems(p.f()).size() == 2 && p.f().d.name == "D77");
    CHECK(p.form("correct") && has(p.h.clip, "- trr = quick") && has(p.h.clip, "smaller current") && has(p.h.clip, "complete form again"));
    p.answer("MELANGE COMPONENT\nkind = Diode\nvfa = 0.22 ; page 2\nvfb = 0.3 ; page 2\ntrr = not given\nEND");
    CHECK(!p.f().ask && p.f().d.ready() && askProblems(p.f()).empty() && p.f().d.given.count("trr") == 0);
    p.form("ask"); p.answer("MELANGE COMPONENT\nkind = Logic chip\nin = A B\nout = Y\ncode = Y = A && B\ntable = begin\n0 1 = 0\n1 1 = 0\nend\nEND");   // measured, not as the table says
    CHECK(p.f().d.kind == "Logic chip" && p.f().d.given.count("vfa") == 0 && askProblems(p.f()).size() == 1 && has(askProblems(p.f())[0], "row 2"));
    for (const std::string& s : askProblems(p.f())) CHECK_MSG(has(s, "row 2"), s + p.f().d.kind);
    p.form("ask"); CHECK(p.form("correct") && has(p.h.clip, "row 2"));
}
TEST(ui_ask_a_spice_model_and_keys) {
    Person p; p.h.clip = "MELANGE COMPONENT\nkind = none\nname = GAIN10\nnote = Gain of ten\npin 1 = IN\npin 4 = GND\npin 11 = GND\nmodel = begin\n.subckt GAIN10 IN GND OUT\n* gain 10, page 4\nE1 x GND IN GND 10\nR1 x OUT 100\n.ends GAIN10\nend\nEND";
    p.form("spice"); p.a.key('V', { true, false, false }, false);   // on any page
    CHECK_MSG(!p.f().values && !p.f().ask && p.f().d.ready() && p.f().d.name == "GAIN10" && p.f().d.note == "Gain of ten", p.f().d.error);
    CHECK(p.f().d.drawing.pins[0].number == "1" && p.f().d.drawing.pins[1].number == "4/11");
    p.form("ask"); p.h.busy = true; p.form("question"); CHECK(p.a.ui.messageIsError); p.h.busy = false; p.answer(""); CHECK(p.a.ui.messageIsError && p.f().d.name == "GAIN10");
    p.form("clear"); CHECK(p.f().ask && !p.f().answered && p.f().d.text.empty()); p.form("save"); CHECK(p.f().open && p.a.ui.messageIsError);
}
TEST(ui_ask_layout) {
    Person p;
    for (const bool answered : { false, true }) for (const auto& [w, h] : { std::pair{ 1600.0f, 960.0f }, { 980.0f, 590.0f }, { 780.0f, 450.0f } }) {
        p.a.resizeSurface(Surface::Component, w, h); p.f().answered = answered; p.f().problems = { "x" }; const ComponentGeom g = componentGeom(p.a.ui); CHECK_MSG(g.help.h() >= 18, std::to_string(h) + " " + std::to_string(g.help.h()));
        for (size_t i = 0; i < g.buttons.size(); ++i) {
            const Rc& r = g.buttons[i].r;
            CHECK_MSG(r.w() > 20 && r.h() > 16 && r.x0 >= g.box.x0 && r.x1 <= g.box.x1 && r.y0 >= g.box.y0 && r.y1 <= g.box.y1, g.buttons[i].key + " " + std::to_string(w));
            for (size_t j = i + 1; j < g.buttons.size(); ++j) { const Rc& q = g.buttons[j].r; CHECK_MSG(r.x1 <= q.x0 || q.x1 <= r.x0 || r.y1 <= q.y0 || q.y1 <= r.y0, g.buttons[i].key + " over " + g.buttons[j].key); }
        }
    }
}
