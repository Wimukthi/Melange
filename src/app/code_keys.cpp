// src/app/code_keys.cpp - code_editor.h: the keys of the program editor, typing, the list of completions, find and replace.
#include "app_internal.h"

#include <algorithm>
#include <cctype>

namespace ohm {

namespace {

bool isWord(char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_'; }

std::string low(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

/// After any change or movement: the caret in view, the check waiting for a rest.
void touched(CodeEditor& e, int revision) {
    if (e.text.revision() != revision) e.quiet = 0;
    CodeDesk::show(e);
}

void nextProblem(CodeEditor& e, bool back) {
    if (e.problems.empty()) return CodeDesk::say(e, "Nothing is wrong in the program");
    std::vector<CodePos> at;
    for (const sim::CProblem& p : e.problems) at.push_back({ p.line - 1, p.column - 1 });
    std::sort(at.begin(), at.end());
    CodePos to = back ? at.back() : at.front();
    for (const CodePos& p : at)
        if (!back && e.text.caret < p) {
            to = p;
            break;
        } else if (back && p < e.text.caret) {
            to = p;
        }
    e.text.go(to, false);
    e.bottom = 0;
    CodeDesk::show(e);
}

}  // namespace

// ---------------------------------------------------------------------------------------------- completions

void CodeDesk::complete(CodeEditor& e, bool asked) {
    const bool was = e.list;
    e.list = false;
    e.dirty = true;
    if (e.text.selected() || e.book == nullptr) return;
    CodePos start;
    std::string w = e.text.wordAt(e.text.caret, &start);
    const std::string& l = e.text.line(start.line);
    if (e.text.caret.col != start.col + static_cast<int>(w.size())) return;   // in the middle of a word
    bool comment = codeInComment(e.text, start.line);
    for (const CodeRun& r : e.book->colours(l, comment))
        if (r.from < e.text.caret.col && r.to >= e.text.caret.col && (r.kind == CodeKind::Comment || r.kind == CodeKind::Text || r.kind == CodeKind::Number)) return;
    const bool serial = start.col >= 7 && l.compare(static_cast<size_t>(start.col) - 7, 7, "Serial.") == 0;
    if (!asked && !serial && w.size() < 2) return;
    if (serial) w = "Serial." + w;
    e.found = e.book->matches(w, e.text, start);
    if (serial) e.found.erase(std::remove_if(e.found.begin(), e.found.end(), [](const CodeHint& h) { return h.name.rfind("Serial.", 0) != 0; }), e.found.end());
    else if (!asked) e.found.erase(std::remove_if(e.found.begin(), e.found.end(), [](const CodeHint& h) { return h.name.rfind("Serial.", 0) == 0; }), e.found.end());
    if (e.found.size() > 200) e.found.resize(200);
    e.list = !e.found.empty();
    e.hot = e.listTop = 0;
    if (e.list && !was) e.still = 0;
}

void CodeDesk::put(CodeEditor& e, const std::string& text) {
    const CodePos a = e.text.from();
    const std::string& l = e.text.line(a.line);
    size_t in = 0;
    while (in < l.size() && l[in] == ' ') ++in;
    std::string s = text;
    for (const char* before : { "void ", "int " })   // "void set" + "void setup() {": the void is there already
        if (s.rfind(before, 0) == 0 && a.col >= static_cast<int>(std::string(before).size()) &&
            l.compare(static_cast<size_t>(a.col) - std::string(before).size(), std::string(before).size(), before) == 0) s.erase(0, std::string(before).size());
    std::string out;
    size_t caret = std::string::npos;
    for (const char c : s) {
        if (c == '^' && caret == std::string::npos) caret = out.size();
        else out += c;
        if (c == '\n') out += std::string(std::min(in, static_cast<size_t>(a.col)), ' ');
    }
    e.text.insert(out);
    if (caret == std::string::npos) return;
    CodePos p = a;
    for (size_t k = 0; k < caret; ++k) p = out[k] == '\n' ? CodePos{ p.line + 1, 0 } : CodePos{ p.line, p.col + 1 };
    e.text.go(p, false);
}

void CodeDesk::take(CodeEditor& e, const CodeHint& h) {
    CodePos start;
    (void)e.text.wordAt(e.text.caret, &start);
    if (h.name.rfind("Serial.", 0) == 0 && start.col >= 7 && e.text.line(start.line).compare(static_cast<size_t>(start.col) - 7, 7, "Serial.") == 0) start.col -= 7;
    std::string s = h.put.empty() ? h.name : h.put;
    const std::string& l = e.text.line(e.text.caret.line);
    const std::string rest = l.substr(static_cast<size_t>(e.text.caret.col));
    if (!rest.empty() && rest[0] == '(') s = h.name;   // the brackets are there
    else if (!s.empty() && s.back() == ';' && (rest.find_first_not_of(' ') != std::string::npos || l.find_first_not_of(' ') < static_cast<size_t>(start.col))) s.pop_back();   // inside an expression
    e.text.anchor = start;
    put(e, s);
    e.list = false;
    touched(e, -1);
}

// ---------------------------------------------------------------------------------------------- finding

bool CodeDesk::findNext(CodeEditor& e, bool back) {
    if (e.what.empty()) return false;
    const std::string all = low(e.text.text()), want = low(e.what);
    const auto offset = [&](CodePos p) {
        size_t n = 0;
        for (int k = 0; k < p.line; ++k) n += e.text.line(k).size() + 1;
        return n + static_cast<size_t>(p.col);
    };
    size_t at = back ? (offset(e.text.from()) == 0 ? std::string::npos : all.rfind(want, offset(e.text.from()) - 1)) : all.find(want, offset(e.text.to()));
    if (at == std::string::npos) at = back ? all.rfind(want) : all.find(want);   // round the end
    if (at == std::string::npos) {
        say(e, "\"" + e.what + "\" is not in the program");
        return false;
    }
    CodePos p;
    for (size_t left = at; left > e.text.line(p.line).size(); ++p.line) left -= e.text.line(p.line).size() + 1, at = left;
    p.col = static_cast<int>(at);
    if (p.line == 0) p.col = static_cast<int>(at);
    e.text.anchor = p;
    e.text.caret = { p.line, p.col + static_cast<int>(want.size()) };
    show(e);
    return true;
}

void CodeDesk::replaceAll(CodeEditor& e) {
    if (e.what.empty()) return;
    const std::string all = e.text.text(), lower = low(all), want = low(e.what);
    std::string out;
    size_t from = 0;
    int n = 0;
    for (size_t at = lower.find(want); at != std::string::npos; at = lower.find(want, from), ++n) {
        out += all.substr(from, at - from) + e.with;
        from = at + want.size();
    }
    if (n > 0) e.text.setText(out + all.substr(from));
    e.quiet = 0;
    say(e, n == 0 ? "\"" + e.what + "\" is not in the program" : "Replaced " + std::to_string(n) + (n == 1 ? " place" : " places"));
    show(e);
}

// ---------------------------------------------------------------------------------------------- keys

void CodeDesk::act(App& a, const std::string& key) {
    CodeEditor& e = a.ui.code;
    const int revision = e.text.revision();
    e.list = false;
    e.dirty = true;
    if (key == "upload") upload(a);
    else if (key == "undo") e.text.undo(), touched(e, revision);
    else if (key == "redo") e.text.redo(), touched(e, revision);
    else if (key == "comment") e.text.comment(), touched(e, revision);
    else if (key == "smaller") e.size = std::max(e.size - 1, 9.0f), show(e);
    else if (key == "larger") e.size = std::min(e.size + 1, 32.0f), show(e);
    else if (key == "find" && e.find != 0) e.find = 0;
    else if (key == "find" || key == "what") {
        e.find = 1;
        if (key == "find" && e.text.selected() && e.text.from().line == e.text.to().line) e.what = e.text.selection();
    } else if (key == "with") e.find = 2;
    else if (key == "nofind") e.find = 0;
    else if (key == "next" || key == "prev") findNext(e, key == "prev");
    else if (key == "all") replaceAll(e);
    else if (key == "replace") {
        if (e.text.selected() && low(e.text.selection()) == low(e.what)) e.text.insert(e.with), touched(e, revision);
        findNext(e, false);
    } else if (key.rfind("side", 0) == 0) e.side = key[4] - '0', e.sideTop = 0, e.sideHot = -1;
    else if (key.rfind("bottom", 0) == 0) e.bottom = key[6] - '0', e.bottomTop = 0, e.stay = true;
    else if (key == "copylog") {
        if (FrameDesk::host(a).copyText(e.status.log)) say(e, "Copied what the program sent");
    } else if (key.rfind("put:", 0) == 0) {
        if (const CodeHint* h = e.book->find(key.substr(4)); h != nullptr) put(e, h->put.empty() ? h->name : h->put);
        else put(e, key.substr(4));
        touched(e, revision);
    } else if (key.rfind("take:", 0) == 0) {
        for (const CodeSample& s : codeSamples())
            if (s.name == key.substr(5)) e.text.setText(fittedSample(s, *e.chip)), e.top = e.left = 0, say(e, "\"" + s.name + "\" is in the editor: Upload runs it, Undo brings yours back");
        touched(e, revision);
    }
}

bool CodeDesk::key(App& a, int k, Mods m, bool alt) {
    CodeEditor& e = a.ui.code;
    Host& host = FrameDesk::host(a);
    using Step = CodeText::Step;
    const int revision = e.text.revision();
    e.still = 0;
    if (k == App::kF5 || (m.ctrl && k == 'U') || (m.ctrl && k == App::kEnter)) return act(a, "upload"), true;
    if (m.ctrl && k == 'S') return settle(a), a.save(), true;
    if (m.ctrl && (k == 'F' || k == 'H')) {
        if (e.find != 0) e.find = 0;
        act(a, "find");
        if (k == 'H') e.find = e.what.empty() ? 1 : 2;
        return true;
    }
    if (k == kCodeF3) return e.what.empty() ? act(a, "find") : (void)findNext(e, m.shift), true;
    if (k == kCodeF8) return nextProblem(e, m.shift), true;
    if (m.ctrl && (k == App::kPlus || k == App::kMinus)) return act(a, k == App::kPlus ? "larger" : "smaller"), true;
    if (m.ctrl && k == '0') return e.size = 14, show(e), true;

    if (e.find == 1 || e.find == 2) {   // the row of the search is typed into
        std::string& s = e.find == 1 ? e.what : e.with;
        e.dirty = true;
        if (k == App::kEscape) e.find = 0;
        else if (k == App::kTab) e.find = 3 - e.find;
        else if (k == App::kEnter) act(a, e.find == 2 ? "replace" : m.shift ? "prev" : "next");
        else if (k == App::kBackspace) {
            while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) s.pop_back();
            if (!s.empty()) s.pop_back();
            if (m.ctrl) s.clear();
        } else if (m.ctrl && k == 'V') {
            for (const char c : host.modelText(Host::ModelFrom::Clipboard, ""))
                if (c == '\n' || c == '\r') break;
                else s += c;
        } else return !m.ctrl || k == App::kSpace;
        return true;
    }
    if (e.list) {
        const int n = static_cast<int>(e.found.size()), rows = std::min(n, 9);
        if (k == App::kUp || k == App::kDown || k == kCodePageUp || k == kCodePageDown) {
            const int by = k == App::kUp ? -1 : k == App::kDown ? 1 : k == kCodePageUp ? -8 : 8;
            e.hot = by == 1 && e.hot == n - 1 ? 0 : by == -1 && e.hot == 0 ? n - 1 : std::clamp(e.hot + by, 0, n - 1);
            e.listTop = std::clamp(e.listTop, std::max(0, e.hot - rows + 1), e.hot);
            e.dirty = true;
            return true;
        }
        if (k == App::kEnter || k == App::kTab) return take(e, e.found[static_cast<size_t>(e.hot)]), e.quiet = 0, true;
        if (k == App::kEscape) return e.list = false, e.dirty = true, true;
        if (k == App::kLeft || k == App::kRight || k == kCodeHome || k == kCodeEnd) e.list = false;
    }
    const CodeGeom g = codeGeom(e);
    switch (k) {
        case App::kEscape:
            if (e.find != 0) e.find = 0;
            else e.text.go(e.text.caret, false);
            break;
        case App::kLeft: e.text.move(m.ctrl ? Step::WordLeft : Step::Left, m.shift); break;
        case App::kRight: e.text.move(m.ctrl ? Step::WordRight : Step::Right, m.shift); break;
        case App::kUp:
        case App::kDown:
            if (alt) e.text.moveLines(k == App::kUp ? -1 : 1);
            else if (m.ctrl) {
                e.top = std::clamp(e.top + (k == App::kUp ? -1.0f : 1.0f), 0.0f, static_cast<float>(e.text.count() - 1));
                e.dirty = true;
                return true;
            } else e.text.move(k == App::kUp ? Step::Up : Step::Down, m.shift);
            break;
        case kCodePageUp:
        case kCodePageDown:
            e.top = std::clamp(e.top + static_cast<float>(k == kCodePageUp ? 1 - g.rows : g.rows - 1), 0.0f, static_cast<float>(std::max(0, e.text.count() - g.rows)));
            e.text.move(k == kCodePageUp ? Step::Up : Step::Down, m.shift, std::max(1, g.rows - 1));
            break;
        case kCodeHome: e.text.move(m.ctrl ? Step::Start : Step::Home, m.shift); break;
        case kCodeEnd: e.text.move(m.ctrl ? Step::Finish : Step::End, m.shift); break;
        case App::kEnter: e.text.enter(); break;
        case App::kTab: e.text.tab(m.shift); break;
        case App::kBackspace: e.text.backspace(m.ctrl); break;
        case App::kDelete:
            if (m.shift && !e.text.selected()) e.text.deleteLines();
            else e.text.erase(m.ctrl);
            break;
        case kCodeSlash:
            if (!m.ctrl) return false;
            e.text.comment();
            break;
        case App::kSpace:
            if (!m.ctrl) return false;
            complete(e, true);
            return true;
        case 'A': case 'C': case 'X': case 'V': case 'Z': case 'Y': case 'D': case 'L': case 'K':
            if (!m.ctrl) return false;
            if (k == 'A') return e.text.selectAll(), e.dirty = true, true;
            if (k == 'Z' && !m.shift) e.text.undo();
            if (k == 'Y' || (k == 'Z' && m.shift)) e.text.redo();
            if (k == 'D') e.text.duplicate();
            if (k == 'K') e.text.comment();
            if (k == 'L') e.text.selectLine(e.text.caret.line);
            if (k == 'C' || k == 'X') {
                const bool line = !e.text.selected();   // nothing selected: the line
                if (line) e.text.selectLine(e.text.caret.line);
                (void)host.copyText(e.text.selection());
                if (k == 'X') e.text.insert("");
                else if (line) e.text.go(e.text.anchor, false);
            }
            if (k == 'V') {
                const std::string s = host.modelText(Host::ModelFrom::Clipboard, "");
                if (!s.empty()) e.text.insert(s);
            }
            break;
        default: return false;
    }
    touched(e, revision);
    if (k == App::kBackspace && e.list) complete(e, false);
    else e.list = false;
    return true;
}

void CodeDesk::character(App& a, unsigned c) {
    CodeEditor& e = a.ui.code;
    if (c < 32 || c == 127) return;   // keys have done it
    static unsigned high = 0;         // the first half of a character beyond the first 65536
    if (c >= 0xD800 && c < 0xDC00) {
        high = c;
        return;
    }
    if (c >= 0xDC00 && c < 0xE000) c = high == 0 ? '?' : 0x10000 + ((high - 0xD800) << 10) + (c - 0xDC00);
    high = 0;
    std::string s;
    if (c < 0x80) s = static_cast<char>(c);
    else if (c < 0x800) s = { static_cast<char>(0xC0 | (c >> 6)), static_cast<char>(0x80 | (c & 63)) };
    else if (c < 0x10000) s = { static_cast<char>(0xE0 | (c >> 12)), static_cast<char>(0x80 | ((c >> 6) & 63)), static_cast<char>(0x80 | (c & 63)) };
    else s = { static_cast<char>(0xF0 | (c >> 18)), static_cast<char>(0x80 | ((c >> 12) & 63)), static_cast<char>(0x80 | ((c >> 6) & 63)), static_cast<char>(0x80 | (c & 63)) };
    e.still = 0;
    if (e.find == 1 || e.find == 2) {
        (e.find == 1 ? e.what : e.with) += s;
        e.dirty = true;
        return;
    }
    const int revision = e.text.revision();
    e.text.type(s);
    touched(e, revision);
    if (s.size() == 1 && (isWord(s[0]) || s[0] == '.')) complete(e, false);
    else e.list = false;
}

}  // namespace ohm
