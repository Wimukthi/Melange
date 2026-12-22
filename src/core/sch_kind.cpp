// src/core/sch_kind.cpp - makes a model of the values a kind of component is given, and measures it (kind.h).
#include "kind.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <sstream>

#include "sim_spice.h"

namespace ohm {

namespace {

void replaceAll(std::string& s, const std::string& from, const std::string& to) {
    for (size_t at = 0; (at = s.find(from, at)) != std::string::npos; at += to.size()) s.replace(at, from.size(), to);
}

/// NAME as a whole word.
std::string named(const std::string& s, const std::string& name) {
    std::string out;
    const auto word = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
    for (size_t k = 0; k < s.size();) {
        if (s.compare(k, 4, "NAME") == 0 && (k == 0 || !word(s[k - 1])) && (k + 4 >= s.size() || !word(s[k + 4]))) out += name, k += 4;
        else out += s[k++];
    }
    return out;
}

std::string givenText(const KindValue& q, const std::map<std::string, GivenValue>& given) {
    const auto it = given.find(q.key);
    return it == given.end() || it->second.text.empty() ? q.typical : it->second.text;
}

const KindChoice& choiceOf(const KindValue& q, const std::string& text) {
    for (const KindChoice& c : q.choices)
        if (spiceLower(c.label) == spiceLower(text)) return c;
    return q.choices.front();
}

/// Every value as a parameter, in SI units.
std::map<std::string, double> parametersOf(const ComponentKind& k, const std::map<std::string, GivenValue>& given) {
    std::map<std::string, double> p;
    for (const KindValue& q : k.values) {
        if (!q.text.empty()) continue;
        double v = 0;
        if (!q.choices.empty()) v = choiceOf(q, givenText(q, given)).number;
        else if (readKindValue(q, givenText(q, given), v).empty()) v *= unitFactor(q.unit);
        p[q.key] = v;
    }
    return p;
}

std::string withWords(const ComponentKind& k, std::string text, const std::map<std::string, GivenValue>& given) {
    for (const KindValue& q : k.values)
        if (!q.choices.empty()) replaceAll(text, "[" + q.key + "]", choiceOf(q, givenText(q, given)).word);
    return withTexts(k, text, given);
}

/// {expressions} as the numbers they are, for a .model line, which has no parameters of its own.
std::string solved(const std::string& text, const std::vector<std::string>& params, const std::map<std::string, double>& values) {
    std::string deck = "t\n", out;
    for (const auto& [key, v] : values) deck += ".param " + key + "=" + spiceFmt(v) + "\n";
    for (const std::string& p : params) deck += p + "\n";
    std::vector<std::pair<size_t, size_t>> at;
    for (size_t a = 0; (a = text.find('{', a)) != std::string::npos;) {
        const size_t b = text.find('}', a);
        if (b == std::string::npos) break;
        at.push_back({ a, b });
        deck += "V" + std::to_string(at.size()) + " n" + std::to_string(at.size()) + " 0 " + text.substr(a, b - a + 1) + "\nR" + std::to_string(at.size()) + " n" + std::to_string(at.size()) + " 0 1\n";
        a = b;
    }
    if (at.empty()) return text;
    const SpiceDeck d = readSpice(deck + ".op\n.end\n");
    size_t from = 0, n = 0;
    for (const Component& c : d.circuit.components) {
        if (c.type != "V" || n >= at.size()) continue;
        char buf[40];
        std::snprintf(buf, sizeof buf, "%.5g", c.get("offset"));
        out += text.substr(from, at[n].first - from) + buf;
        from = at[n++].second + 1;
    }
    return out + text.substr(from);
}

}  // namespace

std::string kindNote(const ComponentKind& k, const ComponentDraft& d) {
    std::string s = withWords(k, k.note, d.given);
    for (const KindValue& q : k.values) {
        double v = 0;
        const std::string t = q.text.empty() ? givenText(q, d.given) : kindTextOf(q, d.given);
        replaceAll(s, "{" + q.key + "}", q.choices.empty() && q.text.empty() && readKindValue(q, t, v).empty() ? kindNumber(v) + (q.unit.empty() ? "" : " " + q.unit) : t);
    }
    return s;
}

std::string kindWrong(const ComponentKind& k, const std::map<std::string, GivenValue>& given) {
    if (const std::string wrong = textsWrong(k, given); !wrong.empty()) return wrong;
    const std::map<std::string, double> p = parametersOf(k, given);
    for (const KindRule& r : k.rules) {
        const double a = p.at(r.more);
        double b = 0;
        std::vector<std::string> keys = { r.more };
        for (const std::string& key : r.less) b += p.at(key), keys.push_back(key);
        if (a > b * (1 + 1e-9) || (r.equal && a >= b * (1 - 1e-9))) continue;
        std::string guess;   // a typical value may be the one that does not fit
        for (const std::string& key : keys)
            if (const auto it = given.find(key); it == given.end() || it->second.text.empty()) guess = key;
        const KindValue* q = guess.empty() ? nullptr : k.value(guess);
        return r.says + (q == nullptr ? "" : ". Enter also \"" + q->ask + "\": " + q->typical + " " + q->unit + " is only a typical value");
    }
    return {};
}

std::string kindText(const ComponentKind& k, const ComponentDraft& d) {
    std::string out = "* Kind: " + k.name + "\n";
    for (const KindValue& q : k.values) {
        const auto it = d.given.find(q.key);
        const bool given = it != d.given.end() && !it->second.text.empty();
        const std::string page = given ? it->second.page : "";
        std::string left = "* " + q.key + " = " + oneLine(givenText(q, d.given)), mid = "  " + q.unit;
        const auto pad = [](std::string& s, size_t to) {   // letters, not bytes
            for (size_t n = static_cast<size_t>(std::count_if(s.begin(), s.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; })); n < to; ++n) s += ' ';
        };
        pad(left, 16);
        pad(mid, 9);
        out += left + mid + "  " + q.ask + "; " + (!given ? "not given, typical" : page.empty() ? "given" : page == "guess" ? "guess" : "page " + page) + "\n";
    }
    if (!k.missing.empty()) out += "* Not in it: " + k.missing + "\n";
    out += "\n";
    const std::string name = d.name.empty() ? "PART" : d.name;
    const std::map<std::string, double> values = parametersOf(k, d.given);
    // The model: a .subckt takes the values as its parameters; a .model line gets the numbers they make.
    const std::string body = withWords(k, named(k.model, name), d.given);
    std::istringstream in(body);
    std::vector<std::string> params;
    std::string card;
    int depth = 0;
    bool inCard = false, first = true;
    const auto flush = [&] {
        if (!card.empty()) out += solved(card, params, values);
        card.clear();
    };
    for (std::string line; std::getline(in, line);) {
        const std::string low = spiceLower(spiceTrim(line));
        if (inCard && (low.empty() || low[0] != '+')) flush(), inCard = false;
        if (low.empty()) continue;
        if (low.rfind(".subckt", 0) == 0) {
            ++depth;
            out += line + "\n";
            if (first) {
                std::string more = "+ params:";
                for (const auto& [key, v] : values) {
                    if (more.size() > 100) out += more + "\n", more = "+";
                    more += " " + key + "=" + kindNumber(v);
                }
                out += more + "\n";
            }
            first = false;
            continue;
        }
        if (low.rfind(".ends", 0) == 0) --depth;
        if (depth == 0 && low.rfind(".param", 0) == 0) {
            params.push_back(line);
            continue;
        }
        if (depth == 0 && low.rfind(".model", 0) == 0) inCard = true;
        (inCard ? card : out) += line + "\n";
    }
    flush();
    return out;
}

