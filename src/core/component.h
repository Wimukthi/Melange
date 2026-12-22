// src/core/component.h - a component of the person's own: from a SPICE model's text (the maker's, or one's own) to the
// library file it is kept in, with the way it is drawn.  The component editor (src/app/component_form.h) is the form for it.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "library.h"
#include "schematic.h"

namespace ohm {

/// A value of the form by kind (kind.h): as it was typed, and the page of the datasheet it is on.
struct GivenValue {
    std::string text, page;
};

struct ComponentDraft {
    std::string text;                       ///< the SPICE text as pasted or typed
    std::vector<std::string> choices;       ///< the parts the text holds, as it writes their names
    int chosen = 0;                         ///< which of them it is
    std::string name, note;                 ///< what it is called and what it is, in a line
    std::string type;                       ///< "X" for a .subckt, else the part type its .model line is for ("NPN"); "" for none
    std::vector<std::string> pins;          ///< X: its pins' names, in the definition's order
    ChipDrawing drawing;                    ///< X: how it is drawn, a pin each
    std::string error;                      ///< why it cannot be used yet, a sentence; "" when it can
    std::vector<std::string> warnings;      ///< what is read otherwise than written
    std::string kind;                       ///< made from values: the kind's name; the text is then made of them (kindText)
    std::map<std::string, GivenValue> given;   ///< ... by the value's key; the others are typical
    bool ready() const { return error.empty() && !type.empty(); }
};

/// Reads d.text: what it holds, the chosen part's pins, and whether the simulator can run it.  A name, a note and a
/// drawing the person has made stay as long as they fit; else they come from the text.  Never throws.
void readComponent(ComponentDraft& d);
/// The library file: the comments of the text, the note, the one definition with everything it needs inside, its drawing.
std::string writeComponent(const ComponentDraft& d);
/// "" when a component can have this name, else a sentence saying why not.
std::string componentNameError(const std::string& name);
/// Text as other programs and web pages give it, in the characters SPICE knows: no \r, a micro sign as u, a plain minus.
std::string tidySpiceText(const std::string& text);

/// The text of a component whose inside is a drawing: a sheet of s, or its main drawing (""); its ports are the pins, on the
/// side their tags point to.  "" and a sentence when it cannot be one.
std::string drawnComponent(const Schematic& s, const std::string& sheet, const std::string& name, std::string& error);
/// How many pins it would have (a bus counts once).
int drawnPorts(const Schematic& s, const std::string& sheet);

/// Where each pin goes, by its name: supplies on top, ground below, outputs on the right, the others on the left.
ChipDrawing guessDrawing(const std::vector<std::string>& pins);
/// The drawing as an op-amp's triangle ("" when it can be): three pins (in-, in+, out) or five (and the supplies).
std::string ampDrawing(const std::vector<std::string>& pins, ChipDrawing& d);
/// Pin k to another side, before the pin at `slot` there; the others close the gap.  On a triangle: it swaps places.
void movePin(ChipDrawing& d, size_t k, char side, int slot);

}  // namespace ohm
