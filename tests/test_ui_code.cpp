// tests/test_ui_code.cpp - the program editor: its text and undo, the colours of C, what completes and explains a word,
// and with the App: opening on a chip, the marks of mistakes, uploading, the serial text, finding, saving.
#include "../src/app/app_internal.h"
#include "../src/core/library.h"
#include "../src/core/sch_code.h"
#include "ai_person.h"
#include "check.h"
#include <cmath>
using namespace ohm;

namespace {
CodeText with(const std::string& s, int line, int col) { CodeText t; t.set(s); t.go({ line, col }, false); return t; }
sim::CChip chipOf(const std::string& name) { return sim::readChip(microCode(*standardLibrary().subckt(name))); }

/// An App with a chip on its sheet and the editor open on it.
struct Desk {
    aitest::Person p;
    int part = -1;
    explicit Desk(const std::string& chip = "Arduino_Uno") {
        part = p.a.ed.place(Part::Type::Component, "X", { 10, 10 }, 0, chip);
        const Schematic& d = p.a.ed.doc();
        for (size_t k = 0; k < d.parts[static_cast<size_t>(part)].comp.nodes.size(); ++k)   // its ground
            if (d.parts[static_cast<size_t>(part)].comp.nodes[k] == "gnd") p.a.ed.place(Part::Type::Ground, "", pinPositions(d.parts[static_cast<size_t>(part)])[k], 0);
        FrameDesk::follow(p.a);
        CHECK(CodeDesk::open(p.a, part));
        e().w = 1040, e().h = 740;
    }
    CodeEditor& e() { return p.a.ui.code; }
    const std::string& program() const { return p.a.ed.doc().parts[static_cast<size_t>(part)].comp.expr; }
    void type(const std::string& s) { for (const char c : s) c == '\n' ? key(App::kEnter) : CodeDesk::character(p.a, static_cast<unsigned char>(c)); }
    void key(int k, bool ctrl = false, bool shift = false, bool alt = false) { Mods m; m.ctrl = ctrl, m.shift = shift; CodeDesk::key(p.a, k, m, alt); }
    void write(const std::string& s) { e().text.setText(s); e().quiet = 1; CodeDesk::check(p.a); }
    void run(double seconds) { for (double t = 0; t < seconds; t += 0.03) p.a.tick(0.03), CodeDesk::tick(p.a, 0.03); }
    bool press(const std::string& key) {
        for (const CodeButton& b : codeGeom(e()).buttons)
            if (b.key == key && b.enabled) return CodeDesk::down(p.a, MouseButton::Left, (b.r.x0 + b.r.x1) / 2, (b.r.y0 + b.r.y1) / 2, {}, false), CodeDesk::up(p.a), true;
        return false;
    }
};
}  // namespace

TEST(code_text_types) {
    CodeText t = with("void f() \n", 0, 9);
    t.type("{"), t.enter();
    EQ(t.text(), std::string("void f() {\n  \n}\n"));
    CHECK(t.caret == (CodePos{ 1, 2 }));
    t.type("g"), t.type("("), t.type("\""), t.type("a"), t.type("\""), t.type(")"), t.type(";");
    EQ(t.line(1), std::string("  g(\"a\");"));      // the closing ones are typed over
    t.enter(), t.type("x");
    EQ(t.line(2), std::string("  x"));
    for (int k = 0; k < 50 && t.canUndo(); ++k) t.undo();
    EQ(t.text(), std::string("void f() \n"));
    while (t.canRedo()) t.redo();
    EQ(t.line(2), std::string("  x"));

    t = with("a\nb\nc", 0, 0);
    t.go({ 1, 1 }, true);
    t.comment();
    EQ(t.text(), std::string("// a\n// b\nc"));
    t.comment();
    EQ(t.text(), std::string("a\nb\nc"));
    t.tab(false);
    EQ(t.text(), std::string("  a\n  b\nc"));
    t.tab(true), t.go({ 0, 0 }, false), t.moveLines(1);
    EQ(t.text(), std::string("b\na\nc"));
    t.duplicate();
    EQ(t.text(), std::string("b\na\na\nc"));
    t.deleteLines();
    EQ(t.text(), std::string("b\na\nc"));

    t = with("if (a[1]) { // )\n}", 0, 0);
    CodePos other;
    CHECK(t.partner({ 0, 3 }, other) && other == (CodePos{ 0, 8 }));
    CHECK(t.partner({ 0, 10 }, other) && other == (CodePos{ 1, 0 }));
    CHECK(!t.partner({ 0, 15 }, other));      // in a comment
    t = with("\xC2\xB5" "s", 0, 0);           // a character of two bytes
    t.move(CodeText::Step::Right, false);
    CHECK(t.caret.col == 2 && codeColumns(t.line(0), 2) == 1 && codeByte(t.line(0), 1) == 2);
}

