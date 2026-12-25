// src/core/sch_hints_read.cpp - sch_hints.h: reads the rules of a hints file.
#include "sch_hints.h"
#include "sch_hints_lines.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace ohm {

namespace {

std::string trimmed(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

std::vector<std::string> words(const std::string& s) {
    std::istringstream in(s);
    std::vector<std::string> out;
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}

struct Wrong { std::string why; };

/// "LED d(a k), R r(b a)"
std::vector<HintNeed> needs(const std::string& s, const HintBook& book) {
    std::vector<HintNeed> out;
    for (size_t k = 0; k < s.size();) {
        if (const size_t comma = std::min(s.find(',', k), s.size()); comma < s.find('(', k)) {   // "LED d": that part itself
            const std::vector<std::string> w = words(s.substr(k, comma - k));
            if (w.size() != 2 || std::none_of(book.kinds.begin(), book.kinds.end(), [&](const HintKind& q) { return q.name == w[0]; })) throw Wrong{ "expected KIND name(net net), for example R r(in out)" };
            out.push_back({ w[0], w[1], {} });
            k = std::min(comma + 1, s.size());
            while (k < s.size() && s[k] == ' ') ++k;
            continue;
        }
        const size_t open = s.find('(', k), close = open == std::string::npos ? open : s.find(')', open);
        if (close == std::string::npos) throw Wrong{ "expected KIND name(net net), for example R r(in out)" };
        std::string head = s.substr(k, open - k);
        std::replace(head.begin(), head.end(), ',', ' ');
        const std::vector<std::string> w = words(head);
        if (w.empty() || w.size() > 2) throw Wrong{ "expected KIND name(net net), for example R r(in out)" };
        HintNeed n{ w[0], w.size() == 2 ? w[1] : "", words(s.substr(open + 1, close - open - 1)) };
        const auto kind = std::find_if(book.kinds.begin(), book.kinds.end(), [&](const HintKind& q) { return q.name == n.kind; });
        if (kind == book.kinds.end()) throw Wrong{ "there is no kind of part called " + n.kind };
        for (const HintKind& q : book.kinds) {
            const TypeInfo* t = findType(q.type);
            const size_t has = !q.pins.empty() ? q.pins.size() : q.type == "X" ? 99 : t->pins.size();
            if (q.name == n.kind && n.nets.size() > has) throw Wrong{ n.kind + " has only " + std::to_string(has) + " pins" };
        }
        out.push_back(std::move(n));
        k = close + 1;
        while (k < s.size() && (s[k] == ' ' || s[k] == ',')) ++k;
    }
    return out;
}

/// "LED = D note LED", "BATTERY = V where wave == 0", "OPAMP = X model opamp pins 5 1 2"
HintKind kindOf(const std::string& s) {
    const size_t eq = s.find('=');
    HintKind k;
    k.name = trimmed(s.substr(0, eq));
    std::string rest = eq == std::string::npos ? "" : s.substr(eq + 1);
    if (const size_t at = rest.find(" where "); at != std::string::npos) {
        k.where = trimmed(rest.substr(at + 7));
        rest.erase(at);
        if (const std::string e = hintExpressionError(k.where); !e.empty()) throw Wrong{ e };
    }
    const std::vector<std::string> w = words(rest);
    if (k.name.empty() || w.empty()) throw Wrong{ "expected NAME = TYPE, for example LED = D note LED" };
    k.type = w[0];
    if (findType(k.type) == nullptr) throw Wrong{ "Melange has no part type " + k.type };
    for (size_t i = 1; i < w.size(); ++i) {
        if (w[i] == "either") k.either = true;
        else if (w[i] == "note" && i + 1 < w.size()) k.note = w[++i];
        else if (w[i] == "model" && i + 1 < w.size()) k.model = w[++i];
        else if (w[i] == "pins" && i + 1 < w.size())
            while (i + 1 < w.size() && std::isdigit(static_cast<unsigned char>(w[i + 1][0])) && w[i + 1].size() < 4) k.pins.push_back(std::stoi(w[++i]) - 1);
        else throw Wrong{ "does not know \"" + w[i] + "\" after the type" };
    }
    if (std::any_of(k.pins.begin(), k.pins.end(), [](int p) { return p < 0; })) throw Wrong{ "pins count from 1" };
    if ((k.type == "R" || k.type == "C" || k.type == "L" || k.type == "Switch") && k.pins.empty()) k.either = true;
    return k;
}

bool names(const std::vector<HintNeed>& n, const std::string& var) {
    return std::any_of(n.begin(), n.end(), [&](const HintNeed& q) { return q.var == var; });
}

void checked(const HintRule& r) {
    const auto all = [&](const std::string& var) { return !r.find.empty() && std::all_of(r.find.begin(), r.find.end(), [&](const auto& n) { return names(n, var); }); };
    if (r.find.empty()) throw Wrong{ "has no line \"find:\"" };
    if (!r.on.empty() && !all(r.on)) throw Wrong{ "marks the part \"" + r.on + "\", which its line \"find:\" does not have" };
    for (const auto& list : { r.about, r.typing })
        for (const auto& [var, text] : list)
            if (!all(var)) throw Wrong{ "speaks about the part \"" + var + "\", which its line \"find:\" does not have" };
    if (r.mark.empty() && r.about.empty() && r.typing.empty() && r.pull.empty()) throw Wrong{ "says nothing: it needs a line \"mark:\", \"about NAME:\" or \"pull:\"" };
    if (!r.pull.empty() && r.fixes.empty()) throw Wrong{ "has a pull but no line \"fix:\"" };
    for (const HintFix& f : r.fixes)
        if (f.lines.empty()) throw Wrong{ "has a fix without a line \"do:\"" };
}

void line(HintBook& book, HintRule& r, const std::string& key, const std::string& value) {
    const std::vector<std::string> k = words(key);
    const std::string head = k.empty() ? "" : k[0];
    const auto expression = [](const std::string& e) {
        if (const std::string wrong = hintExpressionError(e); !wrong.empty()) throw Wrong{ wrong };
        return e;
    };
    if (head == "name") r.name = value;
    else if (head == "find") r.find.push_back(needs(value, book));
    else if (head == "without") for (HintNeed& n : needs(value, book)) r.without.push_back(std::move(n));
    else if (head == "when") r.when.push_back(expression(value));
    else if (head == "let") {
        const size_t eq = value.find('=');
        if (eq == std::string::npos) throw Wrong{ "expected let: name = expression" };
        r.let.emplace_back(trimmed(value.substr(0, eq)), expression(value.substr(eq + 1)));
    } else if (head == "mistake" || head == "advice" || head == "unfinished") {
        r.mark = value;
        r.level = head == "mistake" ? HintLevel::Mistake : head == "advice" ? HintLevel::Advice : HintLevel::Unfinished;
        if (k.size() > 1) r.on = k[1];
    } else if (head == "why") r.why = value;
    else if (head == "formula") r.formula = value;
    else if (head == "measure") r.measure = value;
    else if (head == "fix") r.fixes.push_back({ value, {} });
    else if (head == "do") {
        if (r.fixes.empty()) throw Wrong{ "\"do:\" comes after a \"fix:\"" };
        r.fixes.back().lines.push_back(value);
    } else if (head == "about" && k.size() == 2) r.about.emplace_back(k[1], value);
    else if (head == "typing" && k.size() == 2) r.typing.emplace_back(k[1], value);
    else if (head == "pull") r.pull = value;
    else throw Wrong{ "does not know \"" + key + ":\"" };
}

}  // namespace

const HintRule* HintBook::rule(const std::string& key) const {
    for (const HintRule& r : rules)
        if (r.key == key) return &r;
    return nullptr;
}

std::vector<HintLine> hintLines(const std::string& text) {
    std::vector<std::pair<int, std::string>> lines;
    std::istringstream in(text);
    int no = 0;
    for (std::string l; std::getline(in, l);) {
        ++no;
        if (no == 1 && l.rfind("\xEF\xBB\xBF", 0) == 0) l.erase(0, 3);
        const std::string t = trimmed(l);
        if (t.empty() || t[0] == '#') continue;
        if ((l[0] == ' ' || l[0] == '\t') && !lines.empty()) lines.back().second += " " + t;
        else lines.emplace_back(no, t);
    }
    std::vector<HintLine> out;
    for (const auto& [at, t] : lines) {
        const size_t colon = t.find(':');
        if (t[0] == '[' && t.back() == ']') out.push_back({ at, "[", trimmed(t.substr(1, t.size() - 2)) });
        else if (colon == std::string::npos) out.push_back({ at, "", t });
        else out.push_back({ at, trimmed(t.substr(0, colon)), trimmed(t.substr(colon + 1)) });
    }
    return out;
}

void readHints(HintBook& book, const std::string& text, const std::string& file, bool own) {
    const auto warn = [&](int at, const std::string& why) { book.warnings.push_back(file + ", line " + std::to_string(at) + ": " + why); };
    HintRule r;
    int began = 0;
    bool bad = false, any = false;
    const auto done = [&] {
        if (!any) return;
        any = false;
        if (bad) return;
        try {
            checked(r);
        } catch (const Wrong& w) {
            warn(began, "[" + r.key + "] " + w.why);
            return;
        }
        r.own = own;
        const auto it = std::find_if(book.rules.begin(), book.rules.end(), [&](const HintRule& q) { return q.key == r.key; });
        if (it != book.rules.end()) *it = r;
        else if (own) book.rules.insert(book.rules.begin(), r);   // the person's come first: the first one speaks
        else book.rules.push_back(r);
    };
    for (const HintLine& l : hintLines(text)) {
        if (l.head == "[") {
            done();
            r = HintRule{};
            r.key = l.text;
            began = l.no;
            bad = false;
            any = true;
            continue;
        }
        if (bad) continue;
        try {
            if (l.head.empty()) throw Wrong{ "expected \"word: text\"" };
            if (l.head == "kind" && !any) book.kinds.push_back(kindOf(l.text));
            else if (!any) throw Wrong{ "a rule begins with its name in [square brackets]" };
            else line(book, r, l.head, l.text);
        } catch (const Wrong& w) {
            warn(l.no, (any ? "[" + r.key + "] " : "") + w.why);
            bad = any;
        }
    }
    done();
}

}  // namespace ohm
