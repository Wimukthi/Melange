// src/core/sim_spice_subckt.cpp - spiceExpand (sim_spice.h): before the element lines are read, the .include and .lib
// files are spliced in, .param and {expressions} are evaluated, the .subckt definitions are taken out and every X line
// is replaced by its definition's lines, renamed as ngspice does: node x1.n, part r.x1.r1, model x1.m, nested
// x1.x2.n.  Names that parts give other parts (F H K, v() and i() of B and POLY) follow.
#include "sim_spice.h"

#include <cctype>
#include <functional>
#include "sim_expr.h"

namespace ohm {
namespace {

using Scope = std::map<std::string, double>;

bool identStart(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
bool identChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

/// How the names of one subcircuit instance are renamed; the identity at the top level.
struct Names {
    std::string path;                          ///< "x1", "x1.x2"; "" at the top level
    std::map<std::string, std::string> pins;   ///< the definition's pins -> the caller's nodes
    std::map<std::string, std::string> models; ///< the definition's own models -> their instance names
    std::string node(const std::string& n) const {
        if (path.empty() || n == "0") return n;
        const auto it = pins.find(n);
        return it != pins.end() ? it->second : path + "." + n;
    }
    std::string part(const std::string& id) const { return path.empty() || id.empty() ? id : id.substr(0, 1) + "." + path + "." + id; }
    std::string model(const std::string& m) const {
        const auto it = models.find(m);
        return it != models.end() ? it->second : m;
    }
};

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

}  // namespace

/// The definitions and the expansion.  See spiceExpand.
class SpiceExpander {
public:
    explicit SpiceExpander(SpiceDeckBuilder& b) : b_(b) {}

    struct Def {
        std::vector<std::string> pins;
        std::vector<std::pair<std::string, std::string>> defaults;   ///< params: name, expression
        std::vector<SpiceLogical> body;
    };

    /// Splices files in, takes the definitions out; the other lines go to `top`.  True when .end was seen.
    bool collect(const std::vector<SpiceLogical>& lines, const std::string& dir, int depth, std::vector<SpiceLogical>& top) {
        if (depth > 20) SpiceDeckBuilder::fail(lines.empty() ? 1 : lines[0].number, ".include or .lib nests too deeply");
        for (size_t i = 0; i < lines.size(); ++i) {
            const SpiceLogical& l = lines[i];
            const std::vector<std::string> t = spiceTokens(spiceLower(l.text));
            if (t.empty()) continue;
            const std::vector<std::string> orig = spiceTokens(l.text);   // file names keep their case
            if (t[0] == ".include" || t[0] == ".inc") {
                if (t.size() != 2) SpiceDeckBuilder::fail(l.number, ".include needs one file");
                const std::string path = spiceResolve(orig[1], dir);
                if (collect(renumber(spiceLogicalLines(spiceReadFile(path, l.number), nullptr), l.number), spiceDirOf(path), depth + 1, top)) return true;
            } else if (t[0] == ".lib" && t.size() == 3) {
                const std::string path = spiceResolve(orig[1], dir);
                const auto all = renumber(spiceLogicalLines(spiceReadFile(path, l.number), nullptr), l.number);
                if (collect(spiceLibSection(all, t[2], l.number), spiceDirOf(path), depth + 1, top)) return true;
            } else if ((t[0] == ".lib" && t.size() == 2) || t[0] == ".endl") {
                continue;   // a section's own marks, in a file brought in whole
            } else if (t[0] == ".subckt") {
                i = define(lines, i);
            } else if (t[0] == ".ends") {
                SpiceDeckBuilder::fail(l.number, ".ends without .subckt");
            } else {
                top.push_back(l);
                if (t[0] == ".end" && depth == 0) return true;
            }
        }
        return false;
    }

    std::vector<SpiceLogical> expand(const std::vector<SpiceLogical>& top) {
        for (const SpiceLogical& l : top) {   // the global parameters first, in order, wherever they are
            const std::string low = spiceTightEquals(spiceLower(l.text));
            if (spiceStartsWith(low, ".param ")) params(spiceTokens(low), 1, global_, global_, l.number);
        }
        std::vector<SpiceLogical> out;
        const Names top0;
        for (const SpiceLogical& l : top) {
            const std::string low = spiceTightEquals(spiceLower(l.text));
            if (spiceStartsWith(low, ".param ")) continue;
            if (low[0] == '.') {   // a .meas PARAM= is an expression of measurements: only the parameters are replaced
                const size_t param = spiceStartsWith(low, ".meas") ? low.find(" param=") : std::string::npos;
                out.push_back({ l.number, braces(low.substr(0, param), global_, l.number) +
                                              (param == std::string::npos ? "" : rewriteExpr(low.substr(param), global_, Names{})) });
                continue;
            }
            line(l, global_, top0, 0, out);
        }
        return out;
    }

private:
    SpiceDeckBuilder& b_;
    std::map<std::string, Def> defs_;
    Scope global_;

