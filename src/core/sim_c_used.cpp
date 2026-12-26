// src/core/sim_c_used.cpp - which functions of the library's Arduino.h a sketch uses.  See sim_c_lex.h.
#include "sim_c_lex.h"

#include <algorithm>
#include <set>

namespace ohm::sim {

using Kind = CToken::Kind;

void addUsed(const std::vector<CToken>& extra, std::vector<CToken>& out) {
    struct Piece {
        std::string name;
        size_t from, to;
        bool used = false;
    };
    std::vector<Piece> pieces;
    for (size_t k = 0; k < extra.size();) {
        Piece p{ "", k, k };
        int depth = 0;
        for (; k < extra.size(); ++k) {
            const std::string& t = extra[k].text;
            if (extra[k].kind != Kind::Sign) continue;
            if (p.name.empty() && (t == "(" || t == "=" || t == ";" || t == "[") && k > p.from) p.name = extra[k - 1].text;
            depth += t == "{" ? 1 : t == "}" ? -1 : 0;
            if (depth == 0 && (t == ";" || t == "}")) break;
        }
        p.to = k = std::min(k + 1, extra.size());
        pieces.push_back(p);
    }
    std::set<std::string> own, wanted;
    const auto look = [&](const std::vector<CToken>& t, size_t from, size_t to, bool program) {
        for (size_t k = from; k < to; ++k) {
            if (t[k].kind != Kind::Name) continue;
            if (program && k > 0 && k + 1 < to && t[k - 1].kind == Kind::Name && t[k + 1].text == "(" && t[k - 1].text != "return" && t[k - 1].text != "else") own.insert(t[k].text);
            wanted.insert(k > 1 && t[k - 1].text == "." && t[k - 2].text == "Serial" ? "Serial_" + t[k].text : t[k].text);
        }
    };
    look(out, 0, out.size(), true);
    for (bool more = true; more;) {
        more = false;
        for (Piece& p : pieces) {
            if (p.used || wanted.count(p.name) == 0 || own.count(p.name) != 0) continue;
            p.used = more = true;
            look(extra, p.from, p.to, false);
        }
    }
    std::vector<CToken> first;
    for (const Piece& p : pieces)
        if (p.used) first.insert(first.end(), extra.begin() + static_cast<std::ptrdiff_t>(p.from), extra.begin() + static_cast<std::ptrdiff_t>(p.to));
    out.insert(out.begin(), first.begin(), first.end());
}

}  // namespace ohm::sim
