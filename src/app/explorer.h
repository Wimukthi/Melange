// src/app/explorer.h - the parts explorer (Ctrl+L): the whole library by its groups and sections, a search that also
// understands figures (">60V", "<10mohm"), and all about the chosen part, which is placed from there.  The groups come from
// the library files (PartPlace in library.h); nothing about a part is written in the program.
#pragma once
#include <string>
#include <utility>
#include <vector>

#include "ui_parts.h"
#include "../core/library.h"

struct ID2D1RenderTarget;

namespace ohm {

struct UiState;
struct StyleCache;
class Editor;

inline constexpr char kBasicParts[] = "Basic parts";   ///< the group of the program's own part types and markers
inline constexpr char kOwnParts[] = "Your own";        ///< ... of the person's library files; its sections are the files

/// The figures of a description: "NPN transistor, 40 V 0.2 A 300 MHz" has 40 V, 0.2 A and 300e6 Hz.  Speeds (V/us) are none.
std::vector<std::pair<double, std::string>> figuresIn(const std::string& text);
/// The parts that have every word of the text and a figure for every ">60V" and "5V" in it; in the library's order, best matches first.
std::vector<ExplorerRow> explorerFind(const Library& lib, const std::string& text);
/// Fills areas and found after its text, group, section or sort has changed.
void explorerLook(Explorer& x, const Library& lib);

/// What the right side says about a part.
struct ExplorerFacts {
    std::string title, where, about;            ///< where: "MOSFETs, N-channel power"
    std::vector<std::pair<std::string, std::string>> values;   ///< its settings and what they are
    std::string pins;
};
ExplorerFacts explorerFacts(const Library& lib, const ExplorerRow& row);
/// The examples() that have this part, at most `most`.
std::vector<int> explorerUses(const FinderRow& part, size_t most);
/// The selected part that could take this one as its model ("Q1"); "" for none.
std::string explorerFits(const Editor& e, const FinderRow& part);

struct ExplorerGeom {
    Rc box, input, list, head, table, bar, side, picture, foot;   ///< head: the columns' titles; side: about the part
    Rc place, use;                              ///< the buttons; without a width: not there
    std::vector<Rc> areas, rows, columns;       ///< from areaTop and top on; columns: name, voltage, current, what it is
    std::vector<Rc> uses;                       ///< the lines of Explorer::uses
    int areaTop = 0, top = 0, areaRoom = 0, room = 0;
};
ExplorerGeom explorerGeom(const UiState& s, const Editor& e);
void drawExplorer(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Editor& e);

}  // namespace ohm
