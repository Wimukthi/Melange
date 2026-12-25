// tests/test_c.cpp - C for the microcontrollers: what programs work out, what the compiler says about mistakes, and the
// times of pins.  A small machine without a circuit runs them.
#include "../src/core/sim_c_run.h"
#include "check.h"
#include <cmath>
using namespace ohm::sim;
namespace {
const char* const kAvr = "chip Test AVR\ncore int=2 pointer=2 double=4 word=1\nclock 16meg\nadc bits=10 time=104u channels\npins latchpulls\n"
    "pin PB0 number=0\npin PB1 number=1 pwm\npin PB2 number=2\npin PB3 number=3\npin PC0 number=14 adc=0\nserial tx=PB1 rx=PB0\n"
    "port PORTB out PB0 PB1 PB2 PB3\nport DDRB dir PB0 PB1 PB2 PB3\nport PINB in PB0 PB1 PB2 PB3\nbits PORTBbits.RB PORTB\ndefine LED_BUILTIN 3\ndefine PB3 3\n";
const char* const kArm = "chip Arm ARM\ncore int=4 pointer=4 double=8 word=4 op=1 mem=2 branch=2 call=8 mul=1 div=12 fadd=40 fmul=40 fdiv=150 io=2 digital=30\nclock 72meg\nmemory ram=20000 flash=65536\n"
    "pin PA0 number=0 adc=0\npin PA1 number=1\nport GPIOA->ODR out PA0 PA1\n";
struct Pins : CPins {
    double v[8] = {};
    bool level(int p) const override { return v[p] > 0.5; }
    double share(int p, std::int64_t) const override { return v[p]; }
    double supply(std::int64_t) const override { return 5; }
};
struct Run {
    CResult r; CMachine m; CState s; Pins pins;
    Run(const std::string& text, const char* chip = kAvr) : r(compileC(text, readChip(chip))), m(readChip(chip), r.code) { m.reset(s, 0); }
    void go(double seconds) { const auto end = static_cast<std::int64_t>(seconds * m.chip().clock); while (s.cycles < end) m.run(s, end, pins); }
    std::string why() const { std::string t; for (const CProblem& p : r.problems) t += std::to_string(p.line) + ": " + p.text + "\n"; return t + s.error; }
};
/// What a main() prints.
std::string prints(const std::string& body, const char* chip = kAvr, const std::string& before = "") {
    Run r(before + "\nint main() { " + body + " }", chip);
    r.go(1);
    return r.r.code != nullptr && r.s.error.empty() ? r.s.said : r.why();
}
std::string problem(const std::string& text) { const CResult r = compileC(text, readChip(kAvr)); return r.problems.empty() ? "" : std::to_string(r.problems[0].line) + ": " + r.problems[0].text; }
bool says(const std::string& text, const std::string& part) { const std::string p = problem(text); if (p.find(part) != std::string::npos) return true; std::printf("  says: %s\n", p.c_str()); return false; }
}  // namespace

TEST(c_numbers) {
    EQ(prints("printf(\"%d %d %d %d\", 7 / 2, -7 / 2, -7 % 3, 1 + 2 * 3);"), "3 -3 -1 7");
    EQ(prints("int a = 32767; a++; unsigned b = 0; b--; printf(\"%d %u\", a, b);"), "-32768 65535");           // 16 bits
    EQ(prints("int a = 32767; a++; printf(\"%d\", a);", kArm), "32768");
    EQ(prints("uint8_t a = 250; a += 10; int8_t b = 127; b++; printf(\"%d %d\", a, b);"), "4 -128");
    EQ(prints("long a = 100000L * 3; unsigned long b = 4000000000UL; printf(\"%ld %lu\", a, b);"), "300000 4000000000");
    EQ(prints("int x = 5; printf(\"%d %d %d %d\", x << 3, 0xF0 >> 4, ~x, x ^ 1);"), "40 15 -6 4");
    EQ(prints("float f = 1.0 / 3; printf(\"%.4f %d %.1f\", f, (int) 3.99, 7 / 2.0);"), "0.3333 3 3.5");
    EQ(prints("double d = 0.1; printf(\"%d %d\", (int) sizeof(d), (int) sizeof(int));"), "4 2");
    EQ(prints("double d = 0.1; printf(\"%d %d\", (int) sizeof(d), (int) sizeof(int));", kArm), "8 4");
    EQ(prints("int a = -1; unsigned b = 1; printf(\"%d %d\", a > b, a < 1);"), "1 1");                         // C's trap
    EQ(prints("printf(\"%d %d\", 'A' + 1, '\\n'); char c = 'x'; Serial.print(c); Serial.print(65); Serial.print(255, HEX); Serial.println(1.5, 3);"), "66 10x65FF1.500\r\n");
    EQ(prints("printf(\"%5d|%-4d|%04X|%s|%c|%%\", 42, 7, 0xBEEF, \"hey\", 'z');"), "   42|7   |BEEF|hey|z|%");
    EQ(prints("printf(\"%ld %ld\", (long) (sqrt(2) * 10000), map(512, 0, 1023, 0, 255)); printf(\" %d\", max(3, 9) - min(3, 9) + abs(-4) + constrain(50, 0, 10));"), "14142 127 20");
}

