// tests/test_micro.cpp - the real microcontrollers of lib/Microcontrollers.lib in circuits: every chip runs a program,
// drives and hears its pins, converts, and keeps its time.
#include <chrono>
#include <cmath>
#include <filesystem>
#include <map>
#include <fstream>
#include <sstream>
#include "../src/core/library.h"
#include "../src/core/sch_code.h"
#include "../src/core/sim_c.h"
#include "check.h"
using namespace ohm;
namespace {
const Library& chips() {
    static const Library l = [] {
        const std::filesystem::path here = std::filesystem::path(__FILE__).parent_path().parent_path() / "lib" / "Microcontrollers.lib";
        std::ifstream in(here, std::ios::binary);
        std::stringstream s; s << in.rdbuf();
        return readLibrary(s.str());
    }();
    return l;
}
Component part(const char* id, const char* type, std::vector<std::string> nodes, std::initializer_list<std::pair<const char*, double>> params = {}) {
    Component c; c.id = id; c.type = type; c.nodes = std::move(nodes);
    for (const auto& p : params) c.set(p.first, p.second);
    return c;
}
/// A chip whose pins are on nets of their names; "gnd" and "vss" are ground, and a chip gets its supply unless it is a board.
Circuit board(const std::string& name, const std::string& program, double supply = 5) {
    Circuit c;
    const Subcircuit* s = chips().subckt(name);
    if (s == nullptr) throw CircuitError("no chip " + name);
    c.subckts = { *s };
    Component x; x.id = "U1"; x.type = "X"; x.subckt = s->name; x.expr = program;
    bool usb = false;
    for (const std::string& p : s->pins) x.nodes.push_back(p == "gnd" || p == "vss" ? "0" : p), usb = usb || p == "v5" || p == "vbus" || p == "v33";
    c.components.push_back(x);
    if (!usb) c.components.push_back(part("V1", "V", { s->text.find(" vdd ") != std::string::npos ? "vdd" : "vcc", "0" }, { { "offset", supply } }));
    return c;
}
void until(Simulator& s, double t) { while (s.time() < t) s.step(); }
std::string log(Simulator& s) { const auto m = s.micros(); return m.empty() ? "no chip" : m[0].error.empty() ? m[0].log : "error: " + m[0].error; }
}  // namespace

TEST(micro_library_reads) {
    for (const std::string& w : chips().warnings) CHECK_MSG(false, w);
    CHECK_MSG(chips().subckts.size() >= 31, std::to_string(chips().subckts.size()));
    for (const Subcircuit& s : chips().subckts) CHECK_MSG(chips().note(s.name).size() > 60, s.name);
}

TEST(micro_every_chip_blinks_and_counts) {   // by number, on every pin that can drive
    for (const Subcircuit& s : chips().subckts) {
        const size_t a = s.text.find(".code chip\n") + 11;
        const sim::CChip chip = sim::readChip(s.text.substr(a, s.text.find(".endcode") - a));
        const sim::CChip::Pin* p = nullptr;
        for (const sim::CChip::Pin& q : chip.pins) if (!q.reset && !q.inputOnly && !q.openDrain && q.pwm && &q != &chip.pins[static_cast<size_t>(std::max(0, chip.tx))]) p = &q;
        for (const sim::CChip::Pin& q : chip.pins) if (p == nullptr && !q.reset && !q.openDrain && !q.inputOnly) p = &q;
        std::string pin = p->name;
        for (char& c : pin) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (pin == "led") pin = "gp2";
        const std::string n = std::to_string(pin == "gp2" && chip.family == "RP2040" ? 2 : p->number);
        const double high = chip.supplyMax < 4 ? 3.3 : 5;
        Simulator sim(board(s.name, "long n = 0;\nvoid setup() { pinMode(" + n + ", OUTPUT); }\nvoid loop() { digitalWrite(" + n + ", n & 1); n++; delay(2); }", high), 2e-5);
        int edges = 0; double before = 0, most = 0, last = 0, period = 0;
        while (sim.time() < 0.0211) {
            sim.step();
            const double v = sim.voltage(pin);
            if (before < high / 2 && v > high / 2) { ++edges; period = sim.time() - last; last = sim.time(); }
            before = v; most = std::max(most, v);
        }
        CHECK_MSG(edges == (chip.weakHigh ? 6 : 5) && std::abs(period - 4e-3) < 6e-5 * 20 && std::abs(most - high) < 0.1 && log(sim).empty(), s.name + " " + pin + " " + std::to_string(edges) + " " + std::to_string(period) + " " + std::to_string(most) + " " + log(sim));
    }
}