    static std::vector<SpiceLogical> renumber(std::vector<SpiceLogical> v, int number) {
        for (SpiceLogical& l : v) l.number = number;   // a problem in a file is reported at the line that brought it in
        return v;
    }

    /// .subckt name pins [params:] a=1 ...  up to its .ends; nested definitions are global.  Returns the .ends index.
    size_t define(const std::vector<SpiceLogical>& lines, size_t at) {
        const std::vector<std::string> t = spiceTokens(spiceTightEquals(spiceLower(lines[at].text)));
        if (t.size() < 2) SpiceDeckBuilder::fail(lines[at].number, ".subckt needs a name");
        Def d;
        for (size_t k = 2; k < t.size(); ++k) {
            const size_t eq = t[k].find('=');
            if (t[k] == "params:") continue;
            if (eq == std::string::npos) d.pins.push_back(t[k]);
            else d.defaults.push_back({ t[k].substr(0, eq), t[k].substr(eq + 1) });
        }
        size_t i = at + 1;
        for (; i < lines.size(); ++i) {
            const std::vector<std::string> u = spiceTokens(spiceLower(lines[i].text));
            if (u.empty()) continue;
            if (u[0] == ".subckt") i = define(lines, i);
            else if (u[0] == ".ends") break;
            else d.body.push_back(lines[i]);
        }
        if (i >= lines.size()) SpiceDeckBuilder::fail(lines[at].number, ".subckt " + t[1] + " has no .ends");
        if (defs_.count(t[1]) != 0) SpiceDeckBuilder::fail(lines[at].number, ".subckt " + t[1] + " is defined twice");
        defs_[t[1]] = std::move(d);
        return i;
    }

    /// name=value tokens from `from` on into `into`, each evaluated in `in` (which may be `into`).
    static void params(const std::vector<std::string>& t, size_t from, const Scope& in, Scope& into, int number) {
        for (size_t k = from; k < t.size(); ++k) {
            const size_t eq = t[k].find('=');
            if (eq == std::string::npos || eq == 0) SpiceDeckBuilder::fail(number, t[k] + " is not name=value");
            std::string v = t[k].substr(eq + 1);
            if (v.size() >= 2 && (v.front() == '{' || v.front() == '\'')) v = v.substr(1, v.size() - 2);
            into[t[k].substr(0, eq)] = evalConst(v, in, number);
        }
    }

    /// One element line of an instance (the identity at the top level), renamed into `out`; an X line expands.
    void line(const SpiceLogical& l, const Scope& scope, const Names& names, int depth, std::vector<SpiceLogical>& out) {
        std::vector<std::string> t = spiceTokens(braces(spiceTightEquals(spiceLower(l.text)), scope, l.number));
        if (t.empty()) return;
        const char letter = t[0][0];
        if (letter == 'x') return instance(t, scope, names, depth, l.number, out);
        auto nodes = [&](size_t from, size_t to) { for (size_t k = from; k < to && k < t.size(); ++k) t[k] = names.node(t[k]); };
        auto model = [&](size_t k) { if (k < t.size()) t[k] = names.model(t[k]); };
        const bool poly = t.size() > 3 && spiceStartsWith(t[3], "poly(");
        const bool value = t.size() > 3 && spiceStartsWith(t[3], "value=");
        switch (letter) {
            case 'd': nodes(1, 3); model(3); break;
            case 'q': case 'j': nodes(1, 4); model(4); break;
            case 'm': nodes(1, 5); model(5); break;
            case 'e': case 'g': case 'f': case 'h': {
                const bool current = letter == 'f' || letter == 'h';
                if (poly) {   // POLY(n) controls coefficients: a VALUE expression, which the reader makes a B source
                    t = spiceSplitPairs(t);
                    const size_t n = static_cast<size_t>(std::max(std::atoi(t[3].c_str() + 5), 0)), per = current ? 1 : 2;
                    if (n == 0 || t.size() < 4 + per * n) SpiceDeckBuilder::fail(l.number, t[0] + ": POLY needs its controls");
                    std::vector<std::string> x;
                    for (size_t c = 0; c < n; ++c)
                        x.push_back(current ? "i(" + names.part(t[4 + c]) + ")" : "v(" + names.node(t[4 + 2 * c]) + "," + names.node(t[5 + 2 * c]) + ")");
                    std::vector<double> coef;
                    for (size_t k = 4 + per * n; k < t.size(); ++k) coef.push_back(b_.number(t[k], l.number, t[0]));
                    nodes(1, 3);
                    t = { t[0], t[1], t[2], "value=" + spicePoly(x, coef) };
                } else if (value) {
                    nodes(1, 3);
                    t = { t[0], t[1], t[2], "value=" + rewriteExpr(spiceJoin(t, 3).substr(6), scope, names) };
                } else if (current) {
                    nodes(1, 3);
                    if (t.size() > 3) t[3] = names.part(t[3]);
                } else {
                    nodes(1, 5);
                }
                break;
            }
            case 'k': for (size_t k = 1; k < 3 && k < t.size(); ++k) t[k] = names.part(t[k]); break;
            case 'b': {
                nodes(1, 3);
                const std::string rest = spiceJoin(t, 3);
                const size_t eq = rest.find('=');
                if (eq != std::string::npos) t = { t[0], t[1], t[2], rest.substr(0, eq + 1) + rewriteExpr(rest.substr(eq + 1), scope, names) };
                break;
            }
            default: nodes(1, 3); break;   // R C L V I; anything else the element reader refuses
        }
        t[0] = names.part(t[0]);
        out.push_back({ l.number, spiceJoin(t) });
    }

