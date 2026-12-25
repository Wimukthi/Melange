// src/core/sim_c_pre.cpp - cTokens (sim_c_lex.h): the preprocessor of a C program, and the names every program knows.
#include "sim_c_lex.h"

#include <algorithm>
#include <map>

namespace ohm::sim {

namespace {

using Kind = CToken::Kind;

/// The names every program knows, as a compiler's own headers have them.
const char* const kHeader = R"(
#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define INPUT_PULLDOWN 3
#define OUTPUT_OPEN_DRAIN 4
#define CHANGE 1
#define FALLING 2
#define RISING 3
#define LSBFIRST 0
#define MSBFIRST 1
#define DEC 10
#define HEX 16
#define OCT 8
#define BIN 2
#define true 1
#define false 0
#define NULL 0
#define nullptr 0
#define PROGMEM
#define F(x) x
#define PSTR(x) x
#define PI 3.14159265358979
#define HALF_PI 1.5707963267949
#define TWO_PI 6.28318530717959
#define M_PI 3.14159265358979
#define DEG_TO_RAD 0.0174532925199433
#define RAD_TO_DEG 57.2957795130823
#define abs(x) ((x) > 0 ? (x) : -(x))
#define min(a, b) ((a) < (b) ? (a) : (b))
#define max(a, b) ((a) > (b) ? (a) : (b))
#define constrain(x, a, b) ((x) < (a) ? (a) : ((x) > (b) ? (b) : (x)))
#define sq(x) ((x) * (x))
#define radians(x) ((x) * DEG_TO_RAD)
#define degrees(x) ((x) * RAD_TO_DEG)
#define _BV(n) (1 << (n))
#define bit(n) (1UL << (n))
#define bitRead(x, n) (((x) >> (n)) & 1)
#define bitSet(x, n) ((x) |= (1UL << (n)))
#define bitClear(x, n) ((x) &= ~(1UL << (n)))
#define bitWrite(x, n, b) ((b) ? bitSet(x, n) : bitClear(x, n))
#define bitToggle(x, n) ((x) ^= (1UL << (n)))
#define lowByte(x) ((uint8_t) ((x) & 0xff))
#define highByte(x) ((uint8_t) ((x) >> 8))
#define bit_is_set(r, n) ((r) & (1 << (n)))
#define bit_is_clear(r, n) (!((r) & (1 << (n))))
#define loop_until_bit_is_set(r, n) do { } while (!((r) & (1 << (n))))
#define loop_until_bit_is_clear(r, n) do { } while ((r) & (1 << (n)))
#define digitalPinToInterrupt(p) (p)
#define pgm_read_byte(p) (*(const uint8_t*) (p))
#define pgm_read_word(p) (*(const uint16_t*) (p))
#define pgm_read_dword(p) (*(const uint32_t*) (p))
#define pgm_read_float(p) (*(const float*) (p))
#define sei() interrupts()
#define cli() noInterrupts()
#define __enable_irq() interrupts()
#define __disable_irq() noInterrupts()
#define _delay_ms(x) delayMicroseconds((x) * 1000.0)
#define _delay_us(x) delayMicroseconds(x)
#define __delay_ms(x) delayMicroseconds((x) * 1000.0)
#define __delay_us(x) delayMicroseconds(x)
#define __delay_cycles(x) delayCycles(x)
#define sleep_ms(x) delay(x)
#define sleep_us(x) delayMicroseconds(x)
#define HAL_Delay(x) delay(x)
#define HAL_GetTick() millis()
#define __NOP() delayCycles(1)
#define yield() delayCycles(1)
#define INT8_MAX 127
#define UINT8_MAX 255
#define INT16_MAX 32767
#define INT16_MIN (-32767 - 1)
#define UINT16_MAX 65535
#define INT32_MAX 2147483647L
#define INT32_MIN (-2147483647L - 1)
#define UINT32_MAX 4294967295UL
)";

/// Functions of the library that are C themselves.
const char* const kShiftOut = "void shiftOut(int data, int clock, int order, int value) { for (int i = 0; i < 8; i++) { digitalWrite(data, order ? (value >> (7 - i)) & 1 : (value >> i) & 1); digitalWrite(clock, 1); digitalWrite(clock, 0); } }";
const char* const kShiftIn = "int shiftIn(int data, int clock, int order) { int value = 0; for (int i = 0; i < 8; i++) { digitalWrite(clock, 1); if (digitalRead(data)) value |= order ? 0x80 >> i : 1 << i; digitalWrite(clock, 0); } return value; }";

struct Macro {
    bool call = false;
    std::vector<std::string> params;
    std::vector<CToken> body;
};

class Preprocessor {
public:
    explicit Preprocessor(std::vector<CProblem>& problems) : problems_(problems) {}