bool readKindText(const std::string& text, std::string& kind, std::map<std::string, GivenValue>& given) {
    std::istringstream in(text);
    const ComponentKind* k = nullptr;
    given.clear();
    for (std::string line; std::getline(in, line);) {
        if (line.rfind("* ", 0) != 0) {
            if (!line.empty() && line[0] != '*') break;
            continue;
        }
        if (line.rfind("* Kind: ", 0) == 0) {
            k = findKind(spiceTrim(line.substr(8)));
            if (k == nullptr) return false;
            kind = k->name;
            continue;
        }
        const size_t eq = line.find(" = "), semi = line.rfind("; ");
        if (k == nullptr || eq == std::string::npos || semi == std::string::npos || semi < eq) continue;
        const KindValue* q = k->value(line.substr(2, eq - 2));
        const std::string how = line.substr(semi + 2);
        if (q == nullptr || how.rfind("not given", 0) == 0) continue;
        GivenValue g;
        g.text = spiceTrim(line.substr(eq + 3, line.find("  ", eq + 3) - eq - 3));
        if (how == "guess") g.page = how;
        if (how.rfind("page ", 0) == 0) g.page = spiceTrim(how.substr(5));
        double v = 0;
        if (!q->text.empty()) g.text = manyLines(g.text);
        if (std::string s; q->text.empty() ? readKindValue(*q, g.text, v).empty() : readKindWords(*q, g.text, s).empty()) given[q->key] = g;
    }
    return k != nullptr;
}