    /// X name nodes... subckt [params:] a=1 ...
    void instance(const std::vector<std::string>& t, const Scope& caller, const Names& names, int depth, int number, std::vector<SpiceLogical>& out) {
        if (depth > 50) SpiceDeckBuilder::fail(number, t[0] + ": subcircuits nest too deeply (or call themselves)");
        size_t k = 1;
        while (k < t.size() && t[k] != "params:" && t[k].find('=') == std::string::npos) ++k;
        if (k < 3) SpiceDeckBuilder::fail(number, t[0] + " needs its nodes and a subcircuit name");
        const std::string sub = t[k - 1];
        const auto it = defs_.find(sub);
        if (it == defs_.end()) SpiceDeckBuilder::fail(number, t[0] + " names no subcircuit " + sub);
        const Def& d = it->second;
        if (d.pins.size() != k - 2)
            SpiceDeckBuilder::fail(number, t[0] + ": " + sub + " has " + std::to_string(d.pins.size()) + " pins, the line gives " + std::to_string(k - 2));
        Names inner;
        inner.path = names.path.empty() ? t[0] : names.path + "." + t[0];
        for (size_t p = 0; p < d.pins.size(); ++p) inner.pins[d.pins[p]] = names.node(t[1 + p]);
        Scope scope = global_;   // a definition sees the global parameters and its own, not its caller's
        for (const auto& [name, expr] : d.defaults) scope[name] = evalConst(expr, scope, number);
        params(t, t[k] == "params:" ? k + 1 : k, caller, scope, number);
        for (const SpiceLogical& l : d.body) {   // its own .param and .model lines first
            const std::vector<std::string> u = spiceTokens(spiceTightEquals(spiceLower(l.text)));
            if (u.empty()) continue;
            if (u[0] == ".param") params(u, 1, scope, scope, l.number);
            if (u[0] == ".model" && u.size() > 1) inner.models[u[1]] = inner.path + "." + u[1];
        }
        for (const SpiceLogical& l : d.body) {
            const std::string low = spiceLower(l.text);
            if (spiceStartsWith(low, ".param")) continue;
            if (spiceStartsWith(low, ".model")) {
                std::vector<std::string> u = spiceTokens(braces(spiceTightEquals(low), scope, l.number));
                if (u.size() > 1) u[1] = inner.model(u[1]);
                out.push_back({ l.number, spiceJoin(u) });
                continue;
            }
            if (low[0] == '.') SpiceDeckBuilder::fail(l.number, sub + ": " + spiceTokens(low)[0] + " is not supported inside a subcircuit");
            line(l, scope, inner, depth + 1, out);
        }
    }
};

std::vector<SpiceLogical> spiceExpand(SpiceDeckBuilder& b, const std::vector<SpiceLogical>& lines, const std::string& dir) {
    SpiceExpander x(b);
    std::vector<SpiceLogical> top;
    x.collect(lines, dir, 0, top);
    return x.expand(top);
}

}  // namespace ohm
