// src/core/sim_spice_expand.cpp - sim_spice_expand.h: parameters put into expressions, constants evaluated.
#include "sim_spice_expand.h"

#include "sim_expr.h"

#include <algorithm>
#include <cstdlib>

namespace ohm::spicex {

/// An expression with every parameter of the scope put in as its value and the names inside v() and i() renamed.
std::string rewriteExpr(const std::string& e, const Scope& scope, const Names& names) {
    std::string out;
    const size_t n = e.size();
    size_t p = 0;
    while (p < n) {
        const char c = e[p];
        if (std::isdigit(static_cast<unsigned char>(c)) || (c == '.' && p + 1 < n && std::isdigit(static_cast<unsigned char>(e[p + 1])))) {
            size_t q = p;   // a number with its exponent, suffix and unit, as it is: the k of 1k is no parameter
            while (q < n && (std::isdigit(static_cast<unsigned char>(e[q])) || e[q] == '.')) ++q;
            if (q < n && (e[q] == 'e' || e[q] == 'E')) {
                size_t r = q + 1;
                if (r < n && (e[r] == '+' || e[r] == '-')) ++r;
                if (r < n && std::isdigit(static_cast<unsigned char>(e[r]))) for (q = r; q < n && std::isdigit(static_cast<unsigned char>(e[q])); ++q) {}
            }
            while (q < n && std::isalpha(static_cast<unsigned char>(e[q]))) ++q;
            out += e.substr(p, q - p);
            p = q;
            continue;
        }
        if (!identStart(c)) {
            out += c;
            ++p;
            continue;
        }
        size_t q = p;
        while (q < n && identChar(e[q])) ++q;
        const std::string name = e.substr(p, q - p);
        size_t r = q;
        while (r < n && e[r] == ' ') ++r;
        if ((name == "v" || name == "i") && r < n && e[r] == '(') {   // v(a, b) i(v1): names, renamed
            const size_t close = e.find(')', r);
            if (close == std::string::npos) return out + e.substr(p);   // the parser will say what is wrong
            std::string args = e.substr(r + 1, close - r - 1), list;
            for (size_t s = 0; s <= args.size();) {
                const size_t comma = std::min(args.find(',', s), args.size());
                const std::string a = spiceTrim(args.substr(s, comma - s));
                list += (list.empty() ? "" : ",") + (name == "v" ? names.node(a) : names.part(a));
                s = comma + 1;
            }
            out += name + "(" + list + ")";
            p = close + 1;
            continue;
        }
        const auto it = scope.find(name);
        out += it != scope.end() && !(r < n && e[r] == '(') ? "(" + spiceFmt(it->second) + ")" : name;
        p = q;
    }
    return out;
}

/// Whether an expression reads the circuit (v() i() time): then it stays an expression, for a B source.
bool dynamic(const std::string& e) {
    for (size_t p = 0; p < e.size(); ++p) {
        if (!identStart(e[p]) || (p > 0 && identChar(e[p - 1]))) continue;
        size_t q = p;
        while (q < e.size() && identChar(e[q])) ++q;
        const std::string w = e.substr(p, q - p);
        while (q < e.size() && e[q] == ' ') ++q;
        if (w == "time" || ((w == "v" || w == "i") && q < e.size() && e[q] == '(')) return true;
    }
    return false;
}

std::vector<std::string> spiceParamWords(const std::string& low) {
    const size_t first = low.find_first_of(" \t");
    if (first == std::string::npos) return {};
    std::string s;
    bool quoted = false;
    for (char c : low.substr(first)) {
        if (c == '\'') s += quoted ? ')' : '(', quoted = !quoted;
        else s += c == '{' ? '(' : c == '}' ? ')' : c == '\t' ? ' ' : c;
    }
    struct Set { size_t name, value; };   // where a name starts, and its value
    std::vector<Set> sets;
    int depth = 0;
    for (size_t p = 0; p < s.size(); ++p) {
        depth += s[p] == '(' ? 1 : s[p] == ')' ? -1 : 0;
        if (s[p] != '=' || depth != 0 || p == 0 || s[p - 1] == '<' || s[p - 1] == '>' || s[p - 1] == '!' || s[p - 1] == '=' || (p + 1 < s.size() && s[p + 1] == '=')) continue;
        size_t e = p;
        while (e > 0 && s[e - 1] == ' ') --e;
        size_t b = e;
        while (b > 0 && identChar(s[b - 1])) --b;
        if (b < e) sets.push_back({ b, p + 1 });
    }
    std::vector<std::string> out;
    const auto tight = [](std::string t) { std::erase(t, ' '); while (!t.empty() && t.back() == ',') t.pop_back(); return t; };
    if (sets.empty()) {   // "x table(...)", without the =
        const std::string t = spiceTrim(s);
        const size_t e = t.find(' ');
        if (e != std::string::npos) return { t.substr(0, e) + "=" + tight(t.substr(e)) };
        return t.empty() ? out : std::vector<std::string>{ t };
    }
    if (const std::string before = tight(s.substr(0, sets[0].name)); !before.empty()) out.push_back(before);   // no name=value: refused
    for (size_t k = 0; k < sets.size(); ++k) {
        const size_t end = k + 1 < sets.size() ? sets[k + 1].name : s.size();
        size_t e = sets[k].name;
        while (e < s.size() && identChar(s[e])) ++e;
        out.push_back(s.substr(sets[k].name, e - sets[k].name) + "=" + tight(s.substr(sets[k].value, end - sets[k].value)));
    }
    return out;
}

double evalConst(const std::string& text, const Scope& scope, int line) {
    try {
        const sim::Expression e(rewriteExpr(text, scope, Names{}));
        if (!e.vars().empty()) SpiceDeckBuilder::fail(line, "a parameter cannot read v() or i(): " + text);
        return e.eval(nullptr, 0.0, nullptr);
    } catch (const CircuitError& err) {
        if (std::string(err.what()).rfind("line ", 0) == 0) throw;
        SpiceDeckBuilder::fail(line, std::string(err.what()) + ": " + text);
    }
    return 0;   // fail() throws
}

/// {expr} and 'expr' in a line: a constant becomes its number, an expression of the circuit stays (without spaces).
std::string braces(const std::string& text, const Scope& scope, int line) {
    std::string out;
    for (size_t p = 0; p < text.size(); ++p) {
        const char open = text[p];
        if (open != '{' && open != '\'') {
            out += open;
            continue;
        }
        const size_t close = text.find(open == '{' ? '}' : '\'', p + 1);
        if (close == std::string::npos) SpiceDeckBuilder::fail(line, std::string("a ") + open + " is not closed");
        const std::string inner = text.substr(p + 1, close - p - 1);
        if (dynamic(inner)) {
            for (char ch : rewriteExpr(inner, scope, Names{}))
                if (ch != ' ' && ch != '\t') out += ch;
        } else {
            out += spiceFmt(evalConst(inner, scope, line));
        }
        p = close;
    }
    return out;
}

std::string logicBlock(SpiceDeckBuilder& b, const std::map<std::string, std::string>& codes, const std::string& low, int number) {
    std::vector<std::string> u = spiceTokens(spiceTightEquals(low));
    std::string type;
    const size_t k = spiceLogicWord(u, &type);
    if (k >= u.size()) SpiceDeckBuilder::fail(number, u[0] + ": a U line is a logic block: U name nodes... logic outputs=N code=NAME");
    if (type != "Logic" && type != "MCU" && type != "Micro") return spiceJoin(u);
    size_t outs = 0;
    std::string code;
    std::vector<std::string> kept(u.begin(), u.begin() + static_cast<long long>(k) + 1);
    for (size_t j = k + 1; j < u.size(); ++j) {
        if (spiceStartsWith(u[j], "outputs=")) outs = static_cast<size_t>(std::max(std::atoi(u[j].c_str() + 8), 0));
        else if (spiceStartsWith(u[j], "code=")) code = u[j].substr(5);
        else kept.push_back(u[j]);
    }
    const auto it = codes.find(code);
    if (it == codes.end()) SpiceDeckBuilder::fail(number, u[0] + ": there is no .code " + code + " in its subcircuit");
    if (type == "MCU" || type == "Micro") {
        b.programs.push_back(it->second);
        return spiceJoin(kept) + " program=#" + std::to_string(b.programs.size() - 1);
    }
    if (outs < 1 || outs > k - 1) SpiceDeckBuilder::fail(number, u[0] + ": outputs= must be between 1 and its number of nodes");
    std::string text = "outputs";
    for (size_t j = 1; j < k; ++j) text += (j == outs + 1 ? "\ninputs " : " ") + u[j];
    if (outs == k - 1) text += "\ninputs";
    b.programs.push_back(text + "\n" + it->second);
    kept.push_back("program=#" + std::to_string(b.programs.size() - 1));
    return spiceJoin(kept);
}

namespace {

/// The group that starts a text, "{...}" or "(...)", without its braces; the text after it into `rest`.
std::string group(const std::string& s, std::string& rest) {
    const char open = s.empty() ? ' ' : s[0], close = open == '{' ? '}' : ')';
    if (open == '{' || open == '(') {
        int depth = 0;
        for (size_t p = 0; p < s.size(); ++p) {
            depth += s[p] == open ? 1 : s[p] == close ? -1 : 0;
            if (depth != 0) continue;
            rest = spiceTrim(s.substr(p + 1));
            return s.substr(1, p - 1);
        }
    }
    const size_t eq = std::min(s.find('='), s.size());
    rest = s.substr(eq);
    return s.substr(0, eq);
}

/// An expression without braces, quotes and blanks, the parameters in.
std::string bareExpr(const std::string& e, const Scope& scope) {
    std::string plain, out;
    bool quoted = false;
    for (char c : e) {
        if (c == '\'') plain += quoted ? ')' : '(', quoted = !quoted;
        else plain += c == '{' ? '(' : c == '}' ? ')' : c;
    }
    for (char c : rewriteExpr(plain, scope, Names{}))
        if (c != ' ' && c != '\t') out += c;
    return out;
}

}  // namespace

std::vector<std::vector<std::string>> laplaceLines(const std::string& low, const Scope& scope, int line) {
    if (low.empty() || (low[0] != 'e' && low[0] != 'g' && low[0] != 'b')) return {};
    size_t at = low.find("laplace");
    if (at == std::string::npos || (low[at - 1] != ' ' && low[at - 1] != '\t')) return {};
    std::string rest = spiceTrim(low.substr(at + 7)), in, h;
    if (rest.empty() || (rest[0] != '=' && rest[0] != '{' && rest[0] != '(' && rest[0] != 'v' && rest[0] != 'i')) return {};
    std::vector<std::string> t = spiceSplitPairs(spiceTokens(braces(low.substr(0, at), scope, line)));
    if (rest[0] == '=') {   // LTspice: ... in+ in- Laplace=H(s) [window= nfft= mtol=], or B1 a b V=... Laplace=H(s)
        h = rest.substr(1);
        for (const char* key : { " window=", " nfft=", " mtol=", " cache=" }) h = h.substr(0, h.find(key));
        if (t.size() > 3 && t[3].find('=') != std::string::npos) in = spiceJoin(t, 3), in = in.substr(in.find('=') + 1);
        else if (t.size() != 5) SpiceDeckBuilder::fail(line, t[0] + ": Laplace= needs four nodes before it");
    } else {   // PSpice: E1 a b LAPLACE {V(in)} = {H(s)}
        in = group(rest, h);
        while (!h.empty() && (h[0] == '=' || h[0] == ' ')) h.erase(0, 1);
    }
    const bool current = low[0] == 'g' || (low[0] == 'b' && t.size() > 3 && t[3][0] == 'i');
    if (t.size() < 3) SpiceDeckBuilder::fail(line, t[0] + ": too few nodes");
    std::vector<std::vector<std::string>> out(1);
    std::string a = t.size() > 3 ? t[3] : "", b = t.size() > 4 ? t[4] : "";
    if (!in.empty()) {
        in = bareExpr(in, scope);
        const size_t close = in.find(')');
        if (in.rfind("v(", 0) == 0 && close + 1 == in.size() && in.find('(', 2) == std::string::npos) {   // the voltage of a node or between two
            const std::string names = in.substr(2, close - 2);
            const size_t comma = names.find(',');
            a = names.substr(0, comma);
            b = comma == std::string::npos ? "0" : names.substr(comma + 1);
        } else {   // any other expression by a source of its own
            a = t[0] + "_in", b = "0";
            out.push_back({ "b_" + t[0] + "_in", a, b, "v=" + in });
        }
    }
    Scope own = scope;
    own.erase("s");
    const std::string id = low[0] == 'b' ? (current ? "g_" : "e_") + t[0] : t[0];
    out[0] = { id, t[1], t[2], a, b, "laplace=" + bareExpr(h, own) };
    return out;
}

}  // namespace ohm::spicex
