// src/app/code_mouse.cpp - code_editor.h: the mouse in the program editor, the lists at its side and what it tells
// about the word under the mouse or around the caret.
#include "app_internal.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace ohm {

namespace {

const CodeButton* buttonAt(const CodeGeom& g, float x, float y) {
    for (const CodeButton& b : g.buttons)
        if (b.r.has(x, y)) return &b;
    return nullptr;
}

int maxTop(const CodeEditor& e, const CodeGeom& g) { return std::max(0, e.text.count() - std::max(1, g.rows - 2)); }

void scrollTo(CodeEditor& e, const CodeGeom& g, float y) {   // the middle of the bar's handle to the mouse
    const float all = static_cast<float>(maxTop(e, g) + g.rows);
    e.top = std::clamp((y - g.scroll.y0) / g.scroll.h() * all - static_cast<float>(g.rows) / 2, 0.0f, static_cast<float>(maxTop(e, g)));
    e.dirty = true;
}

std::string volts(double v) {
    char s[32];
    std::snprintf(s, sizeof s, "%.2f V", std::fabs(v) < 0.005 ? 0.0 : v);
    return s;
}

}  // namespace

std::vector<CodeRow> codeSideRows(const CodeEditor& e) {
    std::vector<CodeRow> out;
    if (e.chip == nullptr) return out;
    if (e.side == 0) {
        for (size_t k = 0; k < e.chip->pins.size(); ++k) {
            const sim::CChip::Pin& p = e.chip->pins[k];
            CodeRow r;
            r.name = p.name;
            const std::string name = p.number < 0 ? "" : codePinName(*e.chip, static_cast<int>(k));
            if (name != p.name) r.name += "   " + name;
            if (k < e.volts.size() && !std::isnan(e.volts[k])) r.note = volts(e.volts[k]);
            std::string can = p.reset ? "Resets the chip while it is " + std::string(p.resetHigh ? "high" : "low") : p.inputOnly ? "An input only" : p.openDrain ? "Pulls low, but does not drive high: it needs a pull-up resistor" : "Input or output";
            if (p.pwm) can += ", PWM with analogWrite()";
            if (p.adc >= 0) can += ", analog input " + std::to_string(p.adc) + " with analogRead()";
            if (static_cast<int>(k) == e.chip->tx) can += ", sends for Serial (TX)";
            if (static_cast<int>(k) == e.chip->rx) can += ", receives for Serial (RX)";
            r.about = can + (name.empty() ? "." : ". A program calls it " + name + (name == std::to_string(p.number) ? "" : " or " + std::to_string(p.number)) + "; a click writes that.");
            r.key = name.empty() ? "" : "put:" + name;
            out.push_back(std::move(r));
        }
    } else if (e.side == 1) {
        for (const CodeHint& h : e.book->all())
            if (h.kind == CodeKind::Function) out.push_back({ h.shape.empty() ? h.name + "()" : h.shape, "", h.about + ".", "put:" + h.name });
    } else {
        return e.programs;
    }
    return out;
}

bool CodeDesk::overText(const App& a) {
    const CodeEditor& e = a.ui.code;
    const CodeGeom g = codeGeom(e);
    return g.text.has(e.mouseX, e.mouseY) && !(e.list && g.list.has(e.mouseX, e.mouseY));
}

void CodeDesk::down(App& a, MouseButton b, float x, float y, Mods m, bool twice) {
    CodeEditor& e = a.ui.code;
    const CodeGeom g = codeGeom(e);
    e.mouseX = x, e.mouseY = y, e.still = 0, e.dirty = true;
    if (b == MouseButton::Middle) return;
    if (e.list && g.list.has(x, y)) {
        const int k = e.listTop + static_cast<int>((y - g.list.y0 - 1) / 22);
        if (y < g.list.y0 + 1 + 22 * static_cast<float>(g.listRows) && k < static_cast<int>(e.found.size())) take(e, e.found[static_cast<size_t>(k)]), e.quiet = 0;
        return;
    }
    e.list = false;
    if (const CodeButton* t = buttonAt(g, x, y); t != nullptr) {
        if (t->enabled) act(a, std::string(t->key));
        return;
    }
    if (g.sideList.has(x, y)) {
        const std::vector<CodeRow> rows = codeSideRows(e);
        const size_t k = static_cast<size_t>(e.sideTop + static_cast<int>((y - g.sideList.y0) / 24));
        if (k < rows.size() && !rows[k].key.empty()) act(a, rows[k].key);
        if (e.find != 0) e.find = 3;
        return;
    }
    if (g.bottomList.has(x, y)) {
        const size_t k = static_cast<size_t>(e.bottomTop + static_cast<int>((y - g.bottomList.y0) / 19));
        if (e.bottom == 0 && k < e.problems.size()) {
            e.text.go({ e.problems[k].line - 1, e.problems[k].column - 1 }, false);
            show(e);
        }
        return;
    }
    if (g.scroll.has(x, y)) {
        e.drag = 2;
        return scrollTo(e, g, y);
    }
    if (e.find != 0) e.find = 3;   // the program is typed into again
    if (y < g.text.y0 - 4 || y >= g.text.y1) return;
    const CodePos p = codeAt(e, g, x, y);
    e.blink = 0;
    if (x < g.gutter.x1) return e.text.selectLine(p.line);
    if (b == MouseButton::Right && e.text.selected()) return;
    if (twice) return e.text.selectWord(p);
    e.text.go(p, m.shift);
    if (b == MouseButton::Left) e.drag = 1;
}

