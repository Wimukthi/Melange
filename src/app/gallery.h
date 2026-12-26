// src/app/gallery.h - the examples browser (Ctrl+E, the Examples menu): every example circuit as a card with its
// drawing, the areas on the left, a search over all of them, and what the chosen one shows below.
#pragma once
#include <string>
#include <vector>

#include "ui_parts.h"

struct ID2D1RenderTarget;

namespace ohm {

struct UiState;
struct Library;
struct StyleCache;

/// The areas for a text, each in the order of the examples.
std::vector<GalleryArea> galleryAreas(const std::string& text);
/// The indices in examples() of an area's circuits ("": all areas) that hold every word of the text in their title,
/// area, description or parts ("NE555", "2N3904"), those with a word in the title first.
std::vector<int> galleryFind(const std::string& group, const std::string& text);

struct GalleryGeom {
    Rc box, input, list, grid, foot, open, bar;   ///< bar: the scroll bar's track, without a width when all fits
    std::vector<Rc> areas, cards;                       ///< the areas; the cards on the screen, from row `top` on
    int top = 0, columns = 1, rows = 0, total = 0;      ///< whole rows shown and there are
    int first() const { return top * columns; }         ///< the card of cards[0]
};
GalleryGeom galleryGeom(const UiState& s);
/// The symbol of a part as it is placed, as large as it fits, on the drawing's background; kept until the colours change.
void drawPart(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Library& lib, const FinderRow& r, const Rc& at);
/// A search's text box, with a hint while it is empty.
void drawSearchBox(ID2D1RenderTarget& rt, StyleCache& sc, const std::string& text, const wchar_t* hint, const Rc& r);
void drawGallery(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s);

}  // namespace ohm