TEST(c_flow) {
    EQ(prints("int s = 0; for (int i = 1; i <= 10; i++) { if (i == 3) continue; if (i == 9) break; s += i; } printf(\"%d\", s);"), "33");
    EQ(prints("int n = 0; while (n < 5) n++; do n--; while (n > 2); printf(\"%d\", n);"), "2");
    EQ(prints("for (int i = 0; i < 5; i++) switch (i) { case 1: Serial.print('a'); case 2: Serial.print('b'); break; case 4: { Serial.print('d'); break; } default: Serial.print('-'); }"), "-abb-d");
    EQ(prints("int a = 0, b = 0; if (a && ++b) b = 9; if (!a || ++b) a = 1; printf(\"%d %d %d\", a, b, a ? 7 : 8);"), "1 0 7");
    EQ(prints("int i = 0; again: i++; if (i < 4) goto again; printf(\"%d\", i);"), "4");
    EQ(prints("printf(\"%ld %d\", fact(10), fib(15));", kAvr, "long fact(int n) { return n < 2 ? 1 : n * fact(n - 1); } int fib(int n) { if (n < 2) return n; return fib(n - 1) + fib(n - 2); }"), "3628800 610");
    EQ(prints("printf(\"%d\", late(4));} int late(int x) { return x * 2;"), "8");   // used before it is declared
    EQ(prints("int x = 1; { int x = 2; x++; } for (int x = 5; x < 6; x++); printf(\"%d\", x);"), "1");
}

TEST(c_memory) {
    EQ(prints("int a[5] = { 1, 2, 3 }; int* p = a; p += 2; *p = 9; p[1] = 4; printf(\"%d %d %d %d %d\", a[2], a[3], a[4], (int) (p - a), (int) sizeof(a));"), "9 4 0 2 10");
    EQ(prints("char t[] = \"abc\"; t[1] = 'X'; char u[20]; strcpy(u, t); strcat(u, \"def\"); printf(\"%s %d %d\", u, (int) strlen(u), strcmp(\"a\", \"b\"));"), "aXcdef 6 -1");
    EQ(prints("struct P q = { 3, 4.5, { 7, 8 } }; move(&q); struct P r = q; r.x++; printf(\"%d %.1f %d %d\", q.x, q.y, q.z[1], r.x);", kAvr, "struct P { int x; float y; char z[2]; }; void move(struct P* p) { p->x += 10; p->z[1] = p->x; }"), "13 4.5 13 14");
    EQ(prints("printf(\"%d %d %d %s\", t[1][2], sum, squares[3], names[1]);", kAvr, "int t[2][3] = { { 1, 2, 3 }, { 4, 5, 6 } }; const int k = 3; int sum = k * 2; const uint8_t squares[] = { 0, 1, 4, 9 }; const char* names[] = { \"one\", \"two\" };"), "6 6 9 two");
    EQ(prints("printf(\"%d %d %d\", ops[0](5, 3), ops[1](5, 3), go(sub));", kAvr, "int add(int a, int b) { return a + b; } int sub(int a, int b) { return a - b; } int (*ops[2])(int, int) = { add, sub }; int go(int (*f)(int, int)) { return f(9, 1); }"), "8 2 8");
    EQ(prints("next(); next(); printf(\"%d %d %d\", next(), GREEN, FIVE);", kAvr, "enum Colour { RED, GREEN, BLUE = 5 }; typedef enum { FOUR = 4, FIVE } More; int next() { static int n = 10; return ++n; }"), "13 1 5");
    EQ(prints("char b[8]; int n = snprintf(b, sizeof b, \"%d-%d\", 12345, 678); printf(\"%s %d\", b, n); memset(b, 'z', 3); b[3] = 0; printf(\"%s\", b);"), "12345-6 9zzz");
}

