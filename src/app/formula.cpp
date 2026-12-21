// src/app/formula.cpp - formula.h: names in formulas and their units.
#include "formula.h"

#include "scope_math.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace ohm {

namespace {

bool wordChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '.' || c == '#' || c == '$'; }

/// "V" twice and "A" once as text: the few that have a name.
std::string named(int v, int a) {
    struct One { int v, a; const char* unit; };
    static const One all[] = { { 1, 0, "V" }, { 0, 1, "A" }, { 1, 1, "W" }, { 2, 0, "V\xC2\xB2" }, { 0, 2, "A\xC2\xB2" }, { 1, -1, "\xCE\xA9" }, { -1, 1, "S" } };
    for (const One& o : all)
        if (o.v == v && o.a == a) return o.unit;
    return {};
}

}  // namespace

bool sameName(const std::string& a, const std::string& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
           });
}

std::string formulaText(const std::string& typed, const std::vector<std::string>& names) {
    std::string out;
    for (size_t k = 0; k < typed.size();) {
        if (!wordChar(typed[k])) {
            out += typed[k++];
            continue;
        }
        size_t end = k;
        while (end < typed.size() && wordChar(typed[end])) ++end;
        const std::string word = typed.substr(k, end - k);
        size_t next = end;
        while (next < typed.size() && typed[next] == ' ') ++next;
        const bool call = next < typed.size() && typed[next] == '(';
        if (call && (sameName(word, "v") || sameName(word, "i"))) {   // v(...) as it is
            const size_t close = std::min(typed.find(')', next), typed.size() - 1);
            out += typed.substr(k, close + 1 - k);
            k = close + 1;
            continue;
        }
        const bool own = !call && std::isdigit(static_cast<unsigned char>(word[0])) == 0 &&
                         std::any_of(names.begin(), names.end(), [&](const std::string& n) { return sameName(n, word); });
        out += own ? "v(" + word + ")" : word;
        k = end;
    }
    return out;
}

std::string formulaUnit(const sim::Expression& e, const std::vector<std::string>& units, const std::vector<std::vector<double>>& samples) {
    const size_t n = e.vars().size();
    if (n == 0 || units.size() != n) return {};
    std::vector<double> grad(n), first(n), x(n);
    // Any time but 0, so that "P1 + time" is seen to be no plain volts.
    // By which power of two the result grows when every input of one unit doubles; false when by none.
    const auto power = [&](const std::string& unit, int& p) {
        int seen = 0;
        for (const std::vector<double>& s : samples) {
            const double f = e.eval(s.data(), 0.37, grad.data());
            if (!std::isfinite(f) || std::abs(f) < 1e-15) continue;
            for (size_t k = 0; k < n; ++k) x[k] = units[k] == unit ? 2 * s[k] : s[k];
            const double r = e.eval(x.data(), 0.37, grad.data()) / f;
            if (!(r > 0) || !std::isfinite(r)) return false;
            const double l = std::log2(r), whole = std::round(l);
            if (std::abs(l - whole) > 1e-6 || std::abs(whole) > 4 || (seen > 0 && static_cast<int>(whole) != p)) return false;
            p = static_cast<int>(whole);
            ++seen;
        }
        return seen > 1;
    };
    int v = 0, a = 0, other = 0;
    std::string odd;   // a math trace's own unit, W or a ratio
    for (const std::string& u : units)
        if (u != "V" && u != "A") {
            if (!odd.empty() && odd != u) return {};
            odd = u;
        }
    const auto uses = [&](const char* u) { return std::find(units.begin(), units.end(), u) != units.end(); };
    if ((!uses("V") || power("V", v)) && (!uses("A") || power("A", a)) && (odd.empty() || power(odd, other))) {
        if (other == 0) return named(v, a);
        return other == 1 && v == 0 && a == 0 ? odd : std::string();
    }
    // A trace moved up or down, 2 * P1 + 1: still in its own unit.
    if (std::any_of(units.begin(), units.end(), [&](const std::string& u) { return u != units[0]; })) return {};
    bool have = false;
    for (const std::vector<double>& s : samples) {
        if (!std::isfinite(e.eval(s.data(), 0.37, grad.data()))) continue;
        if (!have) first = grad, have = true;
        for (size_t k = 0; k < n; ++k)
            if (std::abs(grad[k] - first[k]) > 1e-9 * std::max(1.0, std::abs(first[k]))) return {};
    }
    return have && std::any_of(first.begin(), first.end(), [](double g) { return g != 0; }) ? units[0] : std::string();
}

std::string mathText(const ScopeMath& m, const std::vector<std::string>& names) {
    if (m.op == ScopeMath::Op::Formula) return m.expr;
    const std::string shown = mathLabel(m, names);   // "P1 − P2"
    std::string out;
    for (size_t k = 0; k < shown.size(); ++k) {
        const std::string three = shown.substr(k, 3), two = shown.substr(k, 2);
        if (three == "\xE2\x88\x92") out += '-', k += 2;
        else if (two == "\xC3\x97") out += '*', ++k;
        else if (two == "\xC3\xB7") out += '/', ++k;
        else out += shown[k];
    }
    return out;
}

std::vector<std::string> plainNames(const std::vector<std::string>& signals) {
    std::vector<std::string> out;
    for (const std::string& s : signals)
        if (s.size() > 3 && s.rfind("V(", 0) == 0 && s.back() == ')' && s.find(',') == std::string::npos) out.push_back(s.substr(2, s.size() - 3));
    return out;
}

bool formulaFits(const std::string& typed, const std::vector<std::string>& signals) {
    try {
        const sim::Expression e(formulaText(typed, plainNames(signals)));
        return std::all_of(e.vars().begin(), e.vars().end(), [&](const sim::Expression::Var& v) {
            const std::string want = (v.current ? "I(" : "V(") + v.name + ")";
            return std::any_of(signals.begin(), signals.end(), [&](const std::string& s) { return sameName(s, want); });
        });
    } catch (const CircuitError&) {
        return false;
    }
}

}  // namespace ohm