TEST(micro_registers_of_each_family) {
    const struct { const char* chip; const char* program; const char* pin; double high; } all[] = {
        { "atmega328p", "#include <avr/io.h>\n#include <util/delay.h>\nint main(void) { DDRB |= (1 << PB5); while (1) { PORTB ^= (1 << PB5); _delay_ms(1); } }", "pb5", 5 },
        { "attiny85", "int main(void) { DDRB = 1 << DDB4; for (;;) { PINB = _BV(PB4); _delay_us(1000); } }", "pb4", 5 },
        { "attiny1614", "int main(void) { PORTB.DIRSET = PIN2_bm; while (1) { PORTB.OUTTGL = PIN2_bm; _delay_ms(1); } }", "pb2", 5 },
        { "pic16f877a", "#include <xc.h>\n#define _XTAL_FREQ 4000000\n#pragma config FOSC = HS\nvoid main(void) { TRISBbits.TRISB3 = 0; while (1) { RB3 = 1; __delay_ms(1); PORTBbits.RB3 = 0; __delay_ms(1); } }", "rb3", 5 },
        { "pic18f4550", "void main(void) { TRISD = 0; LATD = 0; while (1) { LATDbits.LATD7 = !LATDbits.LATD7; __delay_ms(1); } }", "rd7", 5 },
        { "pic12f675", "void main(void) { TRISIO = 0b111110; while (1) { GPIObits.GP0 ^= 1; __delay_ms(1); } }", "gp0", 5 },
        { "at89s51", "#include <reg51.h>\nsbit LED = P2^3;\nvoid main(void) { while (1) { LED = !LED; delayMicroseconds(1000); } }", "p2.3", 5 },
        { "stm32f103c8t6", "int main(void) { RCC->APB2ENR |= 1 << 4; GPIOC->CRH &= ~(0xF << 20); GPIOC->CRH |= 0x2 << 20; while (1) { GPIOC->BSRR = 1 << 13; delay(1); GPIOC->BSRR = 1 << (13 + 16); delay(1); } }", "pc13", 3.3 },
        { "stm32f030f4p6", "int main(void) { GPIOA->MODER |= 1 << (5 * 2); while (1) { HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_5); HAL_Delay(1); } }", "pa5", 3.3 },
        { "ch32v003f4p6", "int main(void) { GPIOC->CFGLR &= ~(0xf << 4); GPIOC->CFGLR |= 3 << 4; while (1) { GPIOC->OUTDR ^= 2; delay(1); } }", "pc1", 3.3 },
        { "msp430g2553", "#include <msp430.h>\nint main(void) { WDTCTL = WDTPW | WDTHOLD; P1DIR |= BIT0; while (1) { P1OUT ^= BIT0; __delay_cycles(1000); } }", "p1.0", 3.3 },
        { "raspberry_pi_pico", "#include \"pico/stdlib.h\"\nint main() { gpio_init(15); gpio_set_dir(15, GPIO_OUT); while (true) { gpio_put(15, 1); sleep_ms(1); gpio_put(15, 0); sleep_ms(1); } }", "gp15", 3.3 },
        { "esp32_devkit", "void setup() { pinMode(23, OUTPUT); }\nvoid loop() { GPIO.out_w1ts = 1 << 23; delay(1); GPIO.out_w1tc = 1 << 23; delay(1); }", "io23", 3.3 },
        { "nodemcu", "void setup() { pinMode(D5, OUTPUT); }\nvoid loop() { digitalWrite(D5, !digitalRead(D5)); delay(1); }", "d5", 3.3 },
    };
    for (const auto& a : all) {
        try {
            Simulator sim(board(a.chip, a.program, a.high), 1e-5);
            int edges = 0; double before = 0;
            while (sim.time() < 0.0205) { sim.step(); const double v = sim.voltage(a.pin); edges += (before < a.high / 2) != (v < a.high / 2); before = v; }
            CHECK_MSG(edges >= 19 && edges <= 21, std::string(a.chip) + " " + std::to_string(edges) + " " + log(sim));
        } catch (const CircuitError& e) { CHECK_MSG(false, std::string(a.chip) + ": " + e.what()); }
    }
}