TEST(c_preprocessor) {
    EQ(prints("printf(\"%d %d %s\", TWICE(3 + 1), VALUE, STR(hello));", kAvr, "#define TWICE(x) ((x) * 2)\n#define A 5\n#if A > 3 && defined(A)\n#define VALUE (A + 1)\n#else\n#define VALUE 0\n#endif\n#define STR(x) #x\n#include <Arduino.h>\n#ifdef NOPE\nthis is not read\n#endif"), "8 6 hello");
    EQ(prints("int ab = 3; printf(\"%d %ld\", GLUE(a, b), F_CPU);", kAvr, "#define GLUE(x, y) x##y"), "3 16000000");
    EQ(prints("printf(\"%d\", max(2, 3));", kAvr, "int max(int a, int b) { return a > b ? a * 10 : b * 10; }"), "30");   // one's own
}

TEST(c_mistakes) {
    CHECK(says("void setup() { }\nvoid loop() {\n  int x = 5\n  x++;\n}", "3: ; is missing at the end of a declaration, before x"));
    CHECK(says("void loop() { y = 3; }", "y is not declared"));
    CHECK(says("void loop() {\n digitalWrit(3, 1); }", "2: There is no function digitalWrit"));
    CHECK(says("void loop() { digitalWrite(3); }", "A value is missing: digitalWrite(pin, level)"));
    CHECK(says("void loop() { int a[3]; a[3] = 1; }", "This array has 3 elements, 0 to 2"));
    CHECK(says("void loop() { const int k = 1; k = 2; }", "k is const"));
    CHECK(says("void loop() { if (1) {\n }", "has no }"));
    CHECK(says("int f() { return 1; }", "A program needs a function main(), or setup() and loop()"));
    CHECK(says("void loop() { TCCR1A = 3; }", "not simulated"));
    CHECK(says("void loop() { int x = 0; if (x = 1) x = 0; }", "to compare use =="));      // warnings
    CHECK(says("void loop() { long x = 1000 * 60; }", "Write an L"));
    for (const char* own : { "ISR(INT0_vect) { }", "void __interrupt() tick(void) { }", "void __interrupt(low_priority) tick(void) { }", "__interrupt void tick(void) { }", "void SysTick_Handler(void) { }", "void EXTI0_IRQHandler(void) { }", "void tick(void) interrupt 1 { }", "void tick(void) interrupt 1 using 2 { }" }) {
        CHECK(says(std::string(own) + "\nvoid loop() { }", "1: This never runs here"));
        CHECK(compileC(std::string(own) + "\nvoid loop() { }", readChip(kAvr)).code != nullptr);
    }
    CHECK(says("void loop() { millis; }", "is not declared"));
    CHECK(says("char big[3000]; void loop() { }", "bytes of RAM"));
    CHECK(says("void loop() { \"abc; }", "no closing"));
    CHECK(says("void f(int a); void loop() { f(1); }", "has no body"));
    const CResult two = compileC("void setup() { a = 1; }\nvoid loop() { b = 1; }", readChip(kAvr));
    CHECK(two.problems.size() == 2 && two.problems[1].line == 2);   // each function on its own
    for (const char* junk : { "", "(", "{", "}", "int", "int a[", "#if", "#define", "void loop() { ((((", "void loop() { a.b.c->d[ }", "struct S { struct S s; }; void loop() {}", "/*", "'", "void loop() { switch (1) case 2: ; }", "typedef", "enum { A = }", "int a[-1];", "void loop() { return 1; }" })
        CHECK(compileC(junk, readChip(kAvr)).code == nullptr);
}

TEST(c_stops_with_a_reason) {
    Run d("int z; int main() {\n int a = 5;\n a = a / z; }"); d.go(0.1); CHECK(d.s.error == "it divides by 0" && d.s.errorLine == 3);
    Run o("int i; int a[4]; int main() { for (i = 0; i < 9000; i++)\n a[i] = 1; }"); o.go(0.1); CHECK(o.s.error.find("outside its variables") != std::string::npos && o.s.errorLine == 2);
    Run f("int f(int x) { return f(x + 1) + 1; } int main() { f(0); }"); f.go(1); CHECK(f.s.error.find("RAM is used up") != std::string::npos);
    Run p("int main() { pinMode(77, OUTPUT); }"); p.go(0.1); CHECK(p.s.error.find("pin 77 does not exist") != std::string::npos);
}

