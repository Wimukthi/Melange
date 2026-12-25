// src/app/code_text.cpp - code_text.h: the program editor's text, its caret, and its changes with undo.
#include "code_text.h"

#include <algorithm>
#include <cctype>

namespace ohm {

namespace {

bool isWord(char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || (static_cast<unsigned char>(c) & 0x80) != 0; }
bool isRest(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }   // of a character of UTF-8
int size(const std::string& s) { return static_cast<int>(s.size()); }
char at(const std::string& s, int k) { return k >= 0 && k < size(s) ? s[static_cast<size_t>(k)] : '\0'; }

/// \r\n becomes \n, and a tab the blanks to the next stop.
std::string tidy(const std::string& text) {
    std::string out;
    int col = 0;
    for (size_t k = 0; k < text.size(); ++k) {
        const char c = text[k];
        if (c == '\r') {
            if (k + 1 < text.size() && text[k + 1] == '\n') continue;
            out += '\n', col = 0;
        } else if (c == '\t') {
            do out += ' ', ++col;
            while (col % CodeText::kIndent != 0);
        } else if (c == '\n' || static_cast<unsigned char>(c) >= ' ') {
            out += c;
            col = c == '\n' ? 0 : col + 1;
        }
    }
    return out;
}

std::vector<std::string> cut(const std::string& text) {
    std::vector<std::string> out(1);
    for (const char c : text)
        if (c == '\n') out.emplace_back();
        else out.back() += c;
    return out;
}

}  // namespace

int codeColumns(const std::string& line, int col) {
    int n = 0;
    for (int k = 0; k < std::min(col, size(line)); ++k) n += !isRest(line[static_cast<size_t>(k)]);
    return n;
}

int codeByte(const std::string& line, int column) {
    int k = 0;
    for (int n = 0; k < size(line) && n < column; ++n) {
        ++k;
        while (isRest(at(line, k))) ++k;
    }
    return k;
}

void CodeText::set(const std::string& text) {
    lines_ = cut(tidy(text));
    steps_.clear();
    at_ = 0;
    ++revision_;
    caret = anchor = {};
    wanted_ = -1;
}

std::string CodeText::text() const { return between({ 0, 0 }, { count() - 1, size(lines_.back()) }); }

std::string CodeText::between(CodePos a, CodePos b) const {
    if (a.line == b.line) return line(a.line).substr(static_cast<size_t>(a.col), static_cast<size_t>(b.col - a.col));
    std::string out = line(a.line).substr(static_cast<size_t>(a.col)) + "\n";
    for (int k = a.line + 1; k < b.line; ++k) out += line(k) + "\n";
    return out + line(b.line).substr(0, static_cast<size_t>(b.col));
}

std::string CodeText::selection() const { return between(from(), to()); }

CodePos CodeText::clamped(CodePos p) const {
    p.line = std::clamp(p.line, 0, count() - 1);
    p.col = std::clamp(p.col, 0, size(line(p.line)));
    while (p.col > 0 && isRest(at(line(p.line), p.col))) --p.col;
    return p;
}

void CodeText::go(CodePos p, bool select) {
    caret = clamped(p);
    if (!select) anchor = caret;
    wanted_ = -1;
}

void CodeText::selectAll() {
    anchor = { 0, 0 };
    caret = { count() - 1, size(lines_.back()) };
}

void CodeText::selectWord(CodePos p) {
    p = clamped(p);
    CodePos start;
    std::string w = wordAt(p, &start);
    if (w.empty() && p.col < size(line(p.line))) start = p, w = line(p.line).substr(static_cast<size_t>(p.col), 1);
    if (w.empty()) return go(p, false);
    anchor = start;
    caret = { start.line, start.col + size(w) };
}

void CodeText::selectLine(int k) {
    k = std::clamp(k, 0, count() - 1);
    anchor = { k, 0 };
    caret = k + 1 < count() ? CodePos{ k + 1, 0 } : CodePos{ k, size(line(k)) };
}

CodePos CodeText::after(CodePos p) const {
    if (p.col >= size(line(p.line))) return p.line + 1 < count() ? CodePos{ p.line + 1, 0 } : p;
    ++p.col;
    while (isRest(at(line(p.line), p.col))) ++p.col;
    return p;
}

CodePos CodeText::before(CodePos p) const {
    if (p.col == 0) return p.line > 0 ? CodePos{ p.line - 1, size(line(p.line - 1)) } : p;
    --p.col;
    while (p.col > 0 && isRest(at(line(p.line), p.col))) --p.col;
    return p;
}

std::string CodeText::wordAt(CodePos p, CodePos* start) const {
    const std::string& l = line(p.line);
    int a = p.col, b = p.col;
    while (a > 0 && isWord(at(l, a - 1))) --a;
    while (b < size(l) && isWord(at(l, b))) ++b;
    if (start != nullptr) *start = { p.line, a };
    return l.substr(static_cast<size_t>(a), static_cast<size_t>(b - a));
}

int CodeText::indentOf(int k) const {
    int n = 0;
    while (at(line(k), n) == ' ') ++n;
    return n;
}

void CodeText::move(Step s, bool select, int lines) {
    const bool vertical = s == Step::Up || s == Step::Down;
    CodePos p = caret;
    if (!select && selected() && (s == Step::Left || s == Step::Right)) return go(s == Step::Left ? from() : to(), false);
    const int column = codeColumns(line(p.line), p.col), aim = wanted_ >= 0 ? wanted_ : column;
    switch (s) {
        case Step::Left: p = before(p); break;
        case Step::Right: p = after(p); break;
        case Step::Up:
        case Step::Down: {
            const int to = p.line + (s == Step::Up ? -lines : lines);
            if (to < 0) p = { 0, 0 };
            else if (to >= count()) p = { count() - 1, size(lines_.back()) };
            else p = { to, codeByte(line(to), aim) };
            break;
        }
        case Step::WordLeft:
            if (p.col == 0) {
                p = before(p);
                break;
            }
            while (p.col > 0 && at(line(p.line), p.col - 1) == ' ') --p.col;
            if (p.col > 0 && !isWord(at(line(p.line), p.col - 1))) --p.col;
            else
                while (p.col > 0 && isWord(at(line(p.line), p.col - 1))) --p.col;
            break;
        case Step::WordRight:
            if (p.col >= size(line(p.line))) {
                p = after(p);
                break;
            }
            if (isWord(at(line(p.line), p.col)))
                while (isWord(at(line(p.line), p.col))) ++p.col;
            else if (at(line(p.line), p.col) != ' ') ++p.col;
            while (at(line(p.line), p.col) == ' ') ++p.col;
            break;
        case Step::Home: {   // to the first letter, then to the edge
            const int in = indentOf(p.line);
            p.col = p.col == in ? 0 : in;
            break;
        }
        case Step::End: p.col = size(line(p.line)); break;
        case Step::Start: p = { 0, 0 }; break;
        case Step::Finish: p = { count() - 1, size(lines_.back()) }; break;
    }
    go(p, select);
    if (vertical) wanted_ = aim;
}

// ---------------------------------------------------------------------------------------------- the changes

CodePos CodeText::splice(CodePos a, CodePos b, const std::string& s) {
    std::vector<std::string> in = cut(s);
    const std::string tail = line(b.line).substr(static_cast<size_t>(b.col));
    in.front() = line(a.line).substr(0, static_cast<size_t>(a.col)) + in.front();
    const CodePos end{ a.line + static_cast<int>(in.size()) - 1, size(in.back()) };
    in.back() += tail;
    lines_.erase(lines_.begin() + a.line, lines_.begin() + b.line + 1);
    lines_.insert(lines_.begin() + a.line, in.begin(), in.end());
    ++revision_;
    return end;
}

void CodeText::change(CodePos a, CodePos b, const std::string& s, bool typing, bool together) {
    Change c{ a, between(a, b), s, caret, anchor, {}, {}, together, typing };
    const CodePos end = splice(a, b, s);
    go(end, false);
    c.caretAfter = c.anchorAfter = end;
    steps_.resize(static_cast<size_t>(at_));
    if (typing && !steps_.empty() && steps_.back().typing && c.was.empty() && steps_.back().caretAfter == a && s != " ") {   // the word goes on
        steps_.back().is += s;
        steps_.back().caretAfter = steps_.back().anchorAfter = end;
        return;
    }
    steps_.push_back(std::move(c));
    at_ = static_cast<int>(steps_.size());
}

void CodeText::undo() {
    while (at_ > 0) {
        const Change& c = steps_[static_cast<size_t>(--at_)];
        CodePos end = c.at;
        for (const char k : c.is) end = k == '\n' ? CodePos{ end.line + 1, 0 } : CodePos{ end.line, end.col + 1 };
        splice(c.at, end, c.was);
        caret = c.caret, anchor = c.anchor;
        if (!c.together) break;
    }
    wanted_ = -1;
}

void CodeText::redo() {
    while (at_ < static_cast<int>(steps_.size())) {
        const Change& c = steps_[static_cast<size_t>(at_++)];
        CodePos end = c.at;
        for (const char k : c.was) end = k == '\n' ? CodePos{ end.line + 1, 0 } : CodePos{ end.line, end.col + 1 };
        splice(c.at, end, c.is);
        caret = c.caretAfter, anchor = c.anchorAfter;
        if (at_ >= static_cast<int>(steps_.size()) || !steps_[static_cast<size_t>(at_)].together) break;
    }
    wanted_ = -1;
}

void CodeText::replace(CodePos a, CodePos b, const std::string& s) { change(clamped(a), clamped(b), tidy(s)); }

void CodeText::setText(const std::string& text) {
    change({ 0, 0 }, { count() - 1, size(lines_.back()) }, tidy(text));
    go({ 0, 0 }, false);
}

void CodeText::insert(const std::string& s) { change(from(), to(), tidy(s)); }

void CodeText::lineSpan(int& a, int& b) const {
    a = from().line, b = to().line;
    if (b > a && to().col == 0) --b;   // a selection that ends at a line's start does not have that line
}

void CodeText::type(const std::string& s) {
    static const std::string kOpen = "([{", kClose = ")]}";
    const char c = s.size() == 1 ? s[0] : '\0', next = at(line(caret.line), caret.col), last = at(line(caret.line), caret.col - 1);
    std::vector<CodePos> open;
    const bool code = c != '\0' && openAt(from(), open);
    if (selected() && c != '\0' && (kOpen.find(c) != std::string::npos || c == '"')) {   // around what is selected
        const std::string in = selection();
        const size_t k = kOpen.find(c);
        change(from(), to(), s + in + (k == std::string::npos ? '"' : kClose[k]));
        return;
    }
    if (!selected() && c != '\0' && c == next && (kClose.find(c) != std::string::npos || ((c == '"' || c == '\'') && last != '\\'))) {
        const bool own = c == '"' || c == '\'' || !open.empty();   // over the one that closed itself
        if (own) return go(after(caret), false);
    }
    if (c == '}' && !selected() && indentOf(caret.line) == size(line(caret.line)) && caret.col == size(line(caret.line)) && !open.empty()) {
        change({ caret.line, 0 }, caret, std::string(static_cast<size_t>(indentOf(open.back().line)), ' ') + "}");
        return;
    }
    const bool room = next == '\0' || next == ' ' || kClose.find(next) != std::string::npos || next == ';' || next == ',';
    const size_t k = c == '\0' ? std::string::npos : kOpen.find(c);
    const bool quote = (c == '"' || c == '\'') && !isWord(last) && last != c;
    if (!selected() && code && room && (k != std::string::npos || quote)) {
        change(caret, caret, s + (quote ? c : kClose[k]));
        go(before(caret), false);
        steps_.back().caretAfter = steps_.back().anchorAfter = caret;
        return;
    }
    change(from(), to(), s, true);
}

void CodeText::enter() {
    const CodePos a = from(), b = to();
    std::string head = line(a.line).substr(0, static_cast<size_t>(a.col));
    while (!head.empty() && head.back() == ' ') head.pop_back();
    const int in = std::min(indentOf(a.line), a.col);
    const bool deeper = !head.empty() && head.back() == '{';
    const char next = at(line(b.line), b.col);
    const std::string same(static_cast<size_t>(in), ' '), more(static_cast<size_t>(in + (deeper ? kIndent : 0)), ' ');
    if (deeper && next == '}') {   // the } goes below, the caret between
        change(a, b, "\n" + more + "\n" + same);
        go({ a.line + 1, size(more) }, false);
        steps_.back().caretAfter = steps_.back().anchorAfter = caret;
        return;
    }
    CodePos skip = b;
    while (at(line(skip.line), skip.col) == ' ') ++skip.col;   // blanks after the caret do not come along
    change(a, skip, "\n" + more);
}

void CodeText::backspace(bool word) {
    if (selected()) return change(from(), to(), "");
    const CodePos p = caret;
    const std::string& l = line(p.line);
    if (word) {
        move(Step::WordLeft, false);
        const CodePos a = caret;
        caret = anchor = p;
        if (a != p) change(a, p, "");
        return;
    }
    const char last = at(l, p.col - 1), next = at(l, p.col);
    if ((last == '(' && next == ')') || (last == '[' && next == ']') || (last == '{' && next == '}') || (last == '"' && next == '"'))
        return change(before(p), after(p), "");
    if (p.col > 0 && p.col <= indentOf(p.line)) return change({ p.line, (p.col - 1) / kIndent * kIndent }, p, "");   // a step back
    if (before(p) != p) change(before(p), p, "");
}

void CodeText::erase(bool word) {
    if (selected()) return change(from(), to(), "");
    const CodePos p = caret;
    if (word) move(Step::WordRight, false);
    const CodePos e = word ? caret : after(p);
    caret = anchor = p;
    if (e != p) change(p, e, "");
}

void CodeText::tab(bool back) {
    int a = 0, b = 0;
    lineSpan(a, b);
    if (!back && a == b && !(selected() && from().col == 0 && to().line > a)) {
        const int column = codeColumns(line(from().line), from().col);
        return insert(std::string(static_cast<size_t>(kIndent - column % kIndent), ' '));
    }
    const CodePos c0 = caret, a0 = anchor;
    int moved = 0;
    std::string out;
    for (int k = a; k <= b; ++k) {
        const int in = indentOf(k), by = back ? -std::min(in, kIndent) : line(k).empty() ? 0 : kIndent;
        moved = k == c0.line ? by : moved;
        out += (k > a ? "\n" : "") + (by < 0 ? line(k).substr(static_cast<size_t>(-by)) : std::string(static_cast<size_t>(by), ' ') + line(k));
    }
    if (out == between({ a, 0 }, { b, size(line(b)) })) return;
    change({ a, 0 }, { b, size(line(b)) }, out);
    if (a == b && c0 == a0) {
        go({ a, std::max(c0.col + moved, 0) }, false);
    } else {
        anchor = { a, 0 };
        caret = b + 1 < count() ? CodePos{ b + 1, 0 } : CodePos{ b, size(line(b)) };
    }
    steps_.back().caretAfter = caret, steps_.back().anchorAfter = anchor;
}

void CodeText::comment() {
    int a = 0, b = 0, in = 1000;
    lineSpan(a, b);
    bool all = true;
    for (int k = a; k <= b; ++k) {
        if (indentOf(k) == size(line(k))) continue;
        in = std::min(in, indentOf(k));
        all = all && line(k).compare(static_cast<size_t>(indentOf(k)), 2, "//") == 0;
    }
    if (in == 1000) return;
    const bool many = selected();
    const CodePos was = caret;
    std::string out;
    int moved = 0;
    for (int k = a; k <= b; ++k) {
        std::string l = line(k);
        const size_t start = static_cast<size_t>(indentOf(k));
        if (start != l.size() && all) l.erase(start, at(l, static_cast<int>(start) + 2) == ' ' ? 3 : 2);
        else if (start != l.size()) l.insert(static_cast<size_t>(in), "// ");
        if (k == was.line) moved = size(l) - size(line(k));
        out += (k > a ? "\n" : "") + l;
    }
    change({ a, 0 }, { b, size(line(b)) }, out);
    if (many) anchor = { a, 0 };
    else go({ was.line, std::max(was.col + moved, 0) }, false);
    steps_.back().caretAfter = caret, steps_.back().anchorAfter = anchor;
}

void CodeText::duplicate() {
    if (selected()) {
        const std::string s = selection();
        const CodePos e = to();
        change(e, e, s);
        anchor = e;
        steps_.back().anchorAfter = e;
        return;
    }
    const CodePos was = caret;
    const CodePos e{ was.line, size(line(was.line)) };
    change(e, e, "\n" + std::string(line(was.line)));
    go({ was.line + 1, was.col }, false);
    steps_.back().caretAfter = steps_.back().anchorAfter = caret;
}

void CodeText::moveLines(int by) {
    int a = 0, b = 0;
    lineSpan(a, b);
    if (a + by < 0 || b + by >= count()) return;
    const CodePos c0 = caret, a0 = anchor;
    const std::string block = between({ a, 0 }, { b, size(line(b)) });
    if (by < 0) change({ a - 1, 0 }, { b, size(line(b)) }, block + "\n" + line(a - 1));
    else change({ a, 0 }, { b + 1, size(line(b + 1)) }, line(b + 1) + "\n" + block);
    caret = clamped({ c0.line + by, c0.col }), anchor = clamped({ a0.line + by, a0.col });
    steps_.back().caretAfter = caret, steps_.back().anchorAfter = anchor;
}

void CodeText::deleteLines() {
    int a = 0, b = 0;
    lineSpan(a, b);
    if (b + 1 < count()) change({ a, 0 }, { b + 1, 0 }, "");
    else if (a > 0) change({ a - 1, size(line(a - 1)) }, { b, size(line(b)) }, "");
    else change({ 0, 0 }, { b, size(line(b)) }, "");
}

}  // namespace ohm
