// tests/test_sketch.cpp - the C++ of Arduino sketches: what classes, references, functions of one name and String work
// out, the libraries of lib/Code/Libraries at the pins, and what is said of what is not there.
#include "../src/core/sch_code.h"
#include "../src/core/sim_c_run.h"
#include "check.h"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
using namespace ohm::sim;
namespace {
const char* const kUno = "chip Uno AVR\ncore int=2 pointer=2 double=4 word=1\nclock 16meg\nmemory ram=2048 flash=32768\nadc bits=10 time=104u channels\npins latchpulls\n"
    "pin D0 number=0\npin D1 number=1\npin D2 number=2\npin D3 number=3\npin D4 number=4\npin D5 number=5\npin D6 number=6\npin A0 number=14 adc=0\nserial tx=D1 rx=D0\ndefine LED_BUILTIN 6\ndefine A0 14\n";
const char* const kArm = "chip Arm ARM\ncore int=4 pointer=4 double=8 word=4 op=1 mem=2 branch=2 call=8 mul=1 div=12 fadd=40 fmul=40 fdiv=150 io=2 digital=30\nclock 72meg\nmemory ram=20000 flash=65536\n"
    "pin PA0 number=0 adc=0\npin PA1 number=1\n";
struct Pins : CPins {
    double v[8] = {};
    bool level(int p) const override { return v[p] > 0.5; }
    double share(int p, std::int64_t) const override { return v[p]; }
    double supply(std::int64_t) const override { return 5; }
};
void libraries() {
    static const bool read = [] { std::vector<std::string> w; ohm::readCodeSamples({ std::string(MELANGE_SOURCE) + "/lib/Code" }, w); return w.empty(); }();
    CHECK(read);
}
struct Run {
    CResult r; CMachine m; CState s; Pins pins;
    struct Edge { double at; int pin; bool level; };
    std::vector<Edge> edges;
    Run(const std::string& text, const char* chip = kUno) : r((libraries(), compileC(text, readChip(chip)))), m(readChip(chip), r.code) { m.reset(s, 0); }
    void go(double seconds) {
        const auto end = static_cast<std::int64_t>(seconds * m.chip().clock);
        std::vector<int> was;
        while (s.cycles < end) {
            was.clear();
            for (const CState::Pin& p : s.pins) was.push_back(p.drive == CState::Pin::Push ? p.level : -1);
            m.run(s, end, pins);
            for (size_t k = 0; k < was.size(); ++k)
                if (const int now = s.pins[k].drive == CState::Pin::Push ? s.pins[k].level : -1; now >= 0 && now != was[k]) edges.push_back({ static_cast<double>(s.cycles) / m.chip().clock, static_cast<int>(k), now != 0 });
        }
    }
    std::string why() const { std::string t; for (const CProblem& p : r.problems) t += std::to_string(p.line) + ": " + p.text + "\n"; return t + s.error; }
    std::string said(double seconds = 1) { go(seconds); return r.code != nullptr && s.error.empty() ? s.said : why(); }
};
/// What it prints, the same on a chip with an int of 16 and of 32 bits.
std::string prints(const std::string& body, const std::string& before = "") {
    const std::string t = before + "\nvoid setup() { " + body + " }\nvoid loop() { }";
    const std::string a = Run(t).said(), b = Run(t, kArm).said();
    return a == b ? a : a + " | " + b;
}
bool says(const std::string& text, const std::string& part) {
    libraries();
    const CResult r = compileC(text, readChip(kUno));
    const std::string p = r.problems.empty() ? "" : std::to_string(r.problems[0].line) + ": " + r.problems[0].text;
    if (p.find(part) == std::string::npos) std::printf("  says: %s\n", p.c_str());
    return p.find(part) != std::string::npos;
}
}  // namespace