TEST(c_pins_and_time) {
    Run b("void setup() { pinMode(LED_BUILTIN, OUTPUT); }\nvoid loop() { digitalWrite(LED_BUILTIN, HIGH); delay(10); digitalWrite(LED_BUILTIN, LOW); delay(30); }");
    std::vector<double> at;
    bool was = false;
    while (b.s.cycles < 1600000) { b.m.run(b.s, 1600000, b.pins); if (b.s.pins[3].level != was) { was = !was; at.push_back(static_cast<double>(b.s.cycles) / 16e6); } }
    CHECK(at.size() == 6 && b.s.pins[3].drive == CState::Pin::Push);
    NEAR(at[1] - at[0], 0.010, 2e-5); NEAR(at[2] - at[1], 0.030, 2e-5);
    // By registers: 3 of 8 cycles or so, not the 50 of digitalWrite.
    Run r("int main() { DDRB |= (1 << PB3); while (1) { PORTB ^= 1 << PB3; } }");
    int edges = 0;
    while (r.s.cycles < 160000) edges += r.m.run(r.s, 160000, r.pins) ? 1 : 0;
    CHECK_MSG(edges > 160000 / 12 && edges < 160000 / 4, std::to_string(edges));
    // An input's pull-up, by a function and by its register.
    Run u("int main() { pinMode(2, INPUT_PULLUP); PORTB |= 1; }"); u.go(0.001);
    CHECK(u.s.pins[2].drive == CState::Pin::PullUp && u.s.pins[0].drive == CState::Pin::PullUp && u.s.pins[1].drive == CState::Pin::Open);
    Run w("int main() { analogWrite(1, 64); delay(3); unsigned long t = micros(); printf(\"%lu %d\", t / 10, analogRead(A0)); }" + std::string(), kAvr);
    CHECK(w.r.code == nullptr);   // A0 is not this chip's name for it
    Run q("int main() { analogWrite(1, 64); tone(3, 1000, 5); delay(3); printf(\"%lu %d %d\", millis(), analogRead(0), analogRead(0)); }");
    q.pins.v[4] = 0.5;
    int one = 0, three = 0; bool l1 = false, l3 = false;
    while (q.s.cycles < 320000) { q.m.run(q.s, 320000, q.pins); one += q.s.pins[1].level && !l1; three += q.s.pins[3].level && !l3; l1 = q.s.pins[1].level, l3 = q.s.pins[3].level; }
    EQ(q.s.said, "3 512 512"); CHECK_MSG(one == 10 && three == 5, std::to_string(one) + " " + std::to_string(three));   // 490 Hz and 1 kHz for 5 ms
}

TEST(c_interrupts) {
    Run r("volatile int n = 0, t = 0; void hit() { n++; } void tick() { t++; }\nint main() { attachInterrupt(2, hit, RISING); everyMicros(1000, tick); delay(50); printf(\"%d %d\", n, t); }");
    for (int k = 0; k < 20; ++k) { r.pins.v[2] = k % 2; r.go(0.002 * (k + 1)); }
    r.go(0.1); EQ(r.s.said, "10 50");
    Run p("int main() { unsigned long a = pulseIn(2, HIGH); printf(\"%lu\", a); }");
    p.go(0.001); p.pins.v[2] = 1; p.go(0.0035); p.pins.v[2] = 0; p.go(0.01);
    CHECK_MSG(std::abs(std::atoi(p.s.said.c_str()) - 2500) <= 1, p.s.said);
}

TEST(c_serial_bits) {
    Run r("int main() { Serial.begin(9600); Serial.write('U'); Serial.flush(); Serial.print(\"k\"); while (!Serial.available()); int c = Serial.read(); Serial.print((char) (c + 1)); while (1); }");
    std::vector<std::int64_t> at;
    while (r.s.cycles < 17000) if (r.m.run(r.s, 17000, r.pins)) at.push_back(r.s.cycles);
    CHECK(at.size() >= 10);
    for (size_t k = 2; k < 10; ++k) CHECK(std::llabs(at[k + 1] - at[k] - 1667) <= 1);   // 'U': a change at every bit
    // 'A' comes in: 0 1000 0010 1, the lowest bit first
    r.pins.v[0] = 1; r.s.rxFrom = 0; r.go(0.01); r.s.rx.clear(); r.s.rxFrom = 0;
    for (const char c : std::string("0100000101")) { r.pins.v[0] = c - '0'; r.go(static_cast<double>(r.s.cycles) / 16e6 + 1 / 9600.0); }
    r.go(0.03); EQ(r.s.said, "UkB");
}

TEST(c_registers) {
    Run r("int main() { DDRB = 0b1111; PORTBbits.RB2 = 1; PORTB |= 1; printf(\"%d %d %d\", PORTB, PORTBbits.RB2, PINB); PINB = 4; printf(\" %d\", PORTB); }");
    r.pins.v[1] = 1; r.go(0.01); EQ(r.s.said, "5 1 2 1");
    Run a("int main() { GPIOA->ODR = 2; GPIOA->ODR |= 1; printf(\"%d\", (int) GPIOA->ODR); }", kArm); a.go(0.01); EQ(a.s.said, "3");
    Run s("int main() { pinMode(2, OUTPUT); pinMode(3, OUTPUT); shiftOut(2, 3, MSBFIRST, 0xA5); printf(\"ok\"); }"); s.go(0.01); EQ(s.why(), ""); EQ(s.s.said, "ok");
}
