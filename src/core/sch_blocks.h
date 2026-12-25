// src/core/sch_blocks.h - ready-made pieces of circuit (lib/Blocks.txt), found by words and numbers: "divider 12V 5V".
//   sch_blocks.cpp  the file, the numbers of a search, the values worked out from them
// What the lines "draw:" stand for is made into parts by the editor (assist_block.cpp).
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace ohm {

struct BlockRule {
    struct Ask { std::string name, unit; double value = 0; };   ///< unit "" for none; value: when the person says none
    struct When { std::string holds, else_; };
    std::string key, title, words, about, single, time;
    std::vector<Ask> asks;
    std::vector<std::pair<std::string, std::string>> let;
    std::vector<When> when;
    std::vector<std::string> draw, demo;        ///< demo: drawn too on an empty sheet
};
struct BlockBook {
    std::vector<BlockRule> rules;
    std::vector<std::string> warnings;
};
/// Adds a file's blocks; one of the same key takes the place of the one there.  Never throws.
void readBlocks(BlockBook& book, const std::string& text, const std::string& file);

/// A block that fits a search, its values worked out.
struct BlockFound {
    const BlockRule* rule = nullptr;
    std::string title, about, error;            ///< error: why these numbers do not do
    std::vector<std::string> draw, demo;
    double time = 0;                            ///< the seconds to show on an empty sheet; 0: as they are
    bool numbers = false;                       ///< the search had numbers for it
};
/// The blocks that have every word and take every number of the text, in the book's order.
std::vector<BlockFound> findBlocks(const BlockBook& book, const std::string& text);

}  // namespace ohm