TEST(sketch_references_and_overloads) {
    EQ(prints("int a = 1, b = 2; change(a, b); Serial.print(a); Serial.print(b); int& r = a; r += 5; Serial.print(a);", "void change(int& a, int& b) { int t = a; a = b; b = t; }"), "217");
    EQ(prints("Serial.print(f(1)); Serial.print(f(1.5)); Serial.print(f(\"x\")); Serial.print(f(1, 2)); Serial.print(f('c'));", "int f(long x) { return 1; } int f(double x) { return 2; } int f(const char* s) { return 3; } int f(int a, int b) { return 4; } int f(char c) { return 5; }"), "12345");
    EQ(prints("Serial.print(g(1)); Serial.print(' '); Serial.print(g(1, 2)); Serial.print(' '); Serial.print(g(1, 2, 3));", "int g(int a, int b = 10, int c = 100); int g(int a, int b, int c) { return a + b + c; }"), "111 103 6");
    EQ(prints("P p; p.x = 3; p.y = 4; Serial.print(sum(p)); Serial.print(p.x); twice(p); Serial.print(p.x);", "struct P { int x, y; }; int sum(P p) { p.x += 10; return p.x + p.y; } void twice(P& p) { p.x *= 2; }"), "1736");   // a copy, and the thing itself
    EQ(prints("Serial.print(half(7)); const int k = 5; Serial.print(half(k)); int v[] = { 1, 2, 3 }; for (int& x : v) x *= 2; for (auto x : v) Serial.print(x); auto z = 1.5; Serial.print(z);", "double half(const double& x) { return x / 2; }"), "3.502.502461.50");
    EQ(prints("Mode m = Mode::Run; Serial.print(m == Mode::Run); Serial.print((int) Mode::Stop); switch (m) { case Mode::Idle: Serial.print('i'); break; case Mode::Run: Serial.print('r'); break; } Serial.print(static_cast<int>(3.9)); Serial.print(B101); Serial.print(int(2.7));", "enum class Mode : uint8_t { Idle, Run, Stop = 7 };"), "17r352");
    EQ(prints("int x{4}; int y(5); Serial.print(x * y);"), "20");
}

TEST(sketch_classes) {
    const std::string counter = "class Counter { int n; const char* name; static const int kStep = 2; public: Counter(const char* s, int from = 5) : n(from), name(s) { } void up() { n += kStep; } int value() const { return n; } void show(); Counter& other; };";
    CHECK(says(counter + "void setup() { } void loop() { }", "reference cannot be a field"));
    const std::string good = "class Counter { int n; const char* name; static const int kStep = 2; public: Counter(const char* s, int from = 5) : n(from), name(s) { } void up() { n += kStep; } int value() const { return n; } void show(); }; void Counter::show() { Serial.print(name); Serial.print(this->n); }\nCounter a(\"a\"), b(\"b\", 100); Counter many[] = { Counter(\"x\", 1), { \"y\", 2 } };";
    EQ(prints("a.up(); b.up(); a.show(); b.show(); Counter c(\"c\"); c.up(); c.show(); Counter* p = &c; p->up(); Serial.print(p->value()); for (int k = 0; k < 2; k++) many[k].show();", good), "a7b102c79x1y2");
    EQ(prints("Lamp l; l.on(); Serial.print(l.pin); Serial.print(l.lit); Lamp two[2]; Serial.print(two[1].pin); Dimmer d(9); d.on(); d.set(40); Serial.print(d.pin); Serial.print(d.level); Serial.print(d.lit);",
              "struct Lamp { int pin = 13; bool lit = false; void on() { lit = true; } }; class Dimmer : public Lamp { public: int level; Dimmer(int p) : level(1) { pin = p; } void set(int l) { level = l; } };"), "131139401");
    EQ(prints("Box b(3); Serial.print(b.a.v); Serial.print(b.b.v); Serial.print(b.sum());", "struct A { int v; A(int x) { v = x * 2; } }; struct Box { A a, b; Box(int n) : a(n), b(n + 1) { } int sum() { return plus(a) + plus(b); } int plus(A& x) { return x.v; } };"), "6814");
    CHECK(says("class A { virtual void f(); }; void setup() { } void loop() { }", "virtual is C++"));
    CHECK(says("struct A { int x; }; A a; void setup() { a.go(); } void loop() { }", "A has no function go"));
    CHECK(says("struct A { A(int x) { } }; A a; void setup() { } void loop() { }", "A takes 1 value, not 0"));
    CHECK(says("void f(int& x) { } void setup() { f(3); } void loop() { }", "A variable of type int is expected"));
}