    void run(const std::string& text, std::vector<CToken>& out) {
        const std::vector<CToken> all = cRead(text, 1, true);
        std::vector<CToken> plain;       // the lines since the last preprocessor line, replaced together
        bool fresh = true;               // at the start of a line
        for (size_t k = 0;; ++k) {
            const CToken& t = all[k];
            if (t.kind == Kind::Sign && t.text == "\n") {
                fresh = true;
                continue;
            }
            if (t.kind == Kind::Sign && t.text == "#" && fresh) {
                replace(plain, out);
                plain.clear();
                std::vector<CToken> d;
                for (++k; all[k].kind != Kind::End && all[k].text != "\n"; ++k) d.push_back(all[k]);
                --k;                     // the end of the line comes next
                directive(t, d);
                continue;
            }
            fresh = false;
            if (t.kind == Kind::End) {
                if (!ifs_.empty()) cStop(ifs_.back().at, "This #if has no #endif");
                replace(plain, out);
                out.push_back(t);
                return;
            }
            if (!on()) continue;
            if (t.text == "sbit" && all[k + 1].kind == Kind::Name && all[k + 2].text == "=" && all[k + 4].text == "^") {   // an 8051's sbit LED = P1^0;
                define(all[k + 1].text, all[k + 3].text + "_" + all[k + 5].text);
                while (all[k].kind != Kind::End && all[k].text != ";" && all[k].text != "\n") ++k;
                k -= all[k].text == ";" ? 0 : 1;
                continue;
            }
            // "int max(int a, int b)": the program's own function in place of the macro every program knows.
            if (t.kind == Kind::Name && !plain.empty() && plain.back().kind == Kind::Name && known_.count(t.text) != 0 && all[k + 1].text == "(") {
                static const std::set<std::string> no = { "return", "else", "do", "case", "goto", "sizeof" };
                if (no.count(plain.back().text) == 0) macros_.erase(t.text);
            }
            plain.push_back(t);
        }
    }
    /// What has been defined so far is what every program knows.
    void seal() {
        for (const auto& [name, m] : macros_)
            if (m.call) known_.insert(name);
    }
    void define(const std::string& name, const std::string& text) {
        Macro m;
        m.body = cRead(text, 0, false);
        m.body.pop_back();
        macros_[name] = m;
    }

private:
    struct If {
        CToken at;
        bool on, done;
    };
    bool on() const {
        for (const If& i : ifs_)
            if (!i.on) return false;
        return true;
    }

    void directive(const CToken& hash, std::vector<CToken>& d) {
        if (d.empty()) return;
        const std::string what = d[0].text;
        const auto name = [&] {
            if (d.size() < 2 || d[1].kind != Kind::Name) cStop(hash, "#" + what + " needs a name");
            return d[1].text;
        };
        if (what == "ifdef" || what == "ifndef") {
            const bool yes = on() && (macros_.count(name()) != 0) == (what == "ifdef");
            ifs_.push_back({ hash, yes, yes });
        } else if (what == "if") {
            const bool yes = on() && value(hash, d);
            ifs_.push_back({ hash, yes, yes });
        } else if (what == "elif" || what == "else" || what == "endif") {
            if (ifs_.empty()) cStop(hash, "#" + what + " without an #if before it");
            If top = ifs_.back();
            ifs_.pop_back();
            if (what == "endif") return;
            top.on = !top.done && on() && (what == "else" || value(hash, d));
            top.done = top.done || top.on;
            ifs_.push_back(top);
        } else if (!on() || what == "pragma" || what == "line") {
            return;
        } else if (what == "define") {
            Macro m;
            const std::string n = name();
            size_t k = 2;
            if (k < d.size() && d[k].text == "(" && !d[k].spaced) {
                m.call = true;
                for (++k; k < d.size() && d[k].text != ")"; ++k) {
                    if (d[k].text == ",") continue;
                    if (d[k].kind != Kind::Name) cStop(d[k], "A macro's parameters are names");
                    m.params.push_back(d[k].text);
                }
                if (k++ >= d.size()) cStop(hash, "The parameters of " + n + " have no closing )");
            }
            m.body.assign(d.begin() + static_cast<std::ptrdiff_t>(std::min(k, d.size())), d.end());
            macros_[n] = m;
        } else if (what == "undef") {
            macros_.erase(name());
        } else if (what == "include") {
            if (d.size() >= 2 && d[1].kind == Kind::Text && d[1].text.find('/') == std::string::npos && d[1].text != "Arduino.h" && d[1].text != "main.h" && d[1].text.find("32") == std::string::npos)
                cStop(hash, "A program is one text here: put what is in " + d[1].text + " into it");
            std::string file;
            for (size_t k = 1; k < d.size(); ++k) file += d[k].text;
            static const std::set<std::string> objects = { "<Servo.h>", "<Wire.h>", "<SPI.h>", "<LiquidCrystal.h>", "<EEPROM.h>", "<SoftwareSerial.h>", "<WiFi.h>" };
            if (objects.count(file) != 0) cStop(hash, file + " is a C++ library that is not simulated; the pins can be driven directly");
        } else if (what == "error") {
            std::string text;
            for (size_t k = 1; k < d.size(); ++k) text += (k > 1 && d[k].spaced ? " " : "") + d[k].text;
            cStop(hash, text.empty() ? "#error" : text);
        } else if (what == "warning") {
            problems_.push_back({ hash.line, hash.column, d.size() > 1 ? d[1].text : "#warning", true });
        } else {
            cStop(hash, "#" + what + " is not known");
        }
    }