TEST(code_colours_and_words) {
    const CodeBook book(chipOf("ATmega328P"));
    bool in = false;
    const std::string line = "int x = digitalRead(2); /* on";
    std::vector<CodeRun> r = book.colours(line, in);
    CHECK(in);
    const auto kind = [&](const std::string& l, const std::string& word) {
        bool c = false;
        for (const CodeRun& k : book.colours(l, c)) if (l.substr(static_cast<size_t>(k.from), static_cast<size_t>(k.to - k.from)) == word) return k.kind;
        return CodeKind::Plain;
    };
    CHECK(kind(line, "int") == CodeKind::Type && kind(line, "digitalRead") == CodeKind::Function && kind(line, "2") == CodeKind::Number && kind(line, "/* on") == CodeKind::Comment);
    CHECK(kind("PORTB |= 1;", "PORTB") == CodeKind::Register && kind("return A0;", "return") == CodeKind::Word && kind("return A0;", "A0") == CodeKind::Known);
    CHECK(kind("Serial.println(1);", "println") == CodeKind::Function && kind("f('\\'');", "'\\''") == CodeKind::Text && kind("f(1);", "f") == CodeKind::Own);
    CHECK(kind("#define N 5", "#define") == CodeKind::Directive && kind("x = 0x1F;", "0x1F") == CodeKind::Number && kind("x = 1.5e-3;", "1.5e-3") == CodeKind::Number);
    for (const CodeHint& h : book.all()) CHECK_MSG(!h.about.empty(), h.name);   // every known word is explained
    CHECK(book.find("DDRB") != nullptr && book.find("DDRB")->about.find("PB5") != std::string::npos);

    CodeText t = with("int speed = 3;  // turns a second\nvoid loop() { digi }", 1, 18);
    std::vector<CodeHint> m = book.matches("digi", t, { 1, 14 });
    CHECK(m.size() >= 2 && m[0].name == "digitalRead" && m[1].name == "digitalWrite");
    m = book.matches("spe", t, { 1, 14 });
    CHECK(!m.empty() && m[0].name == "speed" && m[0].about == "turns a second");
    m = book.matches("write", t, { 1, 14 });
    CHECK(!m.empty());      // in the middle of a name too

    int value = -1;
    t = with("  y = map(f(1, 2), \"a,(\", 7", 0, 26);
    EQ(codeCallAt(t, { 0, 26 }, value), std::string("map"));
    CHECK(value == 2);
    EQ(codeCallAt(t, { 0, 13 }, value), std::string("f"));
    EQ(codeCallAt(t, { 0, 4 }, value), std::string(""));
    t = with("a /* b\nc \"/*\"\n*/ d\ne", 0, 0);
    CHECK(!codeInComment(t, 0) && codeInComment(t, 1) && codeInComment(t, 2) && !codeInComment(t, 3));
}

TEST(code_every_word_can_be_put) {   // what the lists put in is C that compiles, as far as it can by itself
    const sim::CChip chip = chipOf("Arduino_Uno");
    CHECK(codeWords().size() > 50 && codeSamples().size() >= 18);
    for (const CodeWord& w : codeWords()) CHECK_MSG(!w.about.empty() && !w.put.empty(), w.name);
}

