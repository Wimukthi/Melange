// src/app/help_text.h - what the program says about its own buttons, boxes and tools.  Own header.
#pragma once
#include <string>
#include <vector>
#include "ui.h"

namespace ohm {

/// What to type into a property's box, a sentence or two; and examples.  `type`: the part's TypeInfo name, "" for a
/// marker, the keyword of an analysis ("ac").
std::string fieldHint(const std::string& key, const std::string& unit, const std::string& type);
std::vector<EditHelp::Example> fieldExamples(const std::string& key, const std::string& unit, const std::string& type);
/// What a palette entry is for.
std::string placeTip(Act act, const std::string& kind);
/// What the tool in hand does with the next click, "" when nothing needs saying.
std::string toolHint(const UiState& s);
/// The text in lines of at most `width` bytes, broken between words.
std::vector<std::string> wrapLines(const std::string& text, size_t width);

}  // namespace ohm