TEST(sketch_string) {
    EQ(prints("String s = \"ab\"; s += 'c'; s += 12; String t = s + \"-\" + 1.5; Serial.print(t); Serial.print(t.length()); Serial.print(s == \"abc12\"); Serial.print(s != t); Serial.print(String(255, HEX) + String(3.14159, 3));"), "abc12-1.501011FF3.142");
    EQ(prints("String s = \"  Hello World \"; s.trim(); Serial.print(s + '|'); s.toUpperCase(); Serial.print(s.substring(6)); Serial.print(s.substring(0, 2)); Serial.print(s.indexOf('O')); Serial.print(s.indexOf(\"O\", 5)); Serial.print(s.lastIndexOf('L')); s.replace(\"L\", \"--\"); Serial.print(s); Serial.print(s[1]); s.remove(1, 8); Serial.print(s);"),
       "Hello World|WORLDHE479HE----O WOR--DEHOR--D");
    EQ(prints("String s = \"42.5 V\"; Serial.print(s.toInt() + 1); Serial.print(s.toFloat() * 2); Serial.print(s.startsWith(\"42\")); Serial.print(s.endsWith(\"A\")); char b[10]; s.toCharArray(b, 5); Serial.print(b); Serial.print(strlen(s.c_str())); String e; Serial.print(e.length()); Serial.print(e + \"!\"); Serial.print(e.c_str());"), "4385.001042.560!");
    EQ(prints("String names[] = { \"one\", \"two\" }; for (String n : names) Serial.print(n); Tag t; t.name = names[1]; Tag u = t; t.name = \"x\"; Serial.print(u.name + t.name); Serial.print(pick(true) + pick(false)); Serial.print(1 > 2 ? String(\"a\") : \"b\");", "struct Tag { String name; int n; }; String pick(bool a) { if (a) return \"yes\"; return String(\"no\"); }"), "onetwotwoxyesnob");
    // Its texts are forgotten when nobody names them: thousands of them in 2 KB of RAM.
    EQ(Run("String all = \"\"; void setup() { for (int k = 0; k < 5000; k++) { String s = \"number \" + String(k); all = s; } Serial.print(all); } void loop() { }").said(3), "number 4999");
    const std::string full = Run("String all = \"\"; void setup() { for (;;) all += \"0123456789\"; } void loop() { }").said(3);
    CHECK_MSG(full.find("texts of String need more") != std::string::npos, full);
    CHECK(says("void setup() { String s = \"5\"; int x = s; } void loop() { }", "use its toInt()") && says("void setup() { String s = \"5\"; printf(\"%s\", s); } void loop() { }", ".c_str()"));
}