void CodeDesk::move(App& a, float x, float y) {
    CodeEditor& e = a.ui.code;
    if (e.mouseX == x && e.mouseY == y) return;
    const CodeGeom g = codeGeom(e);
    const CodeButton* was = buttonAt(g, e.mouseX, e.mouseY);
    const CodeButton* now = buttonAt(g, x, y);
    const bool tip = e.still >= 0.45;
    e.mouseX = x, e.mouseY = y, e.still = 0;
    const int hot = g.sideList.has(x, y) ? e.sideTop + static_cast<int>((y - g.sideList.y0) / 24) : -1;
    if (was != now || tip || hot != e.sideHot || g.bottom.has(x, y) || (e.list && g.list.has(x, y))) e.dirty = true;
    if (hot >= 0) e.sideHot = hot;
    if (e.drag == 2) scrollTo(e, g, y);
    if (e.drag == 1) {
        e.text.go(codeAt(e, g, x, y), true);
        show(e);
    }
}

void CodeDesk::up(App& a) { a.ui.code.drag = 0; }

void CodeDesk::wheel(App& a, float x, float y, double notches, Mods m) {
    CodeEditor& e = a.ui.code;
    const CodeGeom g = codeGeom(e);
    e.dirty = true;
    e.still = 0;
    const int by = static_cast<int>(std::lround(-notches * 3));
    if (m.ctrl) {
        e.size = std::clamp(e.size + (notches > 0 ? 1.0f : -1.0f), 9.0f, 32.0f);
    } else if (e.list && g.list.has(x, y)) {
        e.listTop = std::clamp(e.listTop + by, 0, std::max(0, static_cast<int>(e.found.size()) - g.listRows));
    } else if (g.side.has(x, y)) {
        e.sideTop = std::clamp(e.sideTop + by, 0, std::max(0, static_cast<int>(codeSideRows(e).size()) - g.sideRows));
    } else if (g.bottom.has(x, y)) {
        const int all = e.bottom == 0 ? static_cast<int>(e.problems.size()) : static_cast<int>(codeSerialLines(e).size()), most = std::max(0, all - g.bottomRows);
        if (e.bottom == 1 && e.stay) e.bottomTop = most;
        e.bottomTop = std::clamp(e.bottomTop + by, 0, most);
        e.stay = e.bottomTop == most;
    } else if (m.shift) {
        e.left = std::max(0.0f, e.left + static_cast<float>(by) * 2 * e.wide());
    } else {
        e.top = std::clamp(e.top + static_cast<float>(-notches * 3), 0.0f, static_cast<float>(maxTop(e, g)));
    }
}

CodeHint codeTip(const CodeEditor& e, const CodeGeom& g, float& x, float& y) {
    CodeHint none;
    if (e.book == nullptr) return none;
    x = e.mouseX + 12, y = e.mouseY + 20;
    if (e.still >= 0.45 && e.drag == 0) {
        if (const CodeButton* b = buttonAt(g, e.mouseX, e.mouseY); b != nullptr) return { b->tip, "", "", "", CodeKind::Plain };
        if (g.text.has(e.mouseX, e.mouseY) && !(e.list && g.list.has(e.mouseX, e.mouseY))) {
            const CodePos p = codeAt(e, g, e.mouseX, e.mouseY);
            CodePos start;
            std::string w = e.text.wordAt(p, &start);
            float wx = 0, wy = 0;
            codeXY(e, g, start, wx, wy);
            const bool on = e.mouseX >= wx - 2 && e.mouseX <= wx + static_cast<float>(w.size() + 1) * e.wide() && e.mouseY < wy + e.high();
            x = wx, y = wy + e.high() + 2;
            if (on)
                for (const sim::CProblem& q : e.problems)
                    if (q.line == p.line + 1 && q.column >= start.col && q.column <= start.col + static_cast<int>(w.size()) + 2) return { q.warning ? "Hint" : "Error", "", q.text, "", CodeKind::Word };
            const std::string& l = e.text.line(p.line);
            if (start.col >= 7 && l.compare(static_cast<size_t>(start.col) - 7, 7, "Serial.") == 0) w = "Serial." + w;
            if (static_cast<size_t>(start.col) + w.size() + 2 < l.size() && l.compare(static_cast<size_t>(start.col) + w.size(), 2, "->") == 0) {   // GPIOA->ODR
                CodePos to;
                w += "->" + e.text.wordAt({ p.line, start.col + static_cast<int>(w.size()) + 2 }, &to);
            } else if (start.col >= 2 && l.compare(static_cast<size_t>(start.col) - 2, 2, "->") == 0) {
                w = e.text.wordAt({ p.line, start.col - 2 }) + "->" + w;
            }
            if (const CodeHint* h = on && !w.empty() ? e.book->find(w) : nullptr; h != nullptr) return *h;
        }
    }
    if (e.list || e.text.selected() || e.find == 1 || e.find == 2) return none;
    int value = 0;   // the call around the caret
    const std::string f = codeCallAt(e.text, e.text.caret, value);
    const CodeHint* h = f.empty() ? nullptr : e.book->find(f);
    if (h == nullptr || h->shape.empty()) return none;
    CodeHint call = *h;
    size_t from = call.shape.find('(') + 1;   // the value the caret is at in [ ]
    for (int k = 0; k < value && from != std::string::npos; ++k) {
        const size_t comma = call.shape.find(", ", from);
        if (comma == std::string::npos) break;
        from = comma + 2;
    }
    const size_t to = std::min(call.shape.find(',', from), call.shape.rfind(')'));
    if (to > from) call.put = std::to_string(from) + " " + std::to_string(to);
    else call.put.clear();
    codeXY(e, g, e.text.caret, x, y);
    y -= 48;
    if (y < g.text.y0) y += 48 + e.high() + 4;
    call.name.clear();
    return call;
}

}  // namespace ohm