    /// The value of an #if's line.
    bool value(const CToken& hash, const std::vector<CToken>& d) {
        std::vector<CToken> in, all;
        for (size_t k = 1; k < d.size(); ++k) {
            if (d[k].text != "defined") {
                in.push_back(d[k]);
                continue;
            }
            const bool bracket = k + 1 < d.size() && d[k + 1].text == "(";
            const size_t n = k + (bracket ? 2 : 1);
            if (n >= d.size()) cStop(hash, "defined needs a name");
            CToken t = d[n];
            t.kind = Kind::Int;
            t.value = macros_.count(d[n].text) != 0 ? 1 : 0;
            in.push_back(t);
            k = n + (bracket ? 1 : 0);
        }
        replace(in, all);
        if (all.empty()) cStop(hash, "#if needs a condition");
        size_t p = 0;
        const std::int64_t v = sum(all, p, 0, hash);
        if (p < all.size()) cStop(all[p], "This #if cannot be read");
        return v != 0;
    }
    std::int64_t sum(const std::vector<CToken>& t, size_t& p, int level, const CToken& hash) {
        static const std::vector<std::vector<std::string>> levels = { { "||" }, { "&&" }, { "|" }, { "^" }, { "&" }, { "==", "!=" }, { "<", ">", "<=", ">=" }, { "<<", ">>" }, { "+", "-" }, { "*", "/", "%" } };
        if (level == static_cast<int>(levels.size())) {
            if (p >= t.size()) cStop(hash, "This #if is not complete");
            const CToken& k = t[p++];
            if (k.text == "!") return sum(t, p, level, hash) == 0;
            if (k.text == "-") return -sum(t, p, level, hash);
            if (k.text == "~") return ~sum(t, p, level, hash);
            if (k.text == "(") {
                const std::int64_t v = sum(t, p, 0, hash);
                if (p >= t.size() || t[p++].text != ")") cStop(k, "This bracket is not closed");
                return v;
            }
            if (k.kind == Kind::Int || k.kind == Kind::Char) return k.value;
            if (k.kind == Kind::Name) return 0;
            cStop(k, "This #if cannot be read");
        }
        std::int64_t a = sum(t, p, level + 1, hash);
        while (p < t.size() && t[p].kind == Kind::Sign) {
            const std::string o = t[p].text;
            bool mine = false;
            for (const std::string& k : levels[static_cast<size_t>(level)]) mine = mine || k == o;
            if (!mine) break;
            const CToken& at = t[p++];
            const std::int64_t b = sum(t, p, level + 1, hash);
            if ((o == "/" || o == "%") && b == 0) cStop(at, "This #if divides by 0");
            a = o == "||" ? (a != 0 || b != 0) : o == "&&" ? (a != 0 && b != 0) : o == "|" ? (a | b) : o == "^" ? (a ^ b) : o == "&" ? (a & b) : o == "==" ? a == b : o == "!=" ? a != b
                : o == "<" ? a < b : o == ">" ? a > b : o == "<=" ? a <= b : o == ">=" ? a >= b : o == "<<" ? a << (b & 63) : o == ">>" ? a >> (b & 63) : o == "+" ? a + b : o == "-" ? a - b
                : o == "*" ? a * b : o == "/" ? a / b : a % b;
        }
        return a;
    }

