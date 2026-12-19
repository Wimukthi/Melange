// src/core/sim_spice_subckt.cpp - spiceExpand (sim_spice.h): before the element lines are read, the .include and .lib
// files are spliced in, .param and {expressions} are evaluated, the .subckt definitions are taken out and every X line
// is replaced by its definition's lines, renamed as ngspice does: node x1.n, part r.x1.r1, model x1.m, nested
// x1.x2.n.  Names that parts give other parts (F H K, v() and i() of B and POLY) follow.
#include "sim_spice.h"

#include <functional>
#include "sim_spice_expand.h"

namespace ohm {
using namespace spicex;

/// The definitions and the expansion.  See spiceExpand.
class SpiceExpander {
public:
    explicit SpiceExpander(SpiceDeckBuilder& b) : b_(b) {}

    struct Def {
        std::vector<std::string> pins;
        std::vector<std::pair<std::string, std::string>> defaults;   ///< params: name, expression
        std::vector<SpiceLogical> body;
        std::map<std::string, std::string> codes;   ///< .code name ... .endcode: the programs of its logic blocks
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
        std::vector<SpiceLogical> own;
        for (const SpiceLogical& l : top) {   // the global parameters first, in order, wherever they are
            const std::string low = spiceTightEquals(spiceLower(l.text));
            if (spiceStartsWith(low, ".param")) own.push_back(l);
        }
        inAnyOrder(own, global_, &b_);
        for (const SpiceLogical& l : top)
            if (const std::vector<std::string> t = spiceTokens(spiceLower(l.text)); t.size() > 1 && t[0] == ".model") topModels_.insert(t[1]);
        std::vector<SpiceLogical> out;
        const Names top0;
        for (const SpiceLogical& l : top) {
            const std::string low = spiceTightEquals(spiceLower(l.text));
            if (spiceStartsWith(low, ".param")) continue;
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
    std::set<std::string> topModels_;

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
            else if (u[0] == ".code") {   // the lines as they are, up to .endcode
                std::string& code = d.codes[u.size() > 1 ? u[1] : std::string()];
                for (++i; i < lines.size() && spiceTokens(spiceLower(lines[i].text)) != std::vector<std::string>{ ".endcode" }; ++i) code += lines[i].text + "\n";
                if (i >= lines.size()) SpiceDeckBuilder::fail(lines[at].number, ".code in " + t[1] + " has no .endcode");
            }
            else d.body.push_back(lines[i]);
        }
        if (i >= lines.size()) SpiceDeckBuilder::fail(lines[at].number, ".subckt " + t[1] + " has no .ends");
        if (defs_.count(t[1]) != 0) SpiceDeckBuilder::fail(lines[at].number, ".subckt " + t[1] + " is defined twice");
        defs_[t[1]] = std::move(d);
        return i;
    }

    /// name=value tokens from `from` on into `into`, each evaluated in `in` (which may be `into`).
    /// `top`: the deck's own .param lines, whose values the builder's `params` replace (stepping) and whose names it keeps.
    static void params(const std::vector<std::string>& t, size_t from, const Scope& in, Scope& into, int number,
                       SpiceDeckBuilder* top = nullptr) {
        for (size_t k = from; k < t.size(); ++k) {
            const size_t eq = t[k].find('=');
            if (eq == std::string::npos || eq == 0) SpiceDeckBuilder::fail(number, t[k] + " is not name=value");
            std::string v = t[k].substr(eq + 1);
            if (v.size() >= 2 && (v.front() == '{' || v.front() == '\'')) v = v.substr(1, v.size() - 2);
            const std::string name = t[k].substr(0, eq);
            const auto given = top != nullptr ? top->params.find(name) : SpiceDeckBuilder::Scope::const_iterator{};
            into[name] = top != nullptr && given != top->params.end() ? given->second : evalConst(v, in, number);
            if (top != nullptr) top->globalParams.insert(name);
        }
    }

    /// .param lines, of which one may use what a later one sets.
    static void inAnyOrder(std::vector<SpiceLogical> lines, Scope& scope, SpiceDeckBuilder* top) {
        for (size_t before = lines.size() + 1; !lines.empty();) {
            const bool last = lines.size() >= before;   // no line was read in the round before: say what is wrong
            before = lines.size();
            std::vector<SpiceLogical> later;
            for (const SpiceLogical& l : lines) {
                try {
                    params(spiceParamWords(spiceLower(l.text)), 0, scope, scope, l.number, top);
                } catch (const CircuitError&) {
                    if (last) throw;
                    later.push_back(l);
                }
            }
            lines = std::move(later);
        }
    }

