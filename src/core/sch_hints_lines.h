// src/core/sch_hints_lines.h - the lines of a hints or blocks file.  Shared by the two readers.
#pragma once
#include <string>
#include <vector>

namespace ohm {

struct HintLine {
    int no = 0;                                 ///< counted from 1
    std::string head;                           ///< before the colon; "[" for a [name], whose name is the text
    std::string text;
};
/// Without remarks and empty lines; one that begins with a space goes on with the line before.  A line without a colon
/// has an empty head.
std::vector<HintLine> hintLines(const std::string& text);

}  // namespace ohm
