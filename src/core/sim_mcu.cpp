// src/core/sim_mcu.cpp - compiling and running the program of a microcontroller or a logic block (see sim_mcu.h).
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

/// The arguments of the call whose '(' is at `open`, split at the commas outside brackets; `close` gets the ')'.
std::vector<std::string> arguments(const std::string& text, size_t open, size_t& close) {
    std::vector<std::string> out(1);
    int depth = 0;
    for (size_t k = open + 1; k < text.size(); ++k) {
        const char c = text[k];
        if (c == '(') ++depth;
        if (c == ')' && depth-- == 0) {
            close = k;
            return out;
        }
        if (c == ',' && depth == 0) out.emplace_back();
        else out.back() += c;
    }
    throw CircuitError("a bracket is not closed");
}

/// The expression's error without its place, which counts characters of the rewritten text.
std::string why(const CircuitError& e) {
    std::string s = e.what();
    const size_t at = s.find(" at character ");
    if (at != std::string::npos) s.erase(at);
    return s;
}

}  // namespace

McuProgram::Pins McuProgram::mcuPins() {
    Pins p;
    for (int k = 1; k <= 4; ++k) {
        p.ins.push_back("in" + std::to_string(k));
        p.volts.push_back("vin" + std::to_string(k));
        p.outs.push_back("out" + std::to_string(k));
    }
    p.pwm = true;
    return p;
}

std::string McuProgram::header(const std::string& text, Pins& pins) {
    size_t at = 0;
    for (const char* word : { "outputs", "inputs" }) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = lower(trim(text.substr(at, end - at)));
        const std::string w = word;
        if (line.compare(0, w.size(), w) != 0) throw CircuitError("a logic block's program begins with a line \"" + w + " ...\" that names its pins");
        for (char& c : line) if (c == ',') c = ' ';
        std::vector<std::string>& list = w == "outputs" ? pins.outs : pins.ins;
        size_t k = w.size();
        while (k < line.size()) {
            while (k < line.size() && line[k] == ' ') ++k;
            const size_t a = k;
            while (k < line.size() && line[k] != ' ') ++k;
            if (k > a) list.push_back(line.substr(a, k - a));
        }
        at = std::min(end + 1, text.size());
    }
    if (pins.outs.empty()) throw CircuitError("a logic block needs an output");
    size_t end = text.find('\n', at);
    if (end == std::string::npos) end = text.size();
    const std::string third = lower(trim(text.substr(at, end - at)));
    if (third.compare(0, 7, "supply ") == 0) {   // the levels come from these two pins
        const size_t n = pins.ins.size();
        if (n < 2 || third != "supply " + pins.ins[n - 2] + " " + pins.ins[n - 1])
            throw CircuitError("a logic block's \"supply\" line names its last two inputs, the positive supply first");
        pins.ins.resize(n - 2);
        pins.supply = true;
        at = std::min(end + 1, text.size());
    }
    for (const std::string& in : pins.ins) pins.volts.push_back(in + "@v");
    return text.substr(at);
}

/// The expression with each bare name in it (not a function, a number's suffix or a word the expressions know) as
/// v(name), which the expression reads as a value; `names` gets them.  rise fall volts bit mod become what they mean.
std::string McuProgram::rewrite(const std::string& text, std::vector<std::string>& names) const {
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
        if (call && (name == "v" || name == "i")) throw CircuitError("reads its pins by name, not with v() or i()");
        if (call && (name == "rise" || name == "fall" || name == "volts" || name == "bit" || name == "mod")) {
            size_t close = after;
            std::vector<std::string> args = arguments(text, after, close);
            k = close + 1;
            const bool pin = name == "rise" || name == "fall" || name == "volts";
            if (args.size() != (pin ? 1u : 2u)) throw CircuitError(name + "() takes " + (pin ? "one input" : "two values"));
            if (pin) {
                const std::string x = lower(trim(args[0]));
                const auto it = std::find(inNames_.begin(), inNames_.end(), x);
                if (it == inNames_.end()) throw CircuitError(name + "() reads an input, and " + x + " is none");
                const std::string slot = name == "volts" ? voltNames_[static_cast<size_t>(it - inNames_.begin())] : x + (name == "rise" ? "@r" : "@f");
                out += "v(" + slot + ")";
                names.push_back(slot);
                continue;
            }
            const std::string p = "(" + rewrite(args[0], names) + ")", q = "(" + rewrite(args[1], names) + ")";
            if (name == "mod") out += "(" + p + "-" + q + "*floor(" + p + "/" + q + "))";
            else out += "(floor(" + p + "/2^" + q + ")-2*floor(" + p + "/2^(" + q + "+1)))";
            continue;
        }
        if (call || name == "time" || name == "temper" || name == "temp" || name == "pi") {
            out += name;
            continue;
        }
        out += "v(" + name + ")";
        names.push_back(name);
    }
    return out;
}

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

McuProgram::McuProgram(const std::string& text, const Pins& pins) {
    if (pins.ins.size() > 32 || pins.outs.size() > 32) throw CircuitError("a logic block has at most 32 inputs and 32 outputs");
    ins_ = static_cast<int>(pins.ins.size());
    outs_ = static_cast<int>(pins.outs.size());
    inNames_ = pins.ins;
    voltNames_ = pins.volts;
    names_ = pins.ins;
    names_.insert(names_.end(), pins.volts.begin(), pins.volts.end());
    for (const std::string& in : pins.ins) names_.push_back(in + "@r");
    for (const std::string& in : pins.ins) names_.push_back(in + "@f");
    names_.insert(names_.end(), pins.outs.begin(), pins.outs.end());
    if (pins.pwm)
        for (int k = 1; k <= outs_; ++k) names_.push_back("pwm" + std::to_string(k));
    pwm_.assign(pins.pwm ? static_cast<size_t>(outs_) : 0, 0);
    const int fixed = slots();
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
            size_t close = open;
            try {
                (void) arguments(s, open, close);
            } catch (const CircuitError&) {
                throw CircuitError(where + "the condition's bracket is not closed");
            }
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
        const int fixedSlot = slotOf(target, false);
        if ((fixedSlot >= 0 && fixedSlot < out(0)) || target == "time" || target == "pi") throw CircuitError(where + target + " can be read, not set");
        Step step;
        try {
            step.value = Expression(rewrite(trim(rest.substr(eq + 1)), read));
            if (!cond.empty()) step.cond = Expression(rewrite(cond, read));
        } catch (const CircuitError& e) {
            throw CircuitError(where + why(e));
        }
        step.target = slotOf(target, true);
        set.push_back(target);
        if (step.target >= duty(0) && step.target < fixed) pwm_[static_cast<size_t>(step.target - duty(0))] = 1;
        readsOf(step.value, step.reads);
        if (!step.cond.empty()) readsOf(step.cond, step.condReads);
        steps_.push_back(std::move(step));
    }
    for (const std::string& r : read) {
        const int k = slotOf(r, false);
        if (k >= fixed && std::find(set.begin(), set.end(), r) == set.end()) {
            std::string inputs;
            for (size_t j = 0; j < inNames_.size(); ++j) inputs += (j == 0 ? "" : j + 1 == inNames_.size() ? " and " : ", ") + inNames_[j];
            throw CircuitError("the program reads " + r + ", which no statement sets (the inputs are " + inputs + ")");
        }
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
