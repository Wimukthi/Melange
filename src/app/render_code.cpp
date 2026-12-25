// src/app/render_code.cpp - the picture of the program editor (code_editor.h): the coloured text with its line numbers
// and marks, the row of the search, the list of completions and the words beside the mouse.  The panels at the side and
// below are in render_code_side.cpp.
#include "help_text.h"
#include "render_code.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace ohm {

D2D1_ROUNDED_RECT codeRound(const Rc& r, float k) { return D2D1::RoundedRect(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), k, k); }

void codeFill(ID2D1RenderTarget& rt, StyleCache& sc, const Rc& r, uint32_t ink) { rt.FillRectangle(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), sc.brush(rt, ink)); }

uint32_t codeInk(CodeKind k) {
    const auto ink = [](int trace) { return theme::mix(theme::kTraces[trace], theme::kText, 0.12); };
    switch (k) {
        case CodeKind::Word: return ink(5);
        case CodeKind::Type: return ink(1);
        case CodeKind::Number: return ink(4);
        case CodeKind::Text: return ink(2);
        case CodeKind::Comment: return theme::kDim;
        case CodeKind::Directive: return ink(3);
        case CodeKind::Function: return ink(0);
        case CodeKind::Known: return theme::mix(theme::kAccent, theme::kText, 0.12);
        case CodeKind::Register: return ink(7);
        case CodeKind::Own: return theme::bright();
        case CodeKind::Plain: break;
    }
    return theme::kText;
}

void codePlate(ID2D1RenderTarget& rt, StyleCache& sc, const Rc& r) {
    for (int k = 3; k >= 1; --k) {   // its shadow
        const float o = static_cast<float>(k) * 2;
        rt.FillRoundedRectangle(codeRound({ r.x0 - o / 2, r.y0, r.x1 + o / 2, r.y1 + o }, 7), sc.brush(rt, 0x28000000u));
    }
    rt.FillRoundedRectangle(codeRound(r, 6), sc.brush(rt, theme::mix(theme::kPanel, theme::kText, 0.08)));
    rt.DrawRoundedRectangle(codeRound({ r.x0 + 0.5f, r.y0 + 0.5f, r.x1 - 0.5f, r.y1 - 0.5f }, 6), sc.brush(rt, theme::mix(theme::kLine, theme::kText, 0.35)), 1);
}

