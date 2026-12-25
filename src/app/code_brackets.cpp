// src/app/code_brackets.cpp - code_text.h: the brackets of a program, without those in its comments and texts.
#include "code_text.h"

namespace ohm {

namespace {

/// Goes through the program up to `end` and gives each bracket to f(place, character).  False: `end` is in a comment or a text.
template <class F>
bool eachBracket(const std::vector<std::string>& lines, CodePos end, F f) {
    bool block = false;
    for (int k = 0; k <= end.line; ++k) {
        const std::string& l = lines[static_cast<size_t>(k)];
        const size_t n = k == end.line ? static_cast<size_t>(end.col) : l.size();
        char quote = '\0';
        for (size_t i = 0; i < n; ++i) {
            const char c = l[i], next = i + 1 < l.size() ? l[i + 1] : '\0';
            if (block) {
                if (c == '*' && next == '/') block = false, ++i;
            } else if (quote != '\0') {
                if (c == '\\') ++i;
                else if (c == quote) quote = '\0';
            } else if (c == '/' && next == '/') {
                if (k == end.line) return false;
                break;
            } else if (c == '/' && next == '*') {
                block = true, ++i;
            } else if (c == '"' || c == '\'') {
                quote = c;
            } else if (std::string("()[]{}").find(c) != std::string::npos) {
                f(CodePos{ k, static_cast<int>(i) }, c);
            }
        }
        if (k == end.line && quote != '\0') return false;
    }
    return !block;
}

bool opens(char c) { return c == '(' || c == '[' || c == '{'; }

}  // namespace

bool CodeText::openAt(CodePos p, std::vector<CodePos>& open) const {
    return eachBracket(lines_, p, [&](CodePos at, char c) {
        if (opens(c)) open.push_back(at);
        else if (!open.empty()) open.pop_back();
    });
}

bool CodeText::partner(CodePos p, CodePos& other) const {
    std::vector<std::pair<CodePos, char>> open;
    bool found = false, fits = false;
    eachBracket(lines_, { count() - 1, static_cast<int>(lines_.back().size()) }, [&](CodePos at, char c) {
        if (opens(c)) {
            open.push_back({ at, c });
        } else if (!open.empty()) {
            const auto [from, o] = open.back();
            open.pop_back();
            if (found || (at != p && from != p)) return;
            found = true;
            other = at == p ? from : at;
            fits = (o == '(' && c == ')') || (o == '[' && c == ']') || (o == '{' && c == '}');
        }
    });
    return found && fits;
}

}  // namespace ohm
