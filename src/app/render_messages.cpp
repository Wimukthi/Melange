// src/app/render_messages.cpp - the Messages tab: a title line with the counts, then one row a message, a coloured
// mark for its kind, its source and its text.
#include "render_internal.h"

#include <string>

namespace ohm {

namespace {
constexpr uint32_t kWarning = 0xFFFFC857u;
}

void drawMessagesPanel(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l) {
    int errors = 0, warnings = 0;
    const std::vector<LogEntry> rows = messageList(s);
    for (const LogEntry& m : rows) {
        errors += m.kind == LogEntry::Kind::Error;
        warnings += m.kind == LogEntry::Kind::Warning;
    }
    drawText(rt, sc, L"Messages", l.scope.x0 + 8, l.scope.y0 + 3, theme::kDim, theme::kFontSmall, 200);
    const Rc& r = l.plot;
    if (rows.empty()) {
        drawText(rt, sc, L"Nothing to report: the circuit, the runs, the files and the library are all fine.", r.x0 + 4, r.y0 + 4,
                 theme::kText, theme::kFont, r.w() - 8);
        return;
    }
    std::wstring head = std::to_wstring(errors) + (errors == 1 ? L" error, " : L" errors, ") + std::to_wstring(warnings) +
                        (warnings == 1 ? L" warning" : L" warnings");
    if (s.logScroll > 0) head += L"   (scrolled: " + std::to_wstring(s.logScroll) + L" above)";
    drawText(rt, sc, head, r.x0 + 4, r.y0, theme::kDim, theme::kFontSmall, r.w() - 8);
}

void drawMessageRow(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover) {
    const bool clickable = b.tip.rfind("Click", 0) == 0;
    const uint32_t bg = theme::mix(theme::kPanel, theme::kText, hover && clickable ? 0.10f : 0.04f);
    rt.FillRectangle(D2D1::RectF(b.r.x0, b.r.y0, b.r.x1, b.r.y1), sc.brush(rt, bg));
    const uint32_t mark = b.kind == "error" ? theme::kError : b.kind == "warning" ? kWarning : theme::kDim;
    rt.FillRectangle(D2D1::RectF(b.r.x0, b.r.y0, b.r.x0 + 3, b.r.y1), sc.brush(rt, mark));
    const wchar_t* kind = b.kind == "error" ? L"Error" : b.kind == "warning" ? L"Warning" : L"Note";
    drawText(rt, sc, kind, b.r.x0 + 10, b.r.y0 + 3, mark, theme::kFontSmall, 60);
    drawText(rt, sc, wide(b.shortcut), b.r.x0 + 72, b.r.y0 + 3, theme::kDim, theme::kFontSmall, 64);
    drawText(rt, sc, wide(b.label), b.r.x0 + 140, b.r.y0 + 3, theme::kText, theme::kFontSmall, b.r.w() - 148);
}

}  // namespace ohm
