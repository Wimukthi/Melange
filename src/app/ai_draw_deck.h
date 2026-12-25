// src/app/ai_draw_deck.h - a netlist from an AI made safe for the importer: ai_draw_read.cpp's alone.
#pragma once
#include <string>
#include <utility>
#include <vector>

#include "ai_draw.h"

namespace ohm::drawing {

inline bool starts(const std::string& s, const std::string& with) { return s.rfind(with, 0) == 0; }
void replaceAll(std::string& s, const std::string& from, const std::string& to);
/// One line of plain text, at most so many bytes and no half letter.
std::string plain(const std::string& s, size_t most);

struct Deck {
    std::string text;                                       ///< what the importer gets
    std::vector<std::pair<std::string, std::vector<std::string>>> elements;   ///< a part's name and its nodes, lower case
    std::vector<std::string> loose;                         ///< nodes with one part only
    double fastest = 0;                                     ///< Hz, of its sources
};

/// The netlist with only what the importer may get; what is wrong with it goes to d.wrong, what was changed to d.notes.
Deck screened(std::string text, const Library& lib, AiDrawing& d);

}  // namespace ohm::drawing