    /// One element line of an instance (the identity at the top level), renamed into `out`; an X line expands.
    void line(const SpiceLogical& l, const Scope& scope, const Names& names, int depth, std::vector<SpiceLogical>& out) {
        std::vector<std::string> t = spiceTokens(braces(spiceTightEquals(spiceLower(l.text)), scope, l.number));
        if (t.empty()) return;
        {
            std::vector<std::vector<std::string>> lines = spiceDialect(t, l.number);
            t = lines.empty() ? std::vector<std::string>() : lines[0];
            for (size_t k = 1; k < lines.size(); ++k) line({ l.number, spiceJoin(lines[k]) }, scope, names, depth, out);
            if (t.empty()) return;
        }
        const char letter = t[0][0];
        if (letter == 'x') return instance(t, scope, names, depth, l.number, out);
        auto nodes = [&](size_t from, size_t to) { for (size_t k = from; k < to && k < t.size(); ++k) t[k] = names.node(t[k]); };
        auto model = [&](size_t k) { if (k < t.size()) t[k] = names.model(t[k]); };
        const bool poly = t.size() > 3 && spiceStartsWith(t[3], "poly(");
        const bool value = t.size() > 3 && spiceStartsWith(t[3], "value=");
        switch (letter) {
            case 'd': nodes(1, 3); model(3); break;
            case 'q': case 'j': nodes(1, 4); model(4); break;
            case 'm': {   // M d g s b model, or a power MOSFET's M d g s model
                size_t words = 1;
                while (words < t.size() && t[words].find('=') == std::string::npos) ++words;
                const size_t at = words > 5 ? 5 : 4;
                nodes(1, at);
                model(at);
                break;
            }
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
            case 's': nodes(1, 5); model(5); break;
            case 'u': {   // a logic block: its nodes up to the word logic
                size_t k = 1;
                while (k < t.size() && t[k] != "logic") ++k;
                nodes(1, k);
                break;
            }
            case 'w': nodes(1, 3); if (t.size() > 3) t[3] = names.part(t[3]); model(4); break;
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

    /// U name nodes... logic outputs=N code=NAME [high= delay= ...]: a logic block whose program is the definition's
    /// .code NAME, its first N nodes outputs, the rest inputs, each by the name the line gives it.  The line with
    /// program=#k for the program, which the builder keeps.
    std::string logicBlock(const Def& d, const std::string& low, int number) {
        std::vector<std::string> u = spiceTokens(spiceTightEquals(low));
        size_t k = 1;
        while (k < u.size() && u[k] != "logic") ++k;
        if (k >= u.size()) SpiceDeckBuilder::fail(number, u[0] + ": a U line is a logic block: U name nodes... logic outputs=N code=NAME");
        size_t outs = 0;
        std::string code;
        std::vector<std::string> kept(u.begin(), u.begin() + static_cast<long long>(k) + 1);
        for (size_t j = k + 1; j < u.size(); ++j) {
            if (spiceStartsWith(u[j], "outputs=")) outs = static_cast<size_t>(std::max(std::atoi(u[j].c_str() + 8), 0));
            else if (spiceStartsWith(u[j], "code=")) code = u[j].substr(5);
            else kept.push_back(u[j]);
        }
        const auto it = d.codes.find(code);
        if (it == d.codes.end()) SpiceDeckBuilder::fail(number, u[0] + ": there is no .code " + code + " in its subcircuit");
        if (outs < 1 || outs > k - 1) SpiceDeckBuilder::fail(number, u[0] + ": outputs= must be between 1 and its number of nodes");
        std::string text = "outputs";
        for (size_t j = 1; j < k; ++j) text += (j == outs + 1 ? "\ninputs " : " ") + u[j];
        if (outs == k - 1) text += "\ninputs";
        b_.programs.push_back(text + "\n" + it->second);
        kept.push_back("program=#" + std::to_string(b_.programs.size() - 1));
        return spiceJoin(kept);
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
        for (const auto& [name, path] : names.models)   // the models of the definition around it
            if (topModels_.count(name) == 0) inner.models[name] = path;
        for (size_t p = 0; p < d.pins.size(); ++p) inner.pins[d.pins[p]] = names.node(t[1 + p]);
        Scope scope = global_;   // a definition sees the global parameters and its own, not its caller's
        for (const auto& [name, expr] : d.defaults) scope[name] = evalConst(expr, scope, number);
        params(t, k < t.size() && t[k] == "params:" ? k + 1 : k, caller, scope, number);   // k is t.size() without parameters
        std::vector<SpiceLogical> own;
        for (const SpiceLogical& l : d.body)
            if (spiceStartsWith(spiceLower(l.text), ".param")) own.push_back(l);
        inAnyOrder(own, scope, nullptr);
        for (const SpiceLogical& l : d.body) {   // its own .param and .model lines first
            const std::vector<std::string> u = spiceTokens(spiceTightEquals(spiceLower(l.text)));
            if (u.empty()) continue;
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
            const std::string dot = low[0] == '.' ? spiceTokens(low)[0] : std::string();
            if (dot == ".backanno" || dot == ".drawing" || dot == ".ic" || dot == ".nodeset" || dot == ".option" || dot == ".options") continue;   // for LTspice's own solver
            if (low[0] == '.') SpiceDeckBuilder::fail(l.number, sub + ": " + spiceTokens(low)[0] + " is not supported inside a subcircuit");
            if (low[0] == 'u') {
                line({ l.number, logicBlock(d, low, l.number) }, scope, inner, depth + 1, out);
                continue;
            }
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
