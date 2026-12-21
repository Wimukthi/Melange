// src/app/page_parts.h - what the pages of the live scope share (page_scope.cpp, page_tools.cpp).
#pragma once
#include "page.h"

#include <algorithm>

namespace ohm {

using Ids = std::vector<std::string>;

inline bool has(const Ids& ids, const std::string& id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); }

inline PageChoice choice(const std::string& text, const std::string& cmd, bool on, const std::string& tip = "", bool enabled = true) {
    return { text, on ? std::string() : cmd, on, enabled, tip };
}

/// Off and On of something: each does nothing when it is so already.
inline std::vector<PageChoice> offOn(bool on, const std::string& turnOn, const std::string& turnOff, const std::string& tip) {
    return { choice("Off", turnOff, !on), choice("On", turnOn, on, tip) };
}

/// page_tools.cpp.
void cursorPage(PageRows& p, const UiState& s, const Editor& e);
void mathPage(PageRows& p, const UiState& s, const Editor& e);
void measurePage(PageRows& p, const UiState& s, const Editor& e);
void copiesPage(PageRows& p, const UiState& s, const Editor& e);
void screenPage(PageRows& p, const UiState& s, const Editor& e);

}  // namespace ohm