    /// Replaces the macros of `in`, added to `out`.
    void replace(std::vector<CToken> in, std::vector<CToken>& out) {
        std::vector<CToken> rest(in.rbegin(), in.rend());   // the next one last
        long long made = 0;
        while (!rest.empty()) {
            const CToken t = rest.back();
            rest.pop_back();
            const auto it = t.kind == Kind::Name && t.hidden.count(t.text) == 0 ? macros_.find(t.text) : macros_.end();
            if (it == macros_.end() || (it->second.call && (rest.empty() || rest.back().text != "(" || rest.back().kind != Kind::Sign))) {
                out.push_back(t);
                continue;
            }
            const Macro& m = it->second;
            std::vector<std::vector<CToken>> args(1);
            if (m.call) {
                rest.pop_back();
                int depth = 0;
                for (;; rest.pop_back()) {
                    if (rest.empty()) cStop(t, "The brackets of " + t.text + " are not closed");
                    const CToken& k = rest.back();
                    if (k.kind == Kind::Sign && k.text == ")" && depth-- == 0) break;
                    if (k.kind == Kind::Sign && k.text == "(") ++depth;
                    if (k.kind == Kind::Sign && k.text == "," && depth == 0) args.emplace_back();
                    else args.back().push_back(k);
                }
                rest.pop_back();
                if (args.size() == 1 && args[0].empty() && m.params.empty()) args.clear();
                if (args.size() != m.params.size()) cStop(t, t.text + " takes " + std::to_string(m.params.size()) + " values, not " + std::to_string(args.size()));
            }
            std::vector<CToken> made1;
            for (size_t k = 0; k < m.body.size(); ++k) {
                CToken b = m.body[k];
                size_t a = 0;
                while (a < m.params.size() && (b.kind != Kind::Name || m.params[a] != b.text)) ++a;
                const bool join = !made1.empty() && k > 0 && m.body[k - 1].kind == Kind::Sign && m.body[k - 1].text == "##";
                std::vector<CToken> add;
                if (b.kind == Kind::Sign && b.text == "##") continue;
                if (b.kind == Kind::Sign && b.text == "#" && m.call && k + 1 < m.body.size()) {
                    size_t p = 0;
                    while (p < m.params.size() && m.params[p] != m.body[k + 1].text) ++p;
                    b.kind = Kind::Text;
                    b.text.clear();
                    if (p < m.params.size())
                        for (const CToken& x : args[p]) b.text += (x.spaced && !b.text.empty() ? " " : "") + x.text;
                    ++k;
                    add.push_back(b);
                } else if (a < m.params.size()) {
                    add = args[a];
                } else {
                    add.push_back(b);
                }
                if (join && !add.empty()) {   // A ## B: one name or number
                    CToken& left = made1.back();
                    const std::string joined = left.text + add[0].text;
                    left = cRead(joined, t.line, false).front();
                    add.erase(add.begin());
                }
                made1.insert(made1.end(), add.begin(), add.end());
            }
            made += static_cast<long long>(made1.size()) + 1;
            if (made > 2000000) cStop(t, "The macro " + t.text + " grows without end");
            for (size_t k = made1.size(); k-- > 0;) {
                CToken b = made1[k];
                b.line = t.line, b.column = t.column;
                b.hidden.insert(t.hidden.begin(), t.hidden.end());
                b.hidden.insert(t.text);
                rest.push_back(b);
            }
        }
    }

    std::map<std::string, Macro> macros_;
    std::set<std::string> known_;
    std::vector<If> ifs_;
    std::vector<CProblem>& problems_;
};

}  // namespace

std::vector<CToken> cTokens(const std::string& text, const CChip& chip, std::vector<CProblem>& problems) {
    Preprocessor p(problems);
    std::vector<CToken> out;
    p.run(kHeader, out);
    p.seal();
    out.clear();
    for (const auto& [name, value] : chip.defines) p.define(name, value);
    p.define("F_CPU", std::to_string(static_cast<long long>(chip.clock)) + "UL");
    p.run(chip.header, out);
    if (!out.empty()) out.pop_back();
    for (CToken& t : out) t.line = 0;
    p.run(text, out);
    for (const auto& [name, code] : { std::pair{ "shiftOut", kShiftOut }, std::pair{ "shiftIn", kShiftIn } }) {
        bool used = false, own = false;
        for (size_t k = 0; k < out.size(); ++k) {
            if (out[k].kind != Kind::Name || out[k].text != name) continue;
            used = true;
            own = own || (k > 0 && out[k - 1].kind == Kind::Name && out[k - 1].text != "return");
        }
        if (!used || own) continue;
        std::vector<CToken> more = cRead(code, 0, false);
        more.back() = out.back();
        out.pop_back();
        out.insert(out.end(), more.begin(), more.end());
    }
    return out;
}

const std::vector<std::string>& cKnownNames() {
    static const std::vector<std::string> names = [] {
        std::vector<std::string> out = { "Serial" };
        const std::string h = kHeader;
        for (size_t p = h.find("#define "); p != std::string::npos; p = h.find("#define ", p + 1)) {
            const size_t a = p + 8, e = h.find_first_of(" (\n", a);
            if (h[a] != '_') out.push_back(h.substr(a, e - a));
        }
        return out;
    }();
    return names;
}

}  // namespace ohm::sim
