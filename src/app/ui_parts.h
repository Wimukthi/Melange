// src/app/ui_parts.h - the pieces of the window's state (ui.h UiState): menus, messages, the part search, the text box.
#pragma once
#include <string>
#include <vector>
#include "editor.h"

namespace ohm {

struct Rc {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool has(float x, float y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
    float w() const { return x1 - x0; }
    float h() const { return y1 - y0; }
};

/// One entry of a context menu.  A separator has an empty label.
struct MenuItem {
    std::string label, shortcut;
    std::string cmd;                            ///< what App does when it is chosen (app_menu.cpp)
    bool enabled = true, checked = false;
};
/// The context menu open over the window: a right click on the sheet, a plot pane or a signal, or the menu key.
/// Drawn over everything in the window's theme; the App keeps it.
struct ContextMenu {
    bool open = false;
    float x = 0, y = 0;                         ///< where it was asked for; menuGeom keeps the box inside the window
    std::vector<MenuItem> items;
    int hot = -1;                               ///< the highlighted item: under the mouse or chosen with the arrow keys
    Vec at;                                     ///< sheet menus: the grid point clicked
    int pane = -1;                              ///< plot menus: the pane clicked
    double atX = 0;                             ///< plot menus: the x value clicked
};

/// The surfaces the picture is drawn on: the main window, and the scope panel and the properties panel when each is in a
/// window of its own.  All of them share one coordinate space: a detached panel lies far to the right of any main window
/// (at kScopeFloatX or kPropsFloatX, from y 0), so its window adds that offset to its mouse positions and draws shifted
/// back, and the layout, the clicks and the menus need nothing else.
enum class Surface { Main, Scope, Props };
inline constexpr float kScopeFloatX = 100000, kPropsFloatX = 200000;

/// One line of the message panel: an error, a warning or a note of a run, of reading a file or the library, or of the
/// checks of the circuit.  `source` says which ("Circuit", "Run", "File", "Library").
struct LogEntry {
    enum class Kind { Error, Warning, Info };
    Kind kind = Kind::Error;
    std::string source, text;
    bool operator==(const LogEntry&) const = default;
};

/// One thing the part search can find: a part type, a marker, or a library model or subcircuit (`model` then names it).
struct FinderRow {
    Part::Type what = Part::Type::Component;
    std::string type;                           ///< a TypeInfo name
    std::string model;
    int pins = 2;                               ///< a subcircuit's
    std::string label, detail, words;           ///< words: searched, not shown
};
/// The part search (Ctrl+F), and with `part` (an id) the picker of that part's model.  The App keeps it.
struct Finder {
    bool open = false;
    std::string part, text;
    std::vector<FinderRow> rows;                ///< what the text finds
    int hot = -1, top = 0;                      ///< the highlighted row; the first one shown
};
/// The text box being typed into, and the card beside it that says what to type (edit_card.cpp).
struct EditHelp {
    struct Example { std::string text, meaning; };
    std::string title, hint, error;
    std::vector<Example> examples;              ///< a click puts one into the box
    std::vector<std::string> names;             ///< Math: the signals; a click inserts one
    bool own = false;                           ///< the box is in the card (wide, with OK and Cancel), not in a row
    bool above = false;                         ///< the card goes above what was clicked
    Rc anchor, input;                           ///< the row or button clicked; the box
};

}  // namespace ohm