TEST(sketch_reads_serial) {   // "get 3.5 -42\n" comes in at 9600 baud
    Run r("float a; int b; String rest; void setup() { Serial.begin(9600); a = Serial.parseFloat(); b = Serial.parseInt(); rest = Serial.readStringUntil('\\n'); Serial.print(a); Serial.print('/'); Serial.print(b); Serial.print('/'); Serial.print(rest); rest = Serial.readString(); Serial.print(rest.length()); } void loop() { }");
    const std::string in = "get 3.5 -42 ok\n";
    r.pins.v[0] = 1; r.go(0.01);
    for (const char c : in)
        for (int k = 0; k < 10; ++k) r.pins.v[0] = k == 0 ? 0 : k == 9 ? 1 : (c >> (k - 1)) & 1, r.go(static_cast<double>(r.s.cycles) / 16e6 + 1 / 9600.0);
    EQ(r.said(3), "3.50/-42/ ok0");
    EQ(prints("char b[20]; itoa(-255, b, 10); Serial.print(b); utoa(255, b, 16); Serial.print(b); dtostrf(3.14159, 7, 2, b); Serial.print(b); char list[] = \"a,b;c\"; for (char* p = strtok(list, \",;\"); p != NULL; p = strtok(NULL, \",;\")) Serial.print(p); Serial.print(strstr(\"hello\", \"ll\")); Serial.print(atol(\"-70000\"));"), "-255ff   3.14abcllo-70000");
}

TEST(sketch_servo) {   // pulses every 20 ms: 544 us at 0 degrees, 1472 at 90, 2400 at 180
    Run r("#include <Servo.h>\nServo s; void setup() { s.attach(3); s.write(0); delay(100); s.write(90); delay(100); s.write(180); delay(100); Serial.print(s.read()); s.writeMicroseconds(1000); delay(50); s.detach(); } void loop() { }");
    r.go(0.5); EQ(r.why(), "");
    EQ(r.s.said, "180");
    double up = -1, before = -1; std::vector<std::pair<double, double>> pulses;
    for (const Run::Edge& e : r.edges) { if (e.pin != 3) continue; if (e.level) { if (up >= 0) before = up; up = e.at; } else if (up >= 0) pulses.push_back({ up, e.at - up }); }
    (void) before; CHECK(pulses.size() >= 15);
    const auto at = [&](double t) { double w = 0; for (const auto& [from, width] : pulses) if (from < t) w = width; return w * 1e6; };
    NEAR(at(0.09), 544, 1); NEAR(at(0.19), 1472, 1); NEAR(at(0.29), 2400, 1); NEAR(at(0.345), 1000, 1);
    for (size_t k = 1; k + 1 < pulses.size(); ++k) NEAR(pulses[k].first - pulses[k - 1].first, 0.02, 2e-6);
}

TEST(sketch_software_serial) {   // sends real bits at its pin, and hears them at another
    Run r("#include <SoftwareSerial.h>\nSoftwareSerial port(2, 3); void setup() { port.begin(9600); port.print(\"Hi\"); port.println(42); } void loop() { while (port.available()) Serial.write(port.read()); }");
    r.pins.v[2] = 1;
    double t = 0;
    while (t < 0.1) { r.go(t += 2e-6); r.pins.v[2] = r.s.pins[3].drive == CState::Pin::Push ? r.s.pins[3].level : 1; }   // tx tied to rx: deaf while it sends
    EQ(r.why(), "");
    std::string got; std::vector<Run::Edge> e;
    for (const Run::Edge& k : r.edges) if (k.pin == 3) e.push_back(k);
    const auto level = [&](double at) { bool l = true; for (const Run::Edge& k : e) if (k.at <= at) l = k.level; return l; };
    for (double at = 0; at < 0.09;) {
        double start = -1; for (const Run::Edge& k : e) if (k.at > at && !k.level) { start = k.at; break; }
        if (start < 0) break;
        int c = 0; for (int k = 0; k < 8; ++k) c |= (level(start + (k + 1.5) / 9600) ? 1 : 0) << k;
        got += static_cast<char>(c); at = start + 9.4 / 9600;
    }
    EQ(got, "Hi42\r\n");
    Run in("#include <SoftwareSerial.h>\nSoftwareSerial port(2, 3); void setup() { port.begin(4800); } void loop() { if (port.available()) Serial.write(port.read()); }");
    in.pins.v[2] = 1; in.go(0.01);
    for (const char c : std::string("Uno?")) for (int k = 0; k < 10; ++k) in.pins.v[2] = k == 0 ? 0 : k == 9 ? 1 : (c >> (k - 1)) & 1, in.go(static_cast<double>(in.s.cycles) / 16e6 + 1 / 4800.0);
    EQ(in.said(0.1), "Uno?");
}