TEST(micro_hears_its_circuit) {
    // The converter: a divider of 10k and 30k gives 1.25 V, 256 of 1024 (and the pin's own 1 GOhm nothing).
    Circuit c = board("arduino_uno", "void setup() { Serial.begin(9600); pinMode(2, INPUT_PULLUP); }\nvoid loop() { Serial.print(analogRead(A0)); Serial.print(digitalRead(2)); Serial.print(' '); delay(5); }");
    for (Component& k : std::vector<Component>{ part("R1", "R", { "v5", "a0" }, { { "value", 30e3 } }), part("R2", "R", { "a0", "0" }, { { "value", 10.1e3 } }), part("R3", "R", { "d2", "sw" }, { { "value", 1 } }),
                                                part("V2", "V", { "g", "0" }, { { "wave", 4 }, { "v1", 0 }, { "v2", 5 }, { "td", 12e-3 }, { "tr", 1e-6 }, { "tf", 1e-6 }, { "pw", 1 }, { "per", 2 } }), part("U2", "Inverter", { "gn", "g" }), part("Q1", "NPN", { "sw", "b", "0" }), part("R4", "R", { "g", "b" }, { { "value", 10e3 } }) })
        c.components.push_back(k);
    Simulator s(c, 1e-5); until(s, 0.0255);
    EQ(log(s), "2571 2571 2571 2570 2570 ");
    NEAR(s.voltage("d2"), 0.05, 0.05);
    NEAR(s.voltage("v33"), 3.3, 0.01);
}

TEST(micro_drives_a_load) {   // 25 Ohm in the pin: 5 V over 220 Ohm more; a pull-up of 35k
    Circuit c = board("atmega328p", "int main() { DDRD = 1 << PD2; PORTD = (1 << PD2) | (1 << PD3); while (1); }");
    c.components.push_back(part("R1", "R", { "pd2", "0" }, { { "value", 220 } }));
    c.components.push_back(part("R2", "R", { "pd3", "0" }, { { "value", 35e3 } }));
    c.components.push_back(part("R3", "R", { "pd4", "0" }, { { "value", 1e6 } }));
    Simulator s(c, 1e-5); until(s, 1e-3);
    NEAR(s.voltage("pd2"), 5 * 220.0 / 245, 1e-3); NEAR(s.voltage("pd3"), 2.5, 1e-3); NEAR(s.voltage("pd4"), 0, 1e-3);
    NEAR(-s.current("V1"), 5 / 245.0 + 5 / 70e3 + 9e-3, 1e-5);   // what it draws from its supply
}

TEST(micro_supply_and_reset) {
    // No program until the supply is there; the reset pin starts it anew.
    Circuit c = board("attiny85", "void setup() { pinMode(0, OUTPUT); digitalWrite(0, HIGH); Serial.print(\"s\"); }\nvoid loop() { }");
    c.components[1] = part("V1", "V", { "vcc", "0" }, { { "wave", 4 }, { "v1", 0 }, { "v2", 5 }, { "td", 1e-3 }, { "tr", 1e-3 }, { "tf", 1e-3 }, { "pw", 20e-3 }, { "per", 1 } });
    c.components.push_back(part("V3", "V", { "r", "0" }, { { "wave", 4 }, { "v1", 5 }, { "v2", 0 }, { "td", 10e-3 }, { "tr", 1e-6 }, { "tf", 1e-6 }, { "pw", 2e-3 }, { "per", 1 } }));
    c.components.push_back(part("R1", "R", { "pb0", "0" }, { { "value", 1e4 } }));
    c.components.push_back(part("R2", "R", { "r", "pb5" }, { { "value", 1e3 } }));
    Simulator s(c, 1e-5);
    until(s, 0.9e-3); NEAR(s.voltage("pb0"), 0, 1e-3); CHECK(s.micros()[0].held);
    until(s, 5e-3); NEAR(s.voltage("pb0"), 5, 0.03); CHECK(!s.micros()[0].held);
    until(s, 11e-3); NEAR(s.voltage("pb0"), 0, 1e-3); CHECK(s.micros()[0].held);
    until(s, 14e-3); NEAR(s.voltage("pb0"), 5, 0.03); EQ(log(s), "ss");
}

