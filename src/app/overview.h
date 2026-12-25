// src/app/overview.h - the properties panel below its fields.  With no part or analysis to show: what the circuit is
// (its name, size and whether it runs), what is wrong with it, its probes with their readings, its analyses, and the
// keys that help most; with several parts selected, what can be done to them.  One part or an analysis: panel_info.cpp.  The layout makes buttons of the rows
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
    std::string key;                ///< Row: what a click does, "m:3" a check, "p:P1" a probe, "a:0" an analysis, "messages", "do:run"
    LogEntry::Kind tone = LogEntry::Kind::Info;   ///< Row of a check: red or amber
    Rc r;
};

/// Rows from y down to `bottom`; once one does not fit, none after it is added.
struct RowList {
    std::vector<OverviewRow> out;
    float x0 = 0, x1 = 0, y = 0, bottom = 0;
    bool full = false;
    bool add(OverviewRow::Kind kind, std::wstring text, std::wstring value = L"", std::string key = "", LogEntry::Kind tone = LogEntry::Kind::Info);
    void text(const std::string& utf8, size_t maxLines = 10);   ///< wrapped to the width
};

/// The rows under an analysis's fields: what to do, the shown run's figures (UiState::facts), what it is for.
void analysisInfo(RowList& l, const UiState& s, const Analysis& a, int index);
/// The rows under a part's fields: what it does now, its pins, what it is, the keys.
void partInfo(RowList& l, const Part& p, const Schematic& doc, const Library& lib, const Engine& g);
/// panel_spread.cpp: a probe's figures over the builds within the tolerances, and a histogram's.
void factsOfBuilds(std::vector<std::pair<std::string, std::string>>& out, const std::string& name, const std::vector<struct SpreadFigure>& figures, const Dataset& d);
void factsOfHistogram(std::vector<std::pair<std::string, std::string>>& out, const Dataset& d);
/// Keeps UiState::facts in step with the shown run.
void updateFacts(UiState& s, const std::vector<SimRun>& runs, const Schematic& doc);

/// The rows inside `panel`, below its fields if it has any, to above the Undock button; the last go first when there is no room.
std::vector<OverviewRow> overviewRows(const UiState& s, const Editor& e, const Engine& g, Rc panel);

}  // namespace ohm
