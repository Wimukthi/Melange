// src/app/layout_messages.cpp - the rows of the Messages tab: the checks of the circuit first, then the log, newest
// first; from ui.logScroll on, as many as fit.
#include "render_internal.h"

#include "editor_internal.h"

#include <algorithm>
#include <string>

namespace ohm {

void layoutMessages(UiLayout& l, const UiState& s, const Editor& e) {
    const std::vector<LogEntry> rows = messageList(s);
    const float rowH = 22;
    float y = l.plot.y0 + 18;   // under the panel's title line
    const int first = std::clamp(s.logScroll, 0, std::max(static_cast<int>(rows.size()) - 1, 0));
    for (int k = first; k < static_cast<int>(rows.size()) && y + rowH <= l.plot.y1; ++k) {
        const LogEntry& m = rows[static_cast<size_t>(k)];
        Button b;
        b.r = {l.plot.x0, y, l.plot.x1, y + rowH - 2};
        b.act = Act::PickMessage;
        b.key = std::to_string(k);
        b.kind = m.kind == LogEntry::Kind::Error ? "error" : m.kind == LogEntry::Kind::Warning ? "warning" : "info";
        b.shortcut = m.source;
        b.label = m.text;
        const std::string part = partNamed(m.text, e.doc());
        b.tip = part.empty() ? m.text : "Click to select " + part + " and bring it into view";
        l.buttons.push_back(std::move(b));
        y += rowH;
    }
}

}  // namespace ohm