TEST(micro_keeps_up) {   // a second of a busy Arduino is worked out in well under a second
    Circuit c = board("arduino_uno", "void setup() { pinMode(9, OUTPUT); analogWrite(9, 100); }\nvoid loop() { if (digitalRead(2)) analogWrite(9, 30); }");
    Simulator s(c, 2e-5);
    const auto t = std::chrono::steady_clock::now();
    until(s, 0.2);
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count();
    std::printf("  0.2 s of an Arduino took %.3f s\n", took);
    CHECK(took < 1);
}

TEST(micro_two_chips_talk) {   // a byte by the serial pins, from an Arduino to an ATtiny1614
    Circuit c = board("arduino_uno", "void setup() { Serial.begin(9600); Serial.print(\"Hi!\"); }\nvoid loop() { }");
    const Subcircuit* t = chips().subckt("attiny1614");
    c.subckts.push_back(*t);
    Component x; x.id = "U2"; x.type = "X"; x.subckt = t->name;
    x.expr = "void setup() { Serial.begin(9600); }\nvoid loop() { if (Serial.available()) Serial.write(Serial.read() + 1); }";
    for (const std::string& p : t->pins) x.nodes.push_back(p == "vcc" ? "v5" : p == "gnd" ? "0" : p == "pb3" ? "d1" : "t" + p);
    c.components.push_back(x);
    Simulator s(c, 1e-5); until(s, 8e-3);
    const auto m = s.micros();
    CHECK(m.size() == 2); EQ(m[0].log, "Hi!"); EQ(m[1].log, "Ij\""); EQ(m[1].chip, "ATtiny1614"); EQ(m[1].id, "U2");
}

TEST(micro_says_what_is_wrong) {
    Circuit c = board("atmega328p", "void setup() {\n  pinMode(13, OUTPUT)\n}\nvoid loop() { }");
    try { Simulator s(c, 1e-5); CHECK(false); } catch (const CircuitError& e) { CHECK_MSG(std::string(e.what()).find("U1: line 2 of its program: ; is missing") != std::string::npos, e.what()); }
    Simulator s(board("atmega328p", "int z;\nvoid setup() { }\nvoid loop() { delay(1);\n int a = 1 / z; z = a; }"), 1e-5); until(s, 5e-3);
    CHECK(s.micros()[0].error == "it divides by 0" && s.micros()[0].errorLine == 4);
    Circuit f = board("atmega328p", ""); f.components[0].set("clock", 40e6);
    THROWS(Simulator(f, 1e-5));
    f.components[0].set("clock", 1e6); f.components[0].expr = "void setup() { Serial.print(F_CPU); }\nvoid loop() { }"; Simulator q(f, 1e-5); until(q, 2e-3); EQ(log(q), "1000000");
}

