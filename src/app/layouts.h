// src/app/layouts.h - the named layouts of the View menu: a file each, those of the program and the person's own.
// A layout says where the panels are; the main window stays where it is.  A panel's own window is placed in percent of
// a monitor, so a layout fits any screen: monitor 1 is the one the main window is on, 2 and up the others.
#pragma once
#include <string>
#include <vector>
#include "ui.h"

namespace ohm {

struct NamedLayout {
    struct On { Surface panel = Surface::Scope; int monitor = 1; double x = 0, y = 0, w = 100, h = 100; };
    std::string name, about;                    ///< about: a few words, beside the name in the menu
    int order = 0;                              ///< its place in the menu; 0: the person's own, after the program's
    std::string path;                           ///< its file
    SavedLayout layout;
    std::vector<On> on;
    bool own() const { return order == 0; }
};

/// A file's text (layout_saved.cpp's lines, with about, order and on).  False: not a layout; n is then unchanged.
bool parseNamed(const std::string& text, NamedLayout& n);
std::string formatNamed(const NamedLayout& n);
/// The layouts of a folder added to the list, one of the same name replaced; sorted as the menu shows them.
void readLayouts(const std::string& folder, std::vector<NamedLayout>& list, std::vector<std::string>& warnings);

using ScreenRect = SavedLayout::Place;
/// The layout's panels and their windows' places on these monitors (work areas, the main window's first).  A panel whose
/// monitor is not there docks on its side; missing: how many did.
SavedLayout placedOn(const NamedLayout& n, const std::vector<ScreenRect>& monitors, int& missing);
/// The other way: a window's place as a part of the monitor it is mostly on.
NamedLayout::On placeAsOn(Surface panel, const ScreenRect& window, const std::vector<ScreenRect>& monitors);
/// "" when a person's layout may have this name, else why not.
std::string layoutNameError(const std::string& name, const std::vector<NamedLayout>& list);

}  // namespace ohm