TEST(sketch_lcd) {   // what a display with an HD44780 reads: 4 bits at each falling edge of enable
    Run r("#include <LiquidCrystal.h>\nLiquidCrystal lcd(2, 3, 4, 5, 6, 0); void setup() { lcd.begin(16, 2); lcd.print(\"Hi \"); lcd.setCursor(4, 1); lcd.print(2.5, 1); } void loop() { }");
    r.go(0.2); EQ(r.why(), "");
    bool l[8] = {}; std::string shown; std::vector<int> commands; int high = -1, skip = 4;
    for (const Run::Edge& e : r.edges) {
        const bool was = l[e.pin];
        l[e.pin] = e.level;
        if (e.pin != 3 || e.level || !was) continue;
        const int four = l[4] | l[5] << 1 | l[6] << 2 | l[0] << 3;
        if (skip > 0) { --skip; continue; }   // 3 3 3 2
        if (high < 0) { high = four; continue; }
        if (l[2]) shown += static_cast<char>(high << 4 | four); else commands.push_back(high << 4 | four);
        high = -1;
    }
    EQ(shown, "Hi 2.5"); CHECK(commands.size() == 5 && commands[0] == 0x28 && commands[2] == 1 && commands[4] == 0xC4);
}

TEST(sketch_eeprom_stays) {
    Run r("#include <EEPROM.h>\nvoid setup() { int n = EEPROM.read(3); EEPROM.write(3, n + 1); Serial.print(n); Serial.print(' '); } void loop() { }");
    r.go(0.02); r.m.reset(r.s, r.s.cycles); r.go(0.04); r.m.reset(r.s, r.s.cycles);
    EQ(r.said(0.06), "255 0 1 ");
}

TEST(sketch_typical_ones) {   // sketches as people write them, each of which has to run
    std::ifstream lib(std::string(MELANGE_SOURCE) + "/lib/Microcontrollers.lib", std::ios::binary);
    std::stringstream all;
    all << lib.rdbuf();
    std::string uno = all.str().substr(all.str().find("chip Arduino_Uno"));
    uno.resize(uno.find("\n."));
    int n = 0;
    for (const auto& f : std::filesystem::directory_iterator(std::string(MELANGE_SOURCE) + "/tests/sketches")) {
        if (f.path().extension() != ".ino") continue;
        std::ifstream in(f.path(), std::ios::binary); std::stringstream t; t << in.rdbuf();
        Run r(t.str(), uno.c_str()); r.pins.v[0] = 1; r.go(0.3); ++n;
        CHECK_MSG(r.why().empty(), f.path().filename().string() + ": " + r.why());
    }
    CHECK(n >= 14);
}

TEST(sketch_what_is_missing) {
    CHECK(says("#include <Wire.h>\nvoid setup() { } void loop() { }", "Wire.h works a part of the chip"));
    CHECK(says("#include <Adafruit_SSD1306.h>\nvoid setup() { } void loop() { }", "1: Melange does not have the library Adafruit_SSD1306.h; it has EEPROM.h"));
    CHECK(says("\n#include \"config.h\"\nvoid setup() { } void loop() { }", "2: There is no config.h here"));
    CHECK(says("#include <Servo.h>\nServo s;\nvoid setup() { s.turn(5); } void loop() { }", "3: Servo has no function turn"));
    std::map<std::string, std::string> all = cHeaders(), bad = all;
    bad["Bad.h"] = "int a;\nint f() { return b; }\n"; setCHeaders(bad);
    CHECK(says("#include <Bad.h>\nvoid setup() { } void loop() { }", "1: Bad.h, line 2: b is not declared"));
    setCHeaders(all);
}
