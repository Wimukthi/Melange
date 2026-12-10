// src/core/sim_spice_expand.cpp - sim_spice_expand.h: parameters put into expressions, constants evaluated.
#include "sim_spice_expand.h"

#include "sim_expr.h"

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

}  // namespace ohm::spicex
