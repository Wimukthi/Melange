// src/app/palette.h - the part palette on the left: its groups, each with a heading that folds it, in two columns
// that scroll when they do not fit.
#pragma once
#include <string>
#include <vector>
#include "ui.h"

struct ID2D1RenderTarget;

namespace ohm {

struct Settings;
struct StyleCache;

/// A palette entry: what it does, which type it places, and how it is labelled.
struct PaletteEntry {
    Act act;
    std::string kind;
    const char* name;
    const char* key;
    std::string model = {};             ///< the library model it places the part with (the LED, the Arduino), or FindPart's words; "": none
};
/// The model the palette's LED places; its Model field has the other colours.
inline constexpr const char* kLedModel = "LED-RED";
/// The palette's microcontroller; the cell beside it lists all of them.
inline constexpr const char* kMicroModel = "Arduino_Uno";
struct PaletteGroup {
    const char* title;
    std::vector<PaletteEntry> entries;
};

/// The most part types the Recent group shows: two rows.
inline constexpr size_t kRecentParts = 4;

/// The groups in their order: Draw, Passive, Sources, Semiconductors, Analog ICs, Digital, Advanced.  Every part type
/// the table shows in the palette is in one of them; a type the table gains goes to Digital or Analog ICs.
const std::vector<PaletteGroup>& paletteGroups();

/// Whether a group is folded (Settings::paletteFolded); toggling it changes that setting.
bool paletteFolded(const Settings& prefs, const std::string& title);
void togglePaletteGroup(Settings& prefs, const std::string& title);

/// The name of an entry in Settings::recentParts: its type, and ":" and its model when it has one.
std::string recentName(const std::string& kind, const std::string& model);
/// A part of this name was placed: it goes to the front of Settings::recentParts, kept to kRecentParts.
void notePlaced(Settings& prefs, const std::string& kind);
/// The Recent group above the others, from Settings::recentParts (types it no longer knows left out); no entries when
/// nothing has been placed yet, and then the palette leaves it out.
/// The title of the group a type belongs to, also of one without a cell.
std::string paletteGroupOf(const TypeInfo& t);
PaletteGroup recentGroup(const Settings& prefs);

/// The palette's headings (Act::PaletteGroup, key: the title) and cells into l.buttons, from s.paletteScroll down,
/// Recent first when it has entries;
/// l.paletteTotal is their whole height.  Only those that show in l.palette are added.
void layoutPalette(UiLayout& l, const UiState& s);

/// A thin bar at the palette's right edge, where it scrolls: how much of it shows and where.
void drawPaletteScroll(ID2D1RenderTarget& rt, StyleCache& sc, const UiLayout& l, const UiState& s);

/// One cell: its symbol, its name (none for icons only) and its key; smaller when the cell is under 40 px high.
void drawPaletteCell(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover);

/// A group's heading: a triangle that points down when it is open, and its title.
void drawPaletteHeading(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover);

}  // namespace ohm