namespace {

std::string low(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

/// The wavy line under a mistake.
void squiggle(ID2D1RenderTarget& rt, StyleCache& sc, float x0, float x1, float y, uint32_t ink) {
    ID2D1SolidColorBrush* b = sc.brush(rt, ink);
    for (float x = x0; x < x1; x += 4) {
        rt.DrawLine({ x, y + 1.5f }, { x + 2, y - 0.5f }, b, 1.2f);
        rt.DrawLine({ x + 2, y - 0.5f }, { x + 4, y + 1.5f }, b, 1.2f);
    }
}

void drawLines(ID2D1RenderTarget& rt, StyleCache& sc, const CodeEditor& e, const CodeGeom& g) {
    const float wide1 = e.wide(), high = e.high(), size = e.size;
    const int first = std::max(0, static_cast<int>(e.top)), last = std::min(e.text.count() - 1, static_cast<int>(e.top) + g.rows + 1);
    const CodePos a = e.text.from(), b = e.text.to();
    const uint32_t paper = boxColour(), chosen = theme::mix(paper, theme::kAccent, 0.35), same = theme::mix(paper, theme::kWarning, 0.25);
    const auto xOf = [&](int line, int col) { return g.text.x0 - e.left + static_cast<float>(codeColumns(e.text.line(line), col)) * wide1; };
    const auto yOf = [&](int line) { return g.text.y0 + (static_cast<float>(line) - e.top) * high; };
    const std::string mark = e.find != 0 && !e.what.empty() ? low(e.what) : "";
    rt.PushAxisAlignedClip(D2D1::RectF(g.text.x0 - 4, g.text.y0 - 4, g.text.x1, g.text.y1), D2D1_ANTIALIAS_MODE_ALIASED);
    if (!e.text.selected()) codeFill(rt, sc, { g.text.x0 - 4, yOf(e.text.caret.line), g.text.x1, yOf(e.text.caret.line) + high }, theme::mix(paper, theme::kText, 0.06));
    bool comment = codeInComment(e.text, first);
    for (int k = first; k <= last; ++k) {
        const std::string& l = e.text.line(k);
        const float y = yOf(k);
        if (e.text.selected() && k >= a.line && k <= b.line) {
            const float x0 = k == a.line ? xOf(k, a.col) : xOf(k, 0), x1 = k == b.line ? xOf(k, b.col) : xOf(k, static_cast<int>(l.size())) + wide1 / 2;
            codeFill(rt, sc, { x0, y, x1, y + high }, chosen);
        }
        if (!mark.empty()) {
            const std::string in = low(l);
            for (size_t at = in.find(mark); at != std::string::npos; at = in.find(mark, at + mark.size())) {
                const Rc r{ xOf(k, static_cast<int>(at)), y + 1, xOf(k, static_cast<int>(at + mark.size())), y + high - 1 };
                if (!(e.text.selected() && a == CodePos{ k, static_cast<int>(at) })) rt.FillRoundedRectangle(codeRound(r, 3), sc.brush(rt, same));
            }
        }
        float ignored = 0, th = 0;
        textSize(sc, L"X", size, kFixedWidth, ignored, th);
        for (const CodeRun& r : e.book->colours(l, comment)) {
            const std::string t = l.substr(static_cast<size_t>(r.from), static_cast<size_t>(r.to - r.from));
            if (t.find_first_not_of(' ') == std::string::npos) continue;
            const float x = xOf(k, r.from);
            if (x < g.text.x1) drawText(rt, sc, wide(t), x, y + (high - th) / 2, codeInk(r.kind), size, 1e6f, kFixedWidth);
        }
    }
    for (const sim::CProblem& p : e.problems) {
        if (p.line - 1 < first || p.line - 1 > last) continue;
        const std::string& l = e.text.line(p.line - 1);
        const int from = std::clamp(p.column - 1, 0, static_cast<int>(l.size()));
        int to = from;
        while (to < static_cast<int>(l.size()) && (std::isalnum(static_cast<unsigned char>(l[static_cast<size_t>(to)])) != 0 || l[static_cast<size_t>(to)] == '_')) ++to;
        squiggle(rt, sc, xOf(p.line - 1, from), xOf(p.line - 1, std::max(to, std::min(from + 1, static_cast<int>(l.size())))) + (to == from ? wide1 : 0), yOf(p.line - 1) + high - 3, p.warning ? theme::kWarning : theme::kError);
    }
    for (const CodePos at : { e.text.caret, e.text.caret.col > 0 ? CodePos{ e.text.caret.line, e.text.caret.col - 1 } : e.text.caret }) {   // the bracket and its partner
        CodePos other;
        if (e.text.selected() || !e.text.partner(at, other)) continue;
        for (const CodePos p : { at, other }) {
            const Rc r{ xOf(p.line, p.col) - 0.5f, yOf(p.line) + 1.5f, xOf(p.line, p.col) + wide1 + 0.5f, yOf(p.line) + high - 1.5f };
            rt.DrawRoundedRectangle(codeRound(r, 2), sc.brush(rt, theme::kAccent), 1);
        }
        break;
    }
    if (e.blink < 0.53 && e.find != 1 && e.find != 2) {
        const float x = xOf(e.text.caret.line, e.text.caret.col), y = yOf(e.text.caret.line);
        codeFill(rt, sc, { x - 0.75f, y + 1, x + 0.95f, y + high - 1 }, theme::bright());
    }
    rt.PopAxisAlignedClip();

    // The line numbers with the marks, and the scroll bar with the marks of the whole text.
    rt.PushAxisAlignedClip(D2D1::RectF(g.gutter.x0, g.gutter.y0, g.gutter.x1, g.gutter.y1), D2D1_ANTIALIAS_MODE_ALIASED);
    codeFill(rt, sc, g.gutter, theme::mix(paper, theme::kPanel, 0.6));
    for (int k = first; k <= last; ++k) {
        const std::wstring n = std::to_wstring(k + 1);
        float w = 0, h = 0;
        textSize(sc, n, size - 1, kFixedWidth, w, h);
        drawText(rt, sc, n, g.gutter.x1 - 8 - w, yOf(k) + (high - h) / 2, k == e.text.caret.line ? theme::kText : theme::kDim, size - 1, w + 4, kFixedWidth);
    }
    const float all = static_cast<float>(std::max(0, e.text.count() - std::max(1, g.rows - 2)) + g.rows), room = g.scroll.h();
    for (const sim::CProblem& p : e.problems)
        if (p.line - 1 >= first && p.line - 1 <= last)
            rt.FillEllipse(D2D1::Ellipse({ g.gutter.x0 + 9, yOf(p.line - 1) + high / 2 }, 4, 4), sc.brush(rt, p.warning ? theme::kWarning : theme::kError));
    rt.PopAxisAlignedClip();
    codeFill(rt, sc, g.scroll, theme::mix(paper, theme::kPanel, 0.6));
    if (e.text.count() > g.rows - 2) {
        const Rc h{ g.scroll.x0 + 2, g.scroll.y0 + e.top / all * room, g.scroll.x1 - 2, g.scroll.y0 + (e.top + static_cast<float>(g.rows)) / all * room };
        rt.FillRoundedRectangle(codeRound(h, 4), sc.brush(rt, theme::mix(theme::kPanel, theme::kText, e.drag == 2 || g.scroll.has(e.mouseX, e.mouseY) ? 0.45 : 0.28)));
    }
    for (const sim::CProblem& p : e.problems) {
        const float y = g.scroll.y0 + static_cast<float>(p.line - 1) / all * room;
        codeFill(rt, sc, { g.scroll.x0 + 1, y, g.scroll.x1 - 1, y + 3 }, p.warning ? theme::kWarning : theme::kError);
    }
}

void drawList(ID2D1RenderTarget& rt, StyleCache& sc, const CodeEditor& e, const CodeGeom& g) {
    codePlate(rt, sc, g.list);
    for (int k = 0; k < g.listRows; ++k) {
        const int n = e.listTop + k;
        if (n >= static_cast<int>(e.found.size())) break;
        const CodeHint& h = e.found[static_cast<size_t>(n)];
        const Rc r{ g.list.x0 + 2, g.list.y0 + 1 + 22 * static_cast<float>(k), g.list.x1 - 2, g.list.y0 + 23 + 22 * static_cast<float>(k) };
        if (n == e.hot || r.has(e.mouseX, e.mouseY)) rt.FillRoundedRectangle(codeRound(r, 4), sc.brush(rt, theme::mix(theme::kPanel, theme::kAccent, n == e.hot ? 0.4 : 0.18)));
        rt.FillEllipse(D2D1::Ellipse({ r.x0 + 11, r.y0 + 11 }, 3.5f, 3.5f), sc.brush(rt, codeInk(h.kind)));
        drawText(rt, sc, wide(h.shape.empty() ? h.name : h.shape), r.x0 + 22, r.y0 + 3, codeInk(h.kind), 13, r.w() - 30, kFixedWidth);
    }
    const Rc foot{ g.list.x0 + 10, g.list.y1 - 30, g.list.x1 - 10, g.list.y1 - 4 };
    codeFill(rt, sc, { g.list.x0 + 1, foot.y0 - 1, g.list.x1 - 1, foot.y0 }, theme::kLine);
    if (e.hot < static_cast<int>(e.found.size())) {
        const std::string& about = e.found[static_cast<size_t>(e.hot)].about;
        const std::vector<std::string> lines = wrapLines(about, 74);
        for (size_t k = 0; k < std::min<size_t>(lines.size(), 2); ++k)
            drawText(rt, sc, wide(lines[k]), foot.x0, foot.y0 + (lines.size() == 1 ? 7.0f : 13 * static_cast<float>(k)), theme::kText, lines.size() == 1 ? 12.0f : 10.5f, foot.w());
    }
}

void drawHint(ID2D1RenderTarget& rt, StyleCache& sc, const CodeEditor& e, const CodeGeom& g) {
    float x = 0, y = 0;
    const CodeHint h = codeTip(e, g, x, y);
    if (h.name.empty() && h.shape.empty()) return;
    const bool plain = h.shape.empty() && h.about.empty();
    const std::vector<std::string> lines = wrapLines(plain ? h.name : h.about, 64);
    const std::string head = plain ? "" : h.shape.empty() ? h.name : h.shape;
    float w = 0, tw = 0, th = 0;
    for (const std::string& l : lines) textSize(sc, wide(l), 12, DWRITE_FONT_WEIGHT_NORMAL, tw, th), w = std::max(w, tw);
    if (!head.empty()) textSize(sc, wide(head), 13, kFixedWidth, tw, th), w = std::max(w, tw);
    const float high = 16 * static_cast<float>(lines.size()) + (head.empty() ? 0.0f : 19.0f) + 11;
    Rc r{ x, y, x + w + 20, y + high };
    if (h.name.empty()) r.y0 -= high - 45, r.y1 = r.y0 + high;   // above the line that is typed
    const float dx = std::min(0.0f, e.w - 4 - r.x1), dy = r.y1 > e.h - 4 ? -(r.h() + e.high() + 6) : 0.0f;
    r = { std::max(4.0f, r.x0 + dx), r.y0 + dy, std::max(4.0f, r.x0 + dx) + r.w(), r.y1 + dy };
    codePlate(rt, sc, r);
    float ty = r.y0 + 5;
    if (!head.empty()) {
        const bool wrong = h.kind == CodeKind::Word && (h.name == "Error" || h.name == "Hint");
        int from = 0, to = 0;   // the value that is typed now, underlined
        if (h.name.empty() && !h.put.empty()) {
            from = std::atoi(h.put.c_str());
            to = std::atoi(h.put.c_str() + h.put.find(' '));
        }
        drawText(rt, sc, wide(head), r.x0 + 10, ty, wrong ? (h.name == "Error" ? theme::kError : theme::kWarning) : codeInk(h.kind), 13, w + 6, kFixedWidth);
        const float one = 13 * 1126.0f / 2048.0f;
        if (to > from) codeFill(rt, sc, { r.x0 + 10 + static_cast<float>(from) * one, ty + 16, r.x0 + 10 + static_cast<float>(to) * one, ty + 17.6f }, theme::kAccent);
        ty += 19;
    }
    for (const std::string& l : lines) drawText(rt, sc, wide(l), r.x0 + 10, ty, theme::kText, 12, w + 6), ty += 16;
}

}  // namespace

void drawCode(ID2D1RenderTarget& rt, StyleCache& sc, const CodeEditor& e) {
    rt.SetTransform(D2D1::Matrix3x2F::Identity());
    rt.Clear(colorF(boxColour()));
    if (e.book == nullptr) return;
    const CodeGeom g = codeGeom(e);
    drawLines(rt, sc, e, g);
    drawCodeSide(rt, sc, e, g);
    if (g.listRows > 0) drawList(rt, sc, e, g);
    drawHint(rt, sc, e, g);
}

}  // namespace ohm
