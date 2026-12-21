// src/app/values.h - the table of values under the live scope, the one place where its numbers are: what every trace
// does (lowest, highest, frequency ...), the values a person added with their statistics, and what the cursor lines
// read.  Three blocks of rows, beside each other where there is room.  The layout asks for the rows alone, the drawing
// (render_table.cpp) for the numbers too.  No Windows headers.
#pragma once
#include <string>
#include <vector>

#include "scope_math.h"
#include "ui.h"

namespace ohm {

struct ValueRow {
    std::string name, trace;                    ///< the trace whose colour it has ("": none)
    std::vector<std::string> cells;             ///< a number for each of the block's heads; empty without curves
    std::string cmd, tip;                       ///< what a click does: the settings behind the row
    bool hidden = false;                        ///< its trace is: the row stays, so that nothing moves under the mouse
};

struct ValueBlock {
    enum class Kind { Traces, Measured, Cursors };
    Kind kind = Kind::Traces;
    std::string title;
    std::vector<std::string> heads;
    std::vector<ValueRow> rows;
    Rc r;                                       ///< from the table's top left corner (placeValues)
};

/// What the numbers come from: every curve on the screen (the references too), its time base and its time zero.
struct ValueSource {
    const ScopeTraces* t = nullptr;
    double perDiv = 0, zeroDiv = 0;
};

/// The blocks there are now; with src their numbers.  whole: the document with its sheets, probes: Editor::probeIds.
std::vector<ValueBlock> valueBlocks(const UiState& s, const Schematic& whole, const std::vector<std::string>& probes, const ValueSource* src);

/// Puts them beside and below each other in this width; the height they take, 0 without any.  Measured gets the columns
/// for its standard deviation and count when it is wide enough for them.
float placeValues(std::vector<ValueBlock>& blocks, float width);

/// Where a block's column k starts and how wide it is, from its left edge; k -1: the names.
void valueColumn(const ValueBlock& b, int k, float& x, float& w);

/// The table's place in the layout (UiLayout::values): its buttons, and how far it can scroll.
void layoutValues(UiLayout& l, const UiState& s, std::vector<ValueBlock> blocks);

}  // namespace ohm
