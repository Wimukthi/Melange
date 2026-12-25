// src/core/sch_hints_math.cpp - sch_hints.h: the values and texts of a rule.
#include "sch_hints.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <limits>

#include "sim_expr.h"

namespace ohm {

namespace {

constexpr double kNone = std::numeric_limits<double>::quiet_NaN();

bool letter(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
bool more(char c) { return letter(c) || std::isdigit(static_cast<unsigned char>(c)) || c == '.'; }

/// The position after the bracket that closes the one at `open`; npos for none.
size_t closing(const std::string& s, size_t open) {
    int deep = 0;
    for (size_t k = open; k < s.size(); ++k) {
        if (s[k] == '(') ++deep;
        else if (s[k] == ')' && --deep == 0) return k + 1;
    }
    return std::string::npos;
}

/// The expression as sim_expr.h reads it: every name a v(name), the shopping values worked out.
std::string plainExpression(const std::string& s, const HintLookup& values) {
    static const std::vector<std::string> nets = { "pins", "dc", "ground", "signal" };
    std::string out;
    for (size_t k = 0; k < s.size();) {
        if (std::isdigit(static_cast<unsigned char>(s[k])) || (s[k] == '.' && k + 1 < s.size() && std::isdigit(static_cast<unsigned char>(s[k + 1])))) {
            const size_t from = k;   // "4.7k", "1e-3"
            while (k < s.size() && (more(s[k]) || ((s[k] == '-' || s[k] == '+') && (s[k - 1] == 'e' || s[k - 1] == 'E')))) ++k;
            out += s.substr(from, k - from);
        } else if (letter(s[k])) {
            const size_t from = k;
            while (k < s.size() && more(s[k])) ++k;
            const std::string name = s.substr(from, k - from);
            size_t open = k;
            while (open < s.size() && s[open] == ' ') ++open;
            if (open >= s.size() || s[open] != '(') {
                out += name == "pi" ? name : "v(" + name + ")";
                continue;
            }
            const size_t end = closing(s, open);
            if (end == std::string::npos) throw CircuitError("a bracket is not closed");
            std::string inner = s.substr(open + 1, end - open - 2);
            if (std::find(nets.begin(), nets.end(), name) != nets.end()) {
                std::erase(inner, ' ');
                out += "v(" + name + "." + inner + ")";
                k = end;
            } else if (name == "e12" || name == "e12up" || name == "e12down" || name == "e24") {
                const double v = e12Value(hintValue(inner, values), name == "e12" || name == "e24" ? 0 : name == "e12up" ? 1 : -1, name == "e24");
                if (!std::isfinite(v)) {
                    out += "v(none)";
                } else {
                    char text[40];
                    std::snprintf(text, sizeof text, "(%.17g)", v);
                    out += text;
                }
                k = end;
            } else {
                out += name;   // sqrt, max ...
            }
        } else {
            out += s[k++];
        }
    }
    return out;
}

double evaluated(const std::string& expression, const HintLookup& values) {
    const sim::Expression e(plainExpression(expression, values));
    std::vector<double> v, grad(e.vars().size() + 1);
    for (const sim::Expression::Var& x : e.vars()) {
        v.push_back(x.current ? kNone : values(x.name));
        if (std::isnan(v.back())) return kNone;
    }
    v.push_back(0);
    const double r = e.eval(v.data(), 0, grad.data());
    return std::isfinite(r) ? r : kNone;
}

std::string shown(double v, const std::string& unit) {
    if (unit == "=") return formatValue(v);
    if (unit == "%") {
        char text[32];
        std::snprintf(text, sizeof text, "%.3g %%", v * 100);
        return text;
    }
    if (unit == "x") {
        char text[32];
        std::snprintf(text, sizeof text, std::abs(v) >= 1000 ? "%.0f" : "%.3g", v);
        return text;
    }
    // Three digits are enough to read.
    double r = v;
    if (v != 0) {
        const double p = std::pow(10.0, std::floor(std::log10(std::abs(v))) - 2);
        r = std::round(v / p) * p;
    }
    std::string s = spaced(formatValue(r, unit));
    if (const size_t at = s.rfind("Ohm"); at != std::string::npos) s.replace(at, 3, "\xCE\xA9");
    return s;
}

}  // namespace

double e12Value(double v, int way, bool fine) {
    if (!(v > 0) || !std::isfinite(v)) return kNone;
    static constexpr double steps[] = { 1, 1.2, 1.5, 1.8, 2.2, 2.7, 3.3, 3.9, 4.7, 5.6, 6.8, 8.2, 10 };
    static constexpr double between[] = { 1.1, 1.3, 1.6, 2, 2.4, 3, 3.6, 4.3, 5.1, 6.2, 7.5, 9.1 };   // E24 has these too
    const double p = std::pow(10.0, std::floor(std::log10(v) + 1e-9));
    const double m = v / p;
    double best = 1;
    if (way > 0) {
        for (const double s : steps)
            if (s >= m * (1 - 1e-6)) { best = s; break; }
    } else if (way < 0) {
        for (const double s : steps)
            if (s <= m * (1 + 1e-6)) best = s;
    } else {
        for (const double s : steps)
            if (std::abs(std::log(s / m)) < std::abs(std::log(best / m))) best = s;
        for (const double s : between)
            if (fine && std::abs(std::log(s / m)) < std::abs(std::log(best / m))) best = s;
    }
    char text[40];   // 4.7 * 1000 as it is written
    std::snprintf(text, sizeof text, "%.6g", best * p);
    return std::strtod(text, nullptr);
}

double hintValue(const std::string& expression, const HintLookup& values) {
    try {
        return evaluated(expression, values);
    } catch (const std::exception&) {
        return kNone;
    }
}

std::string hintExpressionError(const std::string& expression) {
    try {
        (void)evaluated(expression, [](const std::string&) { return 1.0; });
        return {};
    } catch (const std::exception& e) {
        return e.what();
    }
}

std::optional<std::string> hintText(const std::string& text, const HintLookup& values, const std::function<std::string(const std::string&)>& names) {
    std::string out;
    for (size_t k = 0; k < text.size();) {
        const size_t open = text.find('{', k), close = open == std::string::npos ? open : text.find('}', open);
        if (close == std::string::npos) return out + text.substr(k);
        out += text.substr(k, open - k);
        k = close + 1;
        const std::string in = text.substr(open + 1, close - open - 1);
        if (const std::string word = names(in); !word.empty()) {
            out += word;
            continue;
        }
        const size_t bar = in.rfind('|');   // "||" belongs to the expression, but no rule needs it in a text
        const double v = hintValue(in.substr(0, bar), values);
        if (std::isnan(v)) return std::nullopt;
        out += shown(v, bar == std::string::npos ? "x" : in.substr(bar + 1));
    }
    return out;
}

}  // namespace ohm
