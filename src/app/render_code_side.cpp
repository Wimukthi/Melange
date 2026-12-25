// src/app/render_code_side.cpp - around the text of the program editor (code_editor.h): its buttons, the row of the
// search, the chip's pins, the functions and the programs at the side, the problems and the serial text below.
#include "help_text.h"
#include "render_code.h"

#include <algorithm>
#include <cstdio>

namespace ohm {

namespace {

void centred(ID2D1RenderTarget& rt, StyleCache& sc, const std::string& t, const Rc& r, uint32_t ink, float size = 12, DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL) {
    float w = 0, h = 0;
    textSize(sc, wide(t), size, weight, w, h);
    drawText(rt, sc, wide(t), r.x0 + std::max(3.0f, (r.w() - w) / 2), r.y0 + (r.h() - h) / 2, ink, size, r.w() - 4, weight);
}

void drawKey(ID2D1RenderTarget& rt, StyleCache& sc, const CodeEditor& e, const CodeButton& b) {
    const bool hover = b.enabled && b.r.has(e.mouseX, e.mouseY);
    if (b.key == "what" || b.key == "with") {
        const std::string& text = b.key == "what" ? e.what : e.with;
        rt.FillRoundedRectangle(codeRound(b.r, 4), sc.brush(rt, boxColour()));
        const Rc in{ b.r.x0 + 0.5f, b.r.y0 + 0.5f, b.r.x1 - 0.5f, b.r.y1 - 0.5f };
        rt.DrawRoundedRectangle(codeRound(in, 4), sc.brush(rt, b.on ? theme::kAccent : theme::mix(theme::kPanel, theme::kText, 0.35)), b.on ? 2.0f : 1.0f);
        float w = 0, h = 0;
        textSize(sc, wide(text.empty() ? "X" : text), 13, kFixedWidth, w, h);
        drawText(rt, sc, wide(text.empty() ? (b.key == "what" ? "Find" : "Replace with") : text), b.r.x0 + 8, b.r.y0 + (b.r.h() - h) / 2, text.empty() ? theme::kDim : theme::kText, 13, b.r.w() - 14, kFixedWidth);
        const float x = std::min(b.r.x0 + 8 + (text.empty() ? 0.0f : w), b.r.x1 - 6);
        if (b.on && e.blink < 0.53) codeFill(rt, sc, { x, b.r.y0 + 6, x + 1.6f, b.r.y1 - 6 }, theme::bright());
        return;
    }
    const bool tab = b.key.rfind("side", 0) == 0 || b.key.rfind("bottom", 0) == 0;
    if (tab) {
        codeFill(rt, sc, b.r, theme::mix(theme::kPanel, theme::kText, b.on ? 0.1 : hover ? 0.06 : 0));
        if (b.on) codeFill(rt, sc, { b.r.x0, b.r.y1 - 2, b.r.x1, b.r.y1 }, theme::kAccent);
        const bool bad = b.key == "bottom0" && !e.problems.empty();
        centred(rt, sc, b.label, b.r, bad ? (e.problems[0].warning ? theme::kWarning : theme::kError) : b.on ? theme::kText : theme::kDim, 12, b.on ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL);
        return;
    }
    const bool strong = b.key == "upload" && b.on;   // there is something to upload
    rt.FillRoundedRectangle(codeRound(b.r, 5), sc.brush(rt, strong ? theme::mix(theme::kPanel, theme::kAccent, hover ? 0.75 : 0.55) : theme::mix(theme::kPanel, theme::kText, !b.enabled ? 0.04 : hover ? 0.2 : b.on ? 0.16 : 0.1)));
    if (b.key == "upload") {   // an arrow into the chip
        ID2D1SolidColorBrush* ink = sc.brush(rt, strong ? theme::bright() : theme::kText);
        const float x = b.r.x0 + 17, y = b.r.y0 + 14;
        rt.DrawLine({ x, y - 7 }, { x, y + 2 }, ink, 1.8f);
        rt.DrawLine({ x - 4, y - 2 }, { x, y + 2 }, ink, 1.8f);
        rt.DrawLine({ x + 4, y - 2 }, { x, y + 2 }, ink, 1.8f);
        rt.DrawLine({ x - 7, y + 6 }, { x + 7, y + 6 }, ink, 1.8f);
        return centred(rt, sc, b.label, { b.r.x0 + 26, b.r.y0, b.r.x1, b.r.y1 }, strong ? theme::bright() : theme::kText, 13, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    }
    centred(rt, sc, b.label, b.r, b.enabled ? theme::kText : theme::mix(theme::kPanel, theme::kText, 0.35));
}

void drawSide(ID2D1RenderTarget& rt, StyleCache& sc, const CodeEditor& e, const CodeGeom& g) {
    const std::vector<CodeRow> rows = codeSideRows(e);
    const bool code = e.side != 2;
    for (int k = 0; k < g.sideRows; ++k) {
        const size_t n = static_cast<size_t>(e.sideTop + k);
        if (n >= rows.size()) break;
        const CodeRow& row = rows[n];
        const Rc r{ g.sideList.x0, g.sideList.y0 + 24 * static_cast<float>(k), g.sideList.x1 - 8, g.sideList.y0 + 24 * static_cast<float>(k + 1) };
        if (r.has(e.mouseX, e.mouseY)) rt.FillRoundedRectangle(codeRound(r, 4), sc.brush(rt, theme::mix(theme::kPanel, theme::kAccent, 0.22)));
        float w = 0, h = 0;
        if (!row.note.empty()) {
            textSize(sc, wide(row.note), 12, DWRITE_FONT_WEIGHT_NORMAL, w, h);
            drawText(rt, sc, wide(row.note), r.x1 - 6 - w, r.y0 + 4, theme::kDim, 12, w + 4);
            w += 10;
        }
        drawText(rt, sc, wide(row.name), r.x0 + 8, r.y0 + 4, row.key.empty() ? theme::kDim : e.side == 1 ? codeInk(CodeKind::Function) : theme::kText, 12.5f, r.w() - 14 - w, code ? kFixedWidth : DWRITE_FONT_WEIGHT_NORMAL);
    }
    if (static_cast<int>(rows.size()) > g.sideRows) {   // how much more there is
        const float all = static_cast<float>(rows.size()), y = g.sideList.y0, h = g.sideList.h();
        rt.FillRoundedRectangle(codeRound({ g.sideList.x1 - 5, y + h * static_cast<float>(e.sideTop) / all, g.sideList.x1, y + h * std::min(1.0f, static_cast<float>(e.sideTop + g.sideRows) / all) }, 2.5f), sc.brush(rt, theme::mix(theme::kPanel, theme::kText, 0.3)));
    }
    codeFill(rt, sc, { g.sideAbout.x0 + 10, g.sideAbout.y0, g.sideAbout.x1 - 10, g.sideAbout.y0 + 1 }, theme::kLine);
    const bool on = e.sideHot >= 0 && static_cast<size_t>(e.sideHot) < rows.size();
    const std::string about = on ? rows[static_cast<size_t>(e.sideHot)].about : e.side == 0 ? "The pins of the " + e.chipName + ". Point at one to see what it can do; a click writes its name at the caret."
                              : e.side == 1 ? "What a program can call. Point at one to see what it does; a click writes it at the caret."
                                            : "Programs that work with this chip as they are. Point at one to see what it does; a click puts it into the editor.";
    const std::vector<std::string> lines = wrapLines(about, 46);
    for (size_t k = 0; k < std::min<size_t>(lines.size(), 6); ++k) drawText(rt, sc, wide(lines[k]), g.sideAbout.x0 + 12, g.sideAbout.y0 + 7 + 15.5f * static_cast<float>(k), theme::kText, 12, g.sideAbout.w() - 20);
}

void drawBottom(ID2D1RenderTarget& rt, StyleCache& sc, const CodeEditor& e, const CodeGeom& g) {
    const Rc& b = g.bottomList;
    rt.PushAxisAlignedClip(D2D1::RectF(b.x0, b.y0, b.x1, b.y1), D2D1_ANTIALIAS_MODE_ALIASED);
    const auto y = [&](int k) { return b.y0 + 19 * static_cast<float>(k); };
    if (e.bottom == 0) {
        if (e.problems.empty()) drawText(rt, sc, e.text.text().find_first_not_of(" \n") == std::string::npos ? L"There is no program yet. Programs, at the right, has some to begin with." : L"The program is right as C goes. Upload puts it into the chip.", b.x0 + 4, b.y0 + 4, theme::kDim, 12, b.w() - 8);
        for (int k = 0; k < g.bottomRows && e.bottomTop + k < static_cast<int>(e.problems.size()); ++k) {
            const sim::CProblem& p = e.problems[static_cast<size_t>(e.bottomTop + k)];
            const Rc r{ b.x0, y(k), b.x1, y(k + 1) };
            if (r.has(e.mouseX, e.mouseY)) rt.FillRoundedRectangle(codeRound(r, 4), sc.brush(rt, theme::mix(theme::kPanel, theme::kAccent, 0.22)));
            rt.FillEllipse(D2D1::Ellipse({ r.x0 + 10, r.y0 + 9.5f }, 4, 4), sc.brush(rt, p.warning ? theme::kWarning : theme::kError));
            drawText(rt, sc, L"Line " + std::to_wstring(p.line), r.x0 + 22, r.y0 + 1, theme::kDim, 12, 54);
            drawText(rt, sc, wide(p.text), r.x0 + 78, r.y0 + 1, theme::kText, 12.5f, r.w() - 84);
        }
    } else {
        const std::vector<std::string> lines = codeSerialLines(e);
        const int most = std::max(0, static_cast<int>(lines.size()) - g.bottomRows), top = e.stay ? most : std::min(e.bottomTop, most);
        if (lines.empty()) drawText(rt, sc, L"Nothing was sent yet. Serial.println(value) in the program writes a line here, and its bits appear at the TX pin.", b.x0 + 4, b.y0 + 4, theme::kDim, 12, b.w() - 8);
        for (int k = 0; k < g.bottomRows && top + k < static_cast<int>(lines.size()); ++k) {
            const std::string& l = lines[static_cast<size_t>(top + k)];
            const bool error = !e.status.error.empty() && top + k == static_cast<int>(lines.size()) - 1;
            drawText(rt, sc, wide(l), b.x0 + 4, y(k) + 1, error ? theme::kError : theme::kText, 12.5f, 1e6f, kFixedWidth);
        }
    }
    rt.PopAxisAlignedClip();
}

}  // namespace

void drawCodeSide(ID2D1RenderTarget& rt, StyleCache& sc, const CodeEditor& e, const CodeGeom& g) {
    codeFill(rt, sc, g.bar, theme::kPanel);
    codeFill(rt, sc, g.side, theme::kPanel);
    codeFill(rt, sc, g.bottom, theme::kPanel);
    codeFill(rt, sc, { 0, g.bar.y1 - 1, e.w, g.bar.y1 }, theme::kLine);
    codeFill(rt, sc, { g.side.x0 - 1, g.side.y0, g.side.x0, g.side.y1 }, theme::kLine);
    codeFill(rt, sc, { 0, g.bottom.y0 - 1, g.bottom.x1, g.bottom.y0 }, theme::kLine);
    if (e.find != 0) {
        codeFill(rt, sc, g.find, theme::mix(theme::kPanel, theme::kText, 0.05));
        codeFill(rt, sc, { 0, g.find.y1 - 1, g.find.x1, g.find.y1 }, theme::kLine);
    }
    float right = 0;
    for (const CodeButton& b : g.buttons) {
        drawKey(rt, sc, e, b);
        if (b.r.y0 < g.bar.y1 - 10) right = std::max(right, b.r.x1);
    }
    const std::wstring name = wide(e.id + "   " + e.chipName);
    float w = 0, h = 0;
    textSize(sc, name, 13, DWRITE_FONT_WEIGHT_SEMI_BOLD, w, h);
    if (e.w - right > 120) drawText(rt, sc, name, std::max(right + 14, e.w - w - 14), (g.bar.h() - h) / 2, theme::kText, 13, e.w - right - 26, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    if (g.side.w() > 0) drawSide(rt, sc, e, g);
    drawBottom(rt, sc, e, g);

    // The status bar: what was done last or how things are, the caret, the memory.
    codeFill(rt, sc, g.status, theme::mix(theme::kPanel, theme::kText, 0.05));
    codeFill(rt, sc, { 0, g.status.y0, e.w, g.status.y0 + 1 }, theme::kLine);
    std::string state = e.says;
    uint32_t ink = e.wrong ? theme::kError : theme::kText;
    if (state.empty()) {
        ink = theme::kDim;
        if (e.changed()) state = "Changed: Upload (Ctrl+U) puts it into the chip", ink = theme::kWarning;
        else if (!e.circuit.empty()) state = "The circuit does not run: " + e.circuit, ink = theme::kError;
        else if (!e.status.error.empty()) state = "The program stopped: " + e.status.error, ink = theme::kError;
        else if (e.status.held) state = "The chip waits: it has no supply, or its reset pin holds it";
        else if (e.status.program) state = "The chip runs this program";
        else state = "This is the chip's program";
    }
    char info[160];
    if (e.chip != nullptr && e.chip->ram > 0) std::snprintf(info, sizeof info, "Line %d, column %d     Memory %ld of %ld bytes     %g MHz", e.text.caret.line + 1, codeColumns(e.text.line(e.text.caret.line), e.text.caret.col) + 1, e.ram, static_cast<long>(e.chip->ram), e.chip->clock / 1e6);
    else std::snprintf(info, sizeof info, "Line %d, column %d", e.text.caret.line + 1, codeColumns(e.text.line(e.text.caret.line), e.text.caret.col) + 1);
    float iw = 0;
    textSize(sc, wide(info), 12, DWRITE_FONT_WEIGHT_NORMAL, iw, h);
    drawText(rt, sc, wide(info), e.w - iw - 12, g.status.y0 + (g.status.h() - h) / 2, theme::kDim, 12, iw + 4);
    drawText(rt, sc, wide(state), 12, g.status.y0 + (g.status.h() - h) / 2, ink, 12, e.w - iw - 40);
}

}  // namespace ohm
