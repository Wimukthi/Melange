// src/core/sim_mcu.cpp - compiling and running a microcontroller's program (see sim_mcu.h).
#include "sim_mcu.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include "circuit.h"

namespace ohm::sim {

namespace {

bool nameStart(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
bool nameChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

/// The statements: split at ';' and new lines, without comments ('#' or "//" to the end of the line) or blank ones.
std::vector<std::string> statements(const std::string& text) {
    std::vector<std::string> out;
    std::string cur;
    bool comment = false;
    auto end = [&] {
        const std::string s = trim(cur);
        if (!s.empty()) out.push_back(s);
        cur.clear();
    };
    for (size_t k = 0; k < text.size(); ++k) {
        const char c = text[k];
        if (c == '\n' || c == '\r') {
            comment = false;
            end();
        } else if (comment) {
        } else if (c == '#' || (c == '/' && k + 1 < text.size() && text[k + 1] == '/')) {
            comment = true;
        } else if (c == ';') {
            end();
        } else {
            cur += c;
        }
    }
    end();
    return out;
}

/// The expression with each bare name in it (not a function, a number's suffix or a word the expressions know) as
/// v(name), which the expression reads as a value; `names` gets them.
std::string rewrite(const std::string& text, std::vector<std::string>& names) {
    std::string out;
    size_t k = 0;
    while (k < text.size()) {
        const char c = text[k];
        if (std::isdigit(static_cast<unsigned char>(c)) || (c == '.' && k + 1 < text.size() && std::isdigit(static_cast<unsigned char>(text[k + 1])))) {
            const size_t a = k;   // a number: digits, an exponent, then a suffix and a unit (1.5e-3, 10k, 2meg)
            while (k < text.size() && (std::isdigit(static_cast<unsigned char>(text[k])) || text[k] == '.')) ++k;
            if (k + 1 < text.size() && (text[k] == 'e' || text[k] == 'E')) {
                const size_t d = k + 1 < text.size() && (text[k + 1] == '+' || text[k + 1] == '-') ? k + 2 : k + 1;
                if (d < text.size() && std::isdigit(static_cast<unsigned char>(text[d]))) {
                    k = d;
                    while (k < text.size() && std::isdigit(static_cast<unsigned char>(text[k]))) ++k;
                }
            }
            while (k < text.size() && nameChar(text[k])) ++k;
            out += text.substr(a, k - a);
            continue;
        }
        if (!nameStart(c)) {
            out += c;
            ++k;
            continue;
        }
        const size_t a = k;
        while (k < text.size() && nameChar(text[k])) ++k;
        const std::string name = lower(text.substr(a, k - a));
        size_t after = k;
        while (after < text.size() && std::isspace(static_cast<unsigned char>(text[after]))) ++after;
        const bool call = after < text.size() && text[after] == '(';
        if (call && (name == "v" || name == "i")) throw CircuitError("reads its pins by name (in1 to in4, vin1 to vin4), not with v() or i()");
        if (call || name == "time" || name == "temper" || name == "temp" || name == "pi") {
            out += name;
            continue;
        }
        out += "v(" + name + ")";
        names.push_back(name);
    }
    return out;
}

/// The expression's error without its place, which counts characters of the rewritten text.
std::string why(const CircuitError& e) {
    std::string s = e.what();
    const size_t at = s.find(" at character ");
    if (at != std::string::npos) s.erase(at);
    return s;
}

}  // namespace

int McuProgram::slotOf(const std::string& name, bool create) {
    for (size_t k = 0; k < names_.size(); ++k)
        if (names_[k] == name) return static_cast<int>(k);
    if (!create) return -1;
    names_.push_back(name);
    return static_cast<int>(names_.size()) - 1;
}

void McuProgram::readsOf(const Expression& e, std::vector<int>& out) {
    for (const Expression::Var& v : e.vars()) out.push_back(slotOf(v.name, true));
}

McuProgram::McuProgram(const std::string& text) {
    for (const char* group : { "in", "vin", "out", "pwm" })
        for (int k = 1; k <= 4; ++k) names_.push_back(group + std::to_string(k));
    const std::vector<std::string> list = statements(text);
    if (list.size() > 1000) throw CircuitError("the program has more than 1,000 statements");
    std::vector<std::string> set, read;
    for (size_t n = 0; n < list.size(); ++n) {
        const std::string& s = list[n];
        const std::string where = "the program's statement " + std::to_string(n + 1) + " (" + s + "): ";
        std::string rest = s, cond;
        if (lower(s.substr(0, 2)) == "if" && (s.size() == 2 || !nameChar(s[2]))) {   // if (condition) statement
            size_t open = 2;
            while (open < s.size() && std::isspace(static_cast<unsigned char>(s[open]))) ++open;
            if (open >= s.size() || s[open] != '(') throw CircuitError(where + "the condition of an if goes in brackets: if (in1) out1 = 1");
            int depth = 0;
            size_t close = open;
            for (; close < s.size(); ++close) {
                if (s[close] == '(') ++depth;
                if (s[close] == ')' && --depth == 0) break;
            }
            if (close >= s.size()) throw CircuitError(where + "the condition's bracket is not closed");
            cond = s.substr(open + 1, close - open - 1);
            rest = trim(s.substr(close + 1));
        }
        size_t eq = std::string::npos;
        for (size_t k = 0; k < rest.size(); ++k) {
            if (rest[k] != '=') continue;
            const bool doubled = (k + 1 < rest.size() && rest[k + 1] == '=') || (k > 0 && std::string("<>!=").find(rest[k - 1]) != std::string::npos);
            if (doubled) {
                ++k;
                continue;
            }
            eq = k;
            break;
        }
        if (eq == std::string::npos) throw CircuitError(where + "a statement sets something: name = value");
        const std::string target = lower(trim(rest.substr(0, eq)));
        if (target.empty() || !nameStart(target[0]) || !std::all_of(target.begin(), target.end(), nameChar))
            throw CircuitError(where + "'" + target + "' is not a name that can be set");
        const bool input = (target.size() == 3 && target.compare(0, 2, "in") == 0) || (target.size() == 4 && target.compare(0, 3, "vin") == 0);
        if ((input && target.back() >= '1' && target.back() <= '4') || target == "time" || target == "pi")
            throw CircuitError(where + target + " can be read, not set");
        Step step;
        try {
            step.value = Expression(rewrite(trim(rest.substr(eq + 1)), read));
            if (!cond.empty()) step.cond = Expression(rewrite(cond, read));
        } catch (const CircuitError& e) {
            throw CircuitError(where + why(e));
        }
        step.target = slotOf(target, true);
        set.push_back(target);
        if (step.target >= Pwm1 && step.target < Pwm1 + 4) pwm_[step.target - Pwm1] = true;
        readsOf(step.value, step.reads);
        if (!step.cond.empty()) readsOf(step.cond, step.condReads);
        steps_.push_back(std::move(step));
    }
    for (const std::string& r : read) {
        const int k = slotOf(r, false);
        if (k >= Fixed && std::find(set.begin(), set.end(), r) == set.end())
            throw CircuitError("the program reads " + r + ", which no statement sets (the inputs are in1 to in4 and vin1 to vin4)");
    }
    size_t most = 1;
    for (const Step& s : steps_) most = std::max({ most, s.reads.size(), s.condReads.size() });
    buf_.assign(most, 0.0);
    grad_.assign(most, 0.0);
}

void McuProgram::run(double* slot, double time) const {
    for (const Step& s : steps_) {
        if (!s.cond.empty()) {
            for (size_t k = 0; k < s.condReads.size(); ++k) buf_[k] = slot[s.condReads[k]];
            if (s.cond.eval(buf_.data(), time, grad_.data()) == 0) continue;
        }
        for (size_t k = 0; k < s.reads.size(); ++k) buf_[k] = slot[s.reads[k]];
        const double v = s.value.eval(buf_.data(), time, grad_.data());
        slot[s.target] = std::isfinite(v) ? v : 0.0;
    }
}

}  // namespace ohm::sim
