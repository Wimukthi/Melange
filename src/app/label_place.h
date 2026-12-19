// src/app/label_place.h - where a part's name and value go on the canvas: the first of the spots around the part that
// touches nothing, else the one that covers least.  Pure: screen rectangles in, a rectangle out.  Also the names of a
// part's pins, as the tag over the pin under the mouse shows them.
#pragma once
#include <string>
#include <vector>
#include "../core/schematic.h"
#include "ui_parts.h"

namespace ohm {

/// The side of the part a label went to.
enum class LabelSide { Above, Below, Right, Left };

struct LabelSpot {
    Rc r;
    LabelSide side = LabelSide::Above;
};

/// A label of w x h pixels for a part drawn in `own`.  A horizontal part tries above and below first, a vertical one
/// right and left: centred on that side, then flush with either end of it, then all of them again a little farther
/// out.  `obstacles` are the other parts, the wires (thin rectangles) and the labels placed before; a spot keeps a
/// margin of `margin` pixels to them.
LabelSpot placeLabel(const Rc& own, float w, float h, bool horizontal, const std::vector<Rc>& obstacles, float margin = 3);

/// What the tag over pin k of a part calls it: the type's pin name, said plainly ("collector", "+", "pin 1",
/// "vdd (+ supply)"), a library chip's or a sheet's own pin name; "" for a pin it has no name for.
std::string pinTitle(const Part& part, size_t k);

/// A net's name as a person reads it: a net nobody named takes a pin's name ("U2.0"), said as that pin ("U2 out").
std::string netTitle(const Schematic& sch, const std::string& node);

/// The tag's whole text: the pin's title, then the net it is on ("ground" for 0) and the voltage as shown ("" for none).
std::string pinTagText(const std::string& title, const std::string& node, const std::string& volts = "");

}  // namespace ohm