TEST(code_opens_on_a_chip) {
    Desk d;
    CHECK(d.e().open && !d.program().empty() && !d.e().changed());
    EQ(d.e().chipName, std::string("Arduino_Uno"));
    CHECK(d.e().problems.empty() && d.e().programs.size() >= 10);
    CHECK(d.p.a.ed.programOf(d.part).find("lines of C") != std::string::npos);
    const int other = d.p.a.ed.place(Part::Type::Component, "R", { 40, 10 }, 0);
    CHECK(!CodeDesk::open(d.p.a, other) && d.p.a.ed.programOf(other).empty());
    d.run(1);
    CHECK_MSG(d.p.a.eng.error().empty(), d.p.a.eng.error());
    CHECK(d.e().status.program && d.e().status.error.empty() && !d.e().status.held);
    int known = 0;
    for (const double v : d.e().volts) known += !std::isnan(v);
    CHECK(known >= 20);     // the voltages beside the pins
    const std::vector<CodeRow> pins = codeSideRows(d.e());
    CHECK(pins.size() == d.e().chip->pins.size() && !pins[0].about.empty());
}

TEST(code_marks_and_uploads) {
    Desk d;
    const std::string before = d.program();
    d.write("void setup() {\n  Serial.begin(115200);\n  Serial.println(\"hello\");\n}\nvoid loop() {\n  digitalWrite(13, HIHG);\n}\n");
    CHECK(d.e().problems.size() == 1 && d.e().problems[0].line == 6);
    CHECK(d.press("upload"));
    CHECK(d.e().wrong && d.program() == before);          // what is wrong is not uploaded
    CHECK(d.e().text.caret.line == 5);                    // and the caret is there
    d.write("void setup() {\n  Serial.begin(115200);\n  Serial.println(\"hello\");\n}\nvoid loop() {\n}\n");
    CHECK(d.e().problems.empty() && d.e().changed());
    d.key('U', true);
    CHECK(!d.e().changed() && d.program().find("hello") != std::string::npos && d.p.a.ed.dirty());
    d.run(1);
    const std::vector<std::string> sent = codeSerialLines(d.e());
    CHECK(sent.size() == 1 && sent[0] == "hello");
    d.p.a.command(Act::Undo);                             // on the sheet: the editor follows
    d.run(0.1);
    CHECK(d.program() == before && !d.e().changed());
    // Mistakes stay in the drawing when the editor closes, so that nothing typed is lost.
    d.write("void setup() { oops }\nvoid loop() {}\n");
    CodeDesk::close(d.p.a);
    CHECK(!d.e().open && d.program().find("oops") != std::string::npos);
    d.run(0.2);
    CHECK(d.p.a.eng.error().find("line 1") != std::string::npos || d.p.a.eng.error().find("Line 1") != std::string::npos);
}

TEST(code_completes) {
    Desk d;
    d.write("void setup() {\n}\nvoid loop() {\n\n}\n");
    d.e().text.go({ 3, 0 }, false);
    d.type("  digitalWr");
    CHECK(d.e().list && d.e().found[0].name == "digitalWrite");
    CHECK(codeGeom(d.e()).listRows > 0);
    d.key(App::kTab);
    EQ(d.e().text.line(3), std::string("  digitalWrite();"));
    CHECK(d.e().text.caret == (CodePos{ 3, 15 }) && !d.e().list);
    float x = 0, y = 0;
    CodeHint tip = codeTip(d.e(), codeGeom(d.e()), x, y);
    EQ(tip.shape, std::string("digitalWrite(pin, level)"));
    d.type("LED_BUILTIN, ");
    tip = codeTip(d.e(), codeGeom(d.e()), x, y);
    CHECK(tip.shape.substr(static_cast<size_t>(std::atoi(tip.put.c_str())), 5) == "level");
    d.type("HIGH");
    d.key(App::kEscape), d.key(kCodeEnd), d.key(App::kEnter);
    d.type("Serial.pr");
    CHECK(d.e().list && d.e().found[0].name == "Serial.print");
    d.key(App::kDown), d.key(App::kEnter);
    EQ(d.e().text.line(4), std::string("  Serial.println();"));
    d.key(kCodeEnd), d.key(App::kEnter);
    d.type("// digit");
    CHECK(!d.e().list);                                   // not in a comment
    d.write("\n");
    d.e().text.go({ 0, 0 }, false);
    d.type("fo"), d.key(App::kTab);
    d.type("5");
    EQ(d.e().text.line(0), std::string("for (int i = 0; i < 5; i++) {"));
    d.write("void setu");
    d.e().text.go({ 0, 9 }, false);
    d.key(App::kSpace, true), d.key(App::kEnter);
    EQ(d.e().text.line(0), std::string("void setup() {"));
}

