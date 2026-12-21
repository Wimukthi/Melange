// src/core/sim_spice_func.cpp - .func lines: "lim(V(a), 5)" becomes the function's own expression with the values in it,
// before anything else reads the lines.  A function made in a .subckt is known in it and in those inside it.
#include "sim_spice.h"

#include <algorithm>
#include <cctype>
#include <map>

namespace ohm {

namespace {

struct Function {
    std::vector<std::string> args;
    std::string body;   ///< in brackets
};
using Functions = std::map<std::string, Function>;

bool inWord(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.' || c == '$'; }

/// The end of the bracket that opens at `at` (its ')'), npos when it never closes.
size_t closing(const std::string& s, size_t at) {
    int depth = 0;
    for (size_t k = at; k < s.size(); ++k) {
        if (s[k] == '(') ++depth;
        else if (s[k] == ')' && --depth == 0) return k;
    }
    return std::string::npos;
}

/// "a, (b,c)" -> "a", "(b,c)"
std::vector<std::string> pieces(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    int depth = 0;
    for (const char c : s) {
        if (c == '(' || c == '{') ++depth;
        if (c == ')' || c == '}') --depth;
        if (c == ',' && depth == 0) {
            out.push_back(spiceTrim(cur));
            cur.clear();
        } else {
            cur += c;
        }
    }
    if (!spiceTrim(cur).empty() || !out.empty()) out.push_back(spiceTrim(cur));
    return out;
}

/// ".func name(a,b) {body}", also "= body" and 'body'; false when it is not written so.
bool readFunction(const std::string& line, std::string& name, Function& f) {
    const size_t open = line.find('('), close = open == std::string::npos ? open : closing(line, open);
    if (close == std::string::npos) return false;
    name = spiceLower(spiceTrim(line.substr(5, open - 5)));
    for (const std::string& a : pieces(line.substr(open + 1, close - open - 1))) f.args.push_back(spiceLower(a));
    std::string b = spiceTrim(line.substr(close + 1));
    if (!b.empty() && b[0] == '=') b = spiceTrim(b.substr(1));
    if (b.size() > 1 && ((b.front() == '{' && b.back() == '}') || (b.front() == '\'' && b.back() == '\'') || (b.front() == '"' && b.back() == '"'))) b = b.substr(1, b.size() - 2);
    f.body = "(" + b + ")";
    return !name.empty() && std::all_of(name.begin(), name.end(), inWord) && !spiceTrim(b).empty();
}

/// The text with every word that `with` knows replaced.
std::string filled(const std::string& s, const std::map<std::string, std::string>& with) {
    std::string out;
    for (size_t k = 0; k < s.size();) {
        if (!inWord(s[k])) {
            out += s[k++];
            continue;
        }
        size_t e = k;
        while (e < s.size() && inWord(s[e])) ++e;
        const auto it = with.find(spiceLower(s.substr(k, e - k)));
        out += it != with.end() && (e >= s.size() || s[e] != '(') ? it->second : s.substr(k, e - k);
        k = e;
    }
    return out;
}

std::string used(const std::string& s, const Functions& known, int depth) {
    std::string out;
    for (size_t k = 0; k < s.size();) {
        if (!inWord(s[k])) {
            out += s[k++];
            continue;
        }
        size_t e = k;
        while (e < s.size() && inWord(s[e])) ++e;
        size_t open = e;
        while (open < s.size() && s[open] == ' ') ++open;
        const auto it = known.find(spiceLower(s.substr(k, e - k)));
        const size_t close = it != known.end() && open < s.size() && s[open] == '(' ? closing(s, open) : std::string::npos;
        const std::vector<std::string> values = close == std::string::npos ? std::vector<std::string>() : pieces(s.substr(open + 1, close - open - 1));
        if (close == std::string::npos || values.size() != it->second.args.size() || depth > 12 || out.size() > 200000) {
            out += s.substr(k, e - k);   // not a call, or a wrong one: whoever reads the line says so
            k = e;
            continue;
        }
        std::map<std::string, std::string> with;
        for (size_t n = 0; n < values.size(); ++n) with[it->second.args[n]] = "(" + used(values[n], known, depth + 1) + ")";
        out += filled(used(it->second.body, known, depth + 1), with);
        k = close + 1;
    }
    return out;
}

}  // namespace

void spiceUseFunctions(std::vector<SpiceLogical>& lines) {
    const auto isFunc = [](const std::string& low) { return low.rfind(".func", 0) == 0 && low.size() > 5 && std::isspace(static_cast<unsigned char>(low[5])); };
    if (std::none_of(lines.begin(), lines.end(), [&](const SpiceLogical& l) { return isFunc(spiceLower(l.text)); })) return;
    // Which functions each line can see: those of the .subckt it is in and of the ones around that.
    std::vector<Functions> scopes(1);
    std::vector<size_t> parent{ 0 }, at(lines.size()), open{ 0 };
    std::vector<bool> gone(lines.size(), false);
    for (size_t k = 0; k < lines.size(); ++k) {
        const std::string low = spiceLower(lines[k].text);
        if (low.rfind(".ends", 0) == 0 && open.size() > 1) open.pop_back();
        at[k] = open.back();
        if (low.rfind(".subckt", 0) == 0) {
            parent.push_back(open.back());
            scopes.emplace_back();
            open.push_back(scopes.size() - 1);
        } else if (isFunc(low)) {
            std::string name;
            Function f;
            if (readFunction(lines[k].text, name, f)) scopes[open.back()][name] = std::move(f), gone[k] = true;
        }
    }
    for (size_t k = 1; k < scopes.size(); ++k) scopes[k].insert(scopes[parent[k]].begin(), scopes[parent[k]].end());   // its own go first
    std::vector<SpiceLogical> out;
    for (size_t k = 0; k < lines.size(); ++k) {
        if (gone[k]) continue;
        const std::string low = spiceLower(lines[k].text);
        if (low.rfind(".ends", 0) != 0 && low.rfind(".drawing", 0) != 0) lines[k].text = used(lines[k].text, scopes[at[k]], 0);
        out.push_back(std::move(lines[k]));
    }
    lines = std::move(out);
}

}  // namespace ohm