KindResult runKindCheck(const ComponentKind& k, const KindCheck& c, const std::string& text, const std::string& name, const std::map<std::string, GivenValue>& given, const RunControl& control) {
    KindResult r;
    r.key = c.key;
    const KindValue& q = *k.value(c.key);
    const std::map<std::string, double> values = parametersOf(k, given);
    if (c.take == "table" || c.take == "delay" || c.take == "drop") return runTableCheck(k, c, text, name, given, values, control);
    const double factor = unitFactor(q.unit);
    r.wanted = values.at(c.key) / factor;
    std::string deck = "t\n";
    for (const auto& [key, v] : values) deck += ".param " + key + "=" + spiceFmt(v) + "\n";
    deck += text + "\n" + withWords(k, named(c.deck, name), given) + "\n.end\n";
    try {
        const SpiceDeck d = readSpice(deck);
        bool found = false;
        for (const Analysis& a : d.analyses) {
            Dataset set = run(d.circuit, a, control);
            if (set.x.size() == 1 && c.take.empty()) {   // one point is its own maximum: measurements want two
                set.x.push_back(set.x[0] + std::fabs(set.x[0]) * 1e-9 + 1e-30);
                for (Signal& s : set.signals) {
                    s.re.push_back(s.re.at(0));
                    if (!s.im.empty()) s.im.push_back(s.im[0]);
                }
            }
            if (!c.take.empty()) {
                const Signal* s = set.find(c.take);
                if (s != nullptr && !s->re.empty()) r.value = s->re.back(), found = true;
                for (const auto& [n, v] : set.totals)
                    if (n == c.take) r.value = v, found = true;
                continue;
            }
            std::vector<Measure> of;
            for (const Measure& m : d.measures)
                if (m.analysis == a.type) of.push_back(m);
            for (const MeasureResult& m : measureAll(of, set)) {
                if (m.name != "result") continue;
                if (!m.error.empty()) throw CircuitError(m.error);
                r.value = m.value;
                found = true;
            }
        }
        if (!found) throw CircuitError("the test circuit gives no result");
        r.value /= factor;
        if (!std::isfinite(r.value)) throw CircuitError("the result is not a number");
        const double off = std::fabs(r.value - r.wanted);
        r.ok = off <= std::fabs(r.wanted) * c.percent / 100 + 1e-12 || off <= c.within;
    } catch (const Cancelled&) {
        throw;
    } catch (const std::exception& e) {
        r.error = e.what();
    }
    return r;
}

}  // namespace ohm