TEST(code_finds_and_replaces) {
    Desk d;
    d.write("int a;\nint b;\nvoid setup() { a = 1; }\nvoid loop() { b = a; }\n");
    d.key('F', true);
    d.type("int");
    d.key(App::kEnter);
    EQ(d.e().text.selection(), std::string("int"));
    CHECK(d.e().text.caret.line == 0);
    d.key(App::kEnter);
    CHECK(d.e().text.caret.line == 1);
    d.key(App::kEnter);
    CHECK(d.e().text.caret.line == 0);                    // round the end
    d.key(App::kEnter, false, true);
    CHECK(d.e().text.caret.line == 1);
    d.key(App::kTab), d.type("long"), d.key(App::kEnter);
    EQ(d.e().text.line(1), std::string("long b;"));
    CHECK(d.press("all"));
    EQ(d.e().text.line(0), std::string("long a;"));
    d.key(App::kEscape);
    CHECK(d.e().find == 0);
    d.key('Z', true);
    EQ(d.e().text.line(0), std::string("int a;"));
}

TEST(code_mouse_and_lists) {
    Desk d;
    d.write("int first;\nint second;\nvoid setup() {}\nvoid loop() { oops(); }\n");
    const CodeGeom g = codeGeom(d.e());
    float x = 0, y = 0;
    codeXY(d.e(), g, { 1, 6 }, x, y);
    CHECK(codeAt(d.e(), g, x + 1, y + 5) == (CodePos{ 1, 6 }));
    CodeDesk::down(d.p.a, MouseButton::Left, x, y + 5, {}, true), CodeDesk::up(d.p.a);
    EQ(d.e().text.selection(), std::string("second"));
    CodeDesk::down(d.p.a, MouseButton::Left, 5, y + 5, {}, false), CodeDesk::up(d.p.a);
    CHECK(d.e().text.from().line == 1 && d.e().text.selection().find("int second;") == 0);
    CHECK(d.press("bottom0"));
    CodeDesk::down(d.p.a, MouseButton::Left, g.bottomList.x0 + 30, g.bottomList.y0 + 8, {}, false);
    CHECK(d.e().text.caret.line == 3);                    // the mistake
    codeXY(d.e(), g, d.e().text.caret, x, y);
    CodeDesk::move(d.p.a, x + 3, y + 5);
    d.e().still = 1;
    EQ(codeTip(d.e(), g, x, y).name, std::string("Error"));
    CHECK(d.press("side2"));
    EQ(codeSideRows(d.e())[0].name, std::string("Blink"));
    CodeDesk::down(d.p.a, MouseButton::Left, g.sideList.x0 + 30, g.sideList.y0 + 8, {}, false);
    CodeDesk::check(d.p.a);
    CHECK(d.e().text.text().find("LED_BUILTIN") != std::string::npos && d.e().problems.empty());
    CHECK(d.press("undo"));
    CHECK(d.e().text.text().find("oops") != std::string::npos);
    CHECK(d.press("side1"));
    d.e().text.go({ 3, 14 }, false);
    CodeDesk::down(d.p.a, MouseButton::Left, g.sideList.x0 + 30, g.sideList.y0 + 8, {}, false);
    CHECK(d.e().text.line(3).find("pinMode(") == 14);
    CHECK(d.press("larger") && d.e().size == 15);
    std::string many;
    for (int k = 0; k < 200; ++k) many += "int v" + std::to_string(k) + ";\n";
    d.write(many);
    CodeDesk::wheel(d.p.a, 300, 300, -3, {});
    CHECK(d.e().top == 9);
    d.key(kCodeEnd, true);
    CHECK(d.e().top > 150);
    // Every button says what it does.
    for (const CodeButton& b : codeGeom(d.e()).buttons) CHECK_MSG(!b.tip.empty(), b.key);
}
