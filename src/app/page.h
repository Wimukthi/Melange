// src/app/page.h - the page of settings the right panel shows for what was clicked in the bottom panel: a trace, the
// time, the trigger, the cursors, math, measuring, the kept copies, the screen itself, or an analysis's trace.  It stays
// open there while one works.  The page is one list of items (page.cpp, page_scope.cpp): the layout makes buttons of
// those that can be pressed (Act::Page, key: what it does), render_page.cpp draws them all, app_page.cpp does them.
// What they do are the menus' own commands ("ch:P1|invert|yes"), so a menu and a page never differ.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "editor.h"
#include "engine.h"
#include "ui.h"

namespace ohm {

struct StyleCache;

struct PageItem {
    enum class Kind { Title, Close, Heading, Text, Label, Chip, Box, Do, Said, Mine, Code, Drawn };   ///< Said: an answer's line; Mine: the person's own words; Code: a program's, its blanks kept; Drawn: a picture
    Kind kind = Kind::Text;
    std::string text, note;         ///< Do: the note says what it is for, under the text
    std::string cmd, tip;
    std::string less, more;         ///< Box: what the wheel does
    bool on = false, enabled = true;
    int colour = -1;                ///< Title: the trace's index
    std::function<void(ID2D1RenderTarget&, StyleCache&, const Rc&)> draw;   ///< Drawn: fills its box
    Rc r;
};

struct Page {
    std::vector<PageItem> items;    ///< only those in sight
    float over = 0;                 ///< how far it can scroll
};

/// The topic the right panel shows now: UiState::topic, or "" when a part or wire is selected, its trace is gone or its
/// tab is not shown.  Topics: "ch:P1", "time", "trig", "cursors", "math" (a new one),
/// "math:M1", "meas", "refs", "screen", "trace:V(P1)".
std::string pageTopic(const UiState& s, const Editor& e);

/// The page of pageTopic in `panel`; empty without one.  values: with the scale in use where it is automatic (it asks
/// the engine for the curves; nothing else differs).
Page pageOf(const UiState& s, const Editor& e, const Engine& g, Rc panel, bool values);

/// One choice of a row of chips.
struct PageChoice {
    std::string text, cmd;          ///< cmd "": nothing to do, it is on already
    bool on = false, enabled = true;
    std::string tip;
};

/// The rows of the selected part or the shown analysis (page_repeat.cpp): a place for each of panelFields; an analysis's
/// Parts and Repeat it; where what comes below starts.
struct PanelRows {
    std::vector<Rc> fields;
    std::vector<PageItem> items;
    float end = 0;
};
PanelRows panelRows(const UiState& s, const Editor& e, Rc panel);
/// Ideal and Real, as the toolbar's button.
std::vector<PageChoice> partsChoices(bool real);

/// Places the items from the top down.
struct PageRows {
    std::vector<PageItem> out;
    float x0 = 0, x1 = 0, y = 0;
    void heading(const std::string& text);
    void text(const std::string& utf8);                                 ///< wrapped to the width
    void said(const std::string& utf8, bool mine = false);             ///< an AI's text, line by line, or what the person asked it
    void choices(const std::string& label, const std::vector<PageChoice>& c);
    /// A label, a value with - and + at its sides (the wheel does the same) that can be typed into, and an extra chip.
    void stepper(const std::string& label, const std::string& value, const std::string& edit, const std::string& less, const std::string& more,
                 const std::string& tip, const PageChoice* extra = nullptr);
    void box(const std::string& label, const std::string& value, const std::string& edit, const std::string& tip, bool enabled);   ///< a text to type
    void act(const std::string& text, const std::string& note, const std::string& cmd, bool enabled = true);
    PageItem& add(PageItem::Kind kind, const std::string& text, Rc r);
    void wrap(const std::string& utf8, PageItem::Kind kind);
};

/// The live scope's topics (page_scope.cpp); false: not one of them.
bool scopePage(PageRows& p, const std::string& topic, const UiState& s, const Editor& e, const Engine& g, bool values);

/// The menu AI's topics, "ai:KEY" (ai_features.cpp); false: not one of them.
bool aiPage(PageRows& p, const std::string& topic, const UiState& s, const Editor& e, const Engine& g);

/// The page's drawing (render_page.cpp) is declared in render_internal.h.

}  // namespace ohm
