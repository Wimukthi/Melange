// src/core/sch_blocks.cpp - sch_blocks.h.
#include "sch_blocks.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <optional>
#include <sstream>

#include "sch_hints.h"
#include "sch_hints_lines.h"
#include "schematic.h"

namespace ohm {

namespace {

std::string trimmed(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

std::vector<std::string> split(const std::string& s) {
    std::istringstream in(s);
    std::vector<std::string> out;
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}

/// Small letters, without the hyphens: "Low-pass" and "lowpass" are the same.
std::string plain(const std::string& s) {
    std::string out;
    for (const char c : s)
        if (c != '-') out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

struct Wrong { std::string why; };

void line(BlockRule& r, const HintLine& l) {
    const auto checked = [](const std::string& e) {
        if (const std::string wrong = hintExpressionError(e); !wrong.empty()) throw Wrong{ wrong };
        return e;
    };
    if (l.head == "title") r.title = l.text;
    else if (l.head == "words") r.words = l.text;
    else if (l.head == "about") r.about = l.text;
    else if (l.head == "time") r.time = checked(l.text);
    else if (l.head == "single") r.single = l.text;
    else if (l.head == "draw") r.draw.push_back(l.text);
    else if (l.head == "demo") r.demo.push_back(l.text);
    else if (l.head == "ask") {
        const std::vector<std::string> w = split(l.text);
        double v = 0;
        if (w.size() != 3 || !parseValue(w[2], v)) throw Wrong{ "expected ask: name unit value, for example ask: f Hz 1k" };
        r.asks.push_back({ w[0], w[1] == "-" ? "" : w[1], v });
    } else if (l.head == "let") {
        const size_t eq = l.text.find('=');
        if (eq == std::string::npos) throw Wrong{ "expected let: name = expression" };
        r.let.emplace_back(trimmed(l.text.substr(0, eq)), checked(l.text.substr(eq + 1)));
    } else if (l.head == "when") {
        const size_t bar = l.text.find(" | ");
        if (bar == std::string::npos) throw Wrong{ "expected when: condition | what to say when it does not hold" };
        r.when.push_back({ checked(l.text.substr(0, bar)), trimmed(l.text.substr(bar + 3)) });
    } else throw Wrong{ "does not know \"" + l.head + ":\"" };
}

struct Number { double value = 0; std::string unit; };

/// The unit a word ends with, as the asks write it, and what it leaves: "kHz" -> Hz, "k".
std::string unitOf(std::string& w) {
    static const std::vector<std::pair<std::string, std::string>> kUnits = {
        { "hertz", "Hz" }, { "hz", "Hz" }, { "volts", "V" }, { "volt", "V" }, { "v", "V" }, { "amps", "A" }, { "amp", "A" }, { "a", "A" },
        { "ohms", "Ohm" }, { "ohm", "Ohm" }, { "\xCE\xA9", "Ohm" }, { "seconds", "s" }, { "second", "s" }, { "sec", "s" }, { "s", "s" }, { "f", "F" }, { "h", "H" }, { "w", "W" } };
    std::string low;
    for (const char c : w) low += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (const auto& [end, unit] : kUnits)
        if (low.size() >= end.size() && low.compare(low.size() - end.size(), end.size(), end) == 0) {
            w.resize(w.size() - end.size());
            return unit;
        }
    return {};
}

/// The power of ten of what stands before a unit; nothing when it is no such letter.
std::optional<double> prefix(const std::string& p, const std::string& unit) {
    if (p.empty()) return 1.0;
    if (p == "k" || p == "K") return 1e3;
    if (p == "M" || (p == "m" && unit == "Hz") || p == "meg") return 1e6;
    if (p == "m") return 1e-3;
    if (p == "u" || p == "\xC2\xB5" || p == "\xCE\xBC") return 1e-6;
    if (p == "n") return 1e-9;
    if (p == "p") return 1e-12;
    if (p == "G" && unit == "Hz") return 1e9;
    return std::nullopt;
}

/// "divider 12V 5 kHz" -> the words and the numbers.  "555" is a word, since a block is called so.
void read(const BlockBook& book, const std::string& text, std::vector<std::string>& words, std::vector<Number>& numbers) {
    static const std::vector<std::string> kSmall = { "to", "from", "at", "a", "an", "the", "with", "for", "into", "of", "and", "in", "gain", "x", "\xC3\x97" };
    const std::vector<std::string> all = split(text);
    for (size_t i = 0; i < all.size(); ++i) {
        std::string w = all[i];
        std::replace(w.begin(), w.end(), ',', '.');
        if (w.size() > 1 && (w[0] == 'x' || w[0] == 'X') && std::isdigit(static_cast<unsigned char>(w[1]))) w.erase(0, 1);   // x10
        size_t n = 0;
        while (n < w.size() && (std::isdigit(static_cast<unsigned char>(w[n])) || w[n] == '.')) ++n;
        const std::string digits = w.substr(0, n);
        const bool number = n > 0 && std::count(digits.begin(), digits.end(), '.') <= 1 && digits != ".";
        const bool name = n == w.size() && n >= 3 && std::any_of(book.rules.begin(), book.rules.end(), [&](const BlockRule& r) { return (r.key + " " + r.words).find(w) != std::string::npos; });
        if (number && !name) {
            std::string rest = w.substr(n);
            if (plain(rest) == "x") rest.clear();   // 10x
            size_t used = i;
            if (rest.empty() && i + 1 < all.size()) {   // "1 kHz"
                std::string next = all[i + 1];
                const std::string unit = unitOf(next);
                if (!unit.empty() && prefix(next, unit)) rest = all[i + 1], used = i + 1;
            }
            const std::string unit = unitOf(rest);
            if (const std::optional<double> p = prefix(rest, unit)) {
                numbers.push_back({ std::stod(digits) * *p, unit });
                i = used;
                continue;
            }
        }
        const std::string p = plain(all[i]);
        if (std::find(kSmall.begin(), kSmall.end(), p) == kSmall.end() && !p.empty()) words.push_back(p);
    }
}

/// Gives the numbers to the asks; false when one is left over.
bool give(const BlockRule& r, const std::vector<Number>& numbers, std::map<std::string, double>& v) {
    std::vector<bool> has(r.asks.size(), false);
    for (const Number& n : numbers) {
        const long long same = std::count_if(numbers.begin(), numbers.end(), [&](const Number& q) { return q.unit == n.unit; });
        size_t at = r.asks.size();
        for (size_t k = 0; k < r.asks.size() && at == r.asks.size(); ++k)
            if (!has[k] && (r.asks[k].unit == n.unit || n.unit.empty())) at = k;
        if (same == 1)
            for (size_t k = 0; k < r.asks.size(); ++k)
                if (!has[k] && r.asks[k].name == r.single && (r.asks[k].unit == n.unit || n.unit.empty())) at = k;
        if (at == r.asks.size()) return false;
        has[at] = true;
        v[r.asks[at].name] = n.value;
    }
    return true;
}

}  // namespace

void readBlocks(BlockBook& book, const std::string& text, const std::string& file) {
    BlockRule r;
    int began = 0;
    bool bad = false;
    const auto warn = [&](int at, const std::string& why) { book.warnings.push_back(file + ", line " + std::to_string(at) + ": " + (r.key.empty() ? "" : "[" + r.key + "] ") + why); };
    const auto done = [&] {
        if (r.key.empty() || bad) return;
        if (r.title.empty() || r.draw.empty()) return warn(began, "needs a line \"title:\" and lines \"draw:\"");
        const auto it = std::find_if(book.rules.begin(), book.rules.end(), [&](const BlockRule& q) { return q.key == r.key; });
        if (it != book.rules.end()) *it = r;
        else book.rules.push_back(r);
    };
    for (const HintLine& l : hintLines(text)) {
        if (l.head == "[") {
            done();
            r = BlockRule{};
            r.key = l.text;
            began = l.no;
            bad = false;
            continue;
        }
        if (bad) continue;
        try {
            if (r.key.empty()) throw Wrong{ "a block begins with its name in [square brackets]" };
            line(r, l);
        } catch (const Wrong& w) {
            warn(l.no, w.why);
            bad = true;
        }
    }
    done();
}

std::vector<BlockFound> findBlocks(const BlockBook& book, const std::string& text) {
    std::vector<std::string> words;
    std::vector<Number> numbers;
    read(book, text, words, numbers);
    std::vector<BlockFound> out;
    for (const BlockRule& r : book.rules) {
        const std::string all = plain(r.title + " " + r.words + " " + r.key);
        if (!std::all_of(words.begin(), words.end(), [&](const std::string& w) { return all.find(w) != std::string::npos; })) continue;
        std::map<std::string, double> v;
        for (const BlockRule::Ask& a : r.asks) v[a.name] = a.value;
        if (!give(r, numbers, v)) continue;
        const HintLookup look = [&](const std::string& n) {
            const auto it = v.find(n);
            return it == v.end() ? std::nan("") : it->second;
        };
        const auto none = [](const std::string&) { return std::string(); };
        for (const auto& [name, e] : r.let) v[name] = hintValue(e, look);
        BlockFound f;
        f.rule = &r;
        f.numbers = !numbers.empty();
        f.title = hintText(r.title, look, none).value_or(r.key);
        for (const BlockRule::When& w : r.when)
            if (const double ok = hintValue(w.holds, look); f.error.empty() && !(ok != 0 && !std::isnan(ok))) f.error = w.else_;
        const auto fill = [&](const std::vector<std::string>& from, std::vector<std::string>& to) {
            for (const std::string& l : from) {
                const std::optional<std::string> t = hintText(l, look, none);
                if (!t && f.error.empty()) f.error = "These numbers do not give a circuit";
                to.push_back(t.value_or(""));
            }
        };
        fill(r.draw, f.draw);
        fill(r.demo, f.demo);
        if (!r.time.empty()) f.time = hintValue(r.time, look);
        f.about = hintText(r.about, look, none).value_or("");
        out.push_back(std::move(f));
    }
    // First those that have all the words in their own name, not only among the words that lead to them.
    if (!words.empty())
        std::stable_partition(out.begin(), out.end(), [&](const BlockFound& f) {
            const std::string own = plain(f.rule->title + " " + f.rule->key);
            return std::all_of(words.begin(), words.end(), [&](const std::string& w) { return own.find(w) != std::string::npos; });
        });
    return out;
}

}  // namespace ohm
