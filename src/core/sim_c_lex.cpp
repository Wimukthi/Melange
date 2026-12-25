// src/core/sim_c_lex.cpp - characters to tokens: the CReader of sim_c_lex.h.
#include "sim_c_lex.h"

#include <cctype>
#include <cstdlib>

namespace ohm::sim {

using Kind = CToken::Kind;

void cStop(const CToken& t, const std::string& text) { throw CStop{ { t.line, t.column, text } }; }

namespace {

class Reader {
public:
    Reader(const std::string& text, int line) : s_(text), line_(line) {}

    /// The next token; a new line ends a preprocessor line, so it is one there: Sign "\n".
    CToken next(bool lines) {
        bool blank = false;
        for (;;) {
            const char c = at(0);
            if (c == '\n' && lines) return sign("\n", blank);
            if (c == '\\' && (at(1) == '\n' || (at(1) == '\r' && at(2) == '\n'))) {
                step(at(1) == '\n' ? 2 : 3);
            } else if (c != 0 && std::isspace(static_cast<unsigned char>(c))) {
                step(1);
            } else if (c == '/' && at(1) == '/') {
                while (at(0) != 0 && at(0) != '\n') step(1);
            } else if (c == '/' && at(1) == '*') {
                const CToken from = here(Kind::End, blank);
                step(2);
                while (at(0) != 0 && !(at(0) == '*' && at(1) == '/')) step(1);
                if (at(0) == 0) cStop(from, "This comment has no end: */ is missing");
                step(2);
            } else {
                break;
            }
            blank = true;
        }
        const char c = at(0);
        CToken t = here(Kind::End, blank);
        if (c == 0) return t;
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            t.kind = Kind::Name;
            while (std::isalnum(static_cast<unsigned char>(at(0))) || at(0) == '_') take(t);
            return t;
        }
        if (std::isdigit(static_cast<unsigned char>(c)) || (c == '.' && std::isdigit(static_cast<unsigned char>(at(1))))) return number(t);
        if (c == '"' || c == '\'') return quoted(t, c);
        static const char* const three[] = { "<<=", ">>=", "..." };
        static const char* const two[] = { "->", "++", "--", "<<", ">>", "<=", ">=", "==", "!=", "&&", "||", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "##" };
        for (const char* k : three)
            if (s_.compare(p_, 3, k) == 0) return step(3), t.kind = Kind::Sign, t.text = k, t;
        for (const char* k : two)
            if (s_.compare(p_, 2, k) == 0) return step(2), t.kind = Kind::Sign, t.text = k, t;
        if (std::string("+-*/%=<>!&|^~?:;,.(){}[]#").find(c) == std::string::npos)
            cStop(t, static_cast<unsigned char>(c) < 128 ? std::string("The character ") + c + " has no meaning in C" : "This character has no meaning in C outside a text");
        return sign(std::string(1, c), blank);
    }

private:
    char at(size_t k) const { return p_ + k < s_.size() ? s_[p_ + k] : '\0'; }
    void step(size_t n) {
        for (; n > 0 && p_ < s_.size(); --n) {
            if (s_[p_++] == '\n') ++line_, column_ = 1;
            else ++column_;
        }
    }
    void take(CToken& t) {
        t.text += at(0);
        step(1);
    }
    CToken here(Kind k, bool blank) const {
        CToken t;
        t.kind = k, t.line = line_, t.column = column_, t.spaced = blank;
        return t;
    }
    CToken sign(const std::string& text, bool blank) {
        CToken t = here(Kind::Sign, blank);
        t.text = text;
        step(text.size());
        return t;
    }
    CToken number(CToken t) {
        t.kind = Kind::Int;
        const bool hex = at(0) == '0' && (at(1) == 'x' || at(1) == 'X'), bin = at(0) == '0' && (at(1) == 'b' || at(1) == 'B');
        if (hex || bin) {
            step(2);
            while (std::isxdigit(static_cast<unsigned char>(at(0)))) take(t);
            if (t.text.empty() || (bin && t.text.find_first_not_of("01") != std::string::npos)) cStop(t, "This number is not complete");
            t.value = static_cast<std::int64_t>(std::strtoull(t.text.c_str(), nullptr, hex ? 16 : 2));
        } else {
            while (std::isdigit(static_cast<unsigned char>(at(0)))) take(t);
            if (at(0) == '.' || at(0) == 'e' || at(0) == 'E') t.kind = Kind::Float;
            if (at(0) == '.') take(t);
            while (std::isdigit(static_cast<unsigned char>(at(0)))) take(t);
            if (at(0) == 'e' || at(0) == 'E') {
                take(t);
                if (at(0) == '+' || at(0) == '-') take(t);
                if (!std::isdigit(static_cast<unsigned char>(at(0)))) cStop(t, "This number is not complete");
                while (std::isdigit(static_cast<unsigned char>(at(0)))) take(t);
            }
            if (t.kind == Kind::Float) t.real = std::strtod(t.text.c_str(), nullptr);
            else t.value = static_cast<std::int64_t>(std::strtoull(t.text.c_str(), nullptr, t.text.size() > 1 && t.text[0] == '0' ? 8 : 10));
        }
        for (;;) {
            const char c = static_cast<char>(std::tolower(static_cast<unsigned char>(at(0))));
            if (c == 'u' && t.kind == Kind::Int) t.isUnsigned = true;
            else if (c == 'l') t.isLong = true;
            else if (c == 'f' && t.kind == Kind::Float) t.isSingle = true;
            else break;
            step(1);
        }
        if (std::isalnum(static_cast<unsigned char>(at(0))) || at(0) == '_') cStop(t, "A number cannot go on with the letter " + std::string(1, at(0)));
        return t;
    }
    CToken quoted(CToken t, char quote) {
        t.kind = quote == '"' ? Kind::Text : Kind::Char;
        step(1);
        while (at(0) != quote) {
            if (at(0) == 0 || at(0) == '\n') cStop(t, quote == '"' ? "This text has no closing \"" : "This character has no closing '");
            if (at(0) != '\\') {
                take(t);
                continue;
            }
            step(1);
            const char c = at(0);
            step(1);
            static const std::string from = "nrtabfv0\\'\"?", to = std::string("\n\r\t\a\b\f\v") + '\0' + "\\'\"?";
            if (c == 'x') {
                int v = 0;
                while (std::isxdigit(static_cast<unsigned char>(at(0)))) {
                    v = v * 16 + static_cast<int>(std::strtol(std::string(1, at(0)).c_str(), nullptr, 16));
                    step(1);
                }
                t.text += static_cast<char>(v);
            } else if (const size_t k = from.find(c); k != std::string::npos && c != 0) {
                t.text += to[k];
            } else {
                cStop(t, std::string("\\") + c + " is no character that C knows");
            }
        }
        step(1);
        if (quote == '\'') {
            if (t.text.size() != 1) cStop(t, "'...' holds one character; a text goes in \"...\"");
            t.value = static_cast<signed char>(t.text[0]);
        }
        return t;
    }

    const std::string& s_;
    size_t p_ = 0;
    int line_ = 1, column_ = 1;
};

}  // namespace

std::vector<CToken> cRead(const std::string& text, int line, bool lines) {
    Reader r(text, line);
    std::vector<CToken> out;
    do out.push_back(r.next(lines));
    while (out.back().kind != Kind::End);
    return out;
}

}  // namespace ohm::sim
