// src/app/label_place.h - where a part's name and value go on the canvas: the first of the spots around the part that
// touches nothing, else the one that covers least.  Pure: screen rectangles in, a rectangle out.
#pragma once
#include <vector>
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

}  // namespace ohm
