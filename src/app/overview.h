// src/app/overview.h - the properties panel when it has no part or analysis to show: what the circuit is (its name,
// size and whether it runs), what is wrong with it, its probes with their readings, its analyses, and the keys that
// help most; with several parts selected, what can be done to them.  The layout makes buttons of the rows
// (Act::Overview) and the renderer draws the rest, both from the one list.
#pragma once
#include <string>
#include <vector>
#include "editor.h"
#include "engine.h"
#include "ui.h"

namespace ohm {

struct OverviewRow {
    enum class Kind { Title, Text, Heading, Row, Key };
    Kind kind = Kind::Text;
    std::wstring text, value;       ///< Row: value at the right; Key: text the key, value its meaning
    std::string key;                ///< Row: what a click does, "m:3" a check, "p:P1" a probe, "a:0" an analysis, "messages"
    LogEntry::Kind tone = LogEntry::Kind::Info;   ///< Row of a check: red or amber
    Rc r;
};

/// The rows inside `panel`, from its top to above the Undock button; the keys go first when there is no room.
std::vector<OverviewRow> overviewRows(const UiState& s, const Editor& e, const Engine& g, Rc panel);

}  // namespace ohm