TEST(micro_samples_fit) {   // every program to begin with runs on some chips, the general ones on all that have the pins
    std::vector<std::string> warnings;
    readCodeSamples({ std::string(MELANGE_SOURCE) + "/lib/Code" }, warnings);
    CHECK(warnings.empty() && codeSamples().size() >= 18);
    std::map<std::string, int> fits;
    for (const Subcircuit& s : chips().subckts) {
        const sim::CChip chip = sim::readChip(microCode(s));
        CHECK_MSG(!starterProgram(s).empty(), s.name);
        for (const CodeSample& k : codeSamples()) {
            const std::string text = fittedSample(k, chip);
            const sim::CResult r = sim::compileC(text, chip);
            const bool ok = !text.empty() && r.code != nullptr;
            fits[k.name] += ok;
            if (!ok && ((s.name == "stm32f103c8t6" && k.name.find("STM32F1") != std::string::npos) || (s.name == "raspberry_pi_pico" && k.name.find("SDK") != std::string::npos) || (!text.empty() && k.name.find("register") == std::string::npos && k.name.find("SDK") == std::string::npos)))
                CHECK_MSG(false, s.name + ", " + k.name + ", line " + std::to_string(r.problems[0].line) + ": " + r.problems[0].text);
            for (const sim::CProblem& p : r.problems)
                if (ok) CHECK_MSG(false, s.name + ", " + k.name + " warns in line " + std::to_string(p.line) + ": " + p.text);
        }
    }
    for (const CodeSample& k : codeSamples()) {
        CHECK_MSG(fits[k.name] > 0 && !k.about.empty(), k.name);
        std::printf("  %s: %d chips\n", k.name.c_str(), fits[k.name]);
    }
}

TEST(micro_documentation_is_true) {   // docs/microcontrollers.md: its chip of one's own reads and runs, and its registers are known
    std::ifstream in(std::string(MELANGE_SOURCE) + "/docs/microcontrollers.md", std::ios::binary);
    std::stringstream s; s << in.rdbuf();
    const std::string page = s.str(), mark = "```spice\n";
    const size_t from = page.find(mark);
    CHECK(from != std::string::npos);
    if (from == std::string::npos) return;
    const Library own = readLibrary(page.substr(from + mark.size(), page.find("```", from + mark.size()) - from - mark.size()));
    for (const std::string& w : own.warnings) CHECK_MSG(false, w);
    const Subcircuit* def = own.subckt("MYCHIP");
    CHECK(def != nullptr);
    if (def == nullptr) return;
    Circuit c;
    c.subckts = { *def };
    Component x; x.id = "U1"; x.type = "X"; x.subckt = def->name; x.nodes = { "pa0", "pa1", "pa2", "rst", "vcc", "0" };
    x.expr = "void main(void) { DDRA = 4; PORTA = 4; Serial.print(analogRead(A0)); while (1); }";
    c.components = { x, part("V1", "V", { "vcc", "0" }, { { "offset", 5 } }), part("R1", "R", { "vcc", "pa1" }, { { "value", 1e3 } }), part("R2", "R", { "pa1", "0" }, { { "value", 1e3 } }) };
    Simulator run(c, 1e-5); until(run, 2e-3);
    NEAR(run.voltage("pa2"), 5, 0.01); CHECK_MSG(log(run) == "511" || log(run) == "512", log(run));   // half, less the current of the input
    const struct { const char* chip; const char* line; } rows[] = {
        { "atmega328p", "DDRB |= 1 << PB5; PORTB |= 1 << PB5;" }, { "pic16f628a", "TRISB = 0; RB0 = 1; __delay_ms(100);" }, { "at89s51", "led = 0;" },
        { "stm32f030f4p6", "GPIOA->ODR |= 1 << 5; HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, 1);" }, { "stm32f103c8t6", "GPIOA->ODR |= 1 << 5; HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, 1);" },
        { "msp430g2553", "P1DIR |= BIT0; P1OUT |= BIT0;" }, { "raspberry_pi_pico", "gpio_init(2); gpio_set_dir(2, GPIO_OUT); gpio_put(2, 1);" } };
    for (const auto& r : rows) {
        const sim::CResult made = sim::compileC(std::string(std::string(r.chip) == "at89s51" ? "sbit led = P1^0;\n" : "") + "void main(void) { " + r.line + " }", sim::readChip(microCode(*chips().subckt(r.chip))));
        CHECK_MSG(made.problems.empty(), std::string(r.chip) + ": " + (made.problems.empty() ? "" : made.problems[0].text));
    }
}
