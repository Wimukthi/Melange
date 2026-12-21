// src/app/component_geom.h - where everything of the component editor (component_form.h) is.
#pragma once
#include <string>
#include <utility>
#include <vector>
#include "ui.h"

namespace ohm {

struct ComponentGeom {
    Rc box, text, status, preview, foot;
    std::vector<Button> buttons;                ///< kind "box" a text box, "comp" a button; key: what (app_component.cpp)
    std::vector<std::pair<Rc, std::string>> headings;
    std::vector<std::pair<Rc, int>> rows;       ///< the pin rows shown, each with its pin
    double scale = 10, cx = 0, cy = 0;          ///< the symbol's
    int top = 0, capacity = 0;                  ///< of the pin rows
};
ComponentGeom componentGeom(const UiState& s);
/// The pin of the symbol at a position, -1 for none.
int componentPinAt(const UiState& s, const ComponentGeom& g, float x, float y);
/// The side and the place on it that a position means for the pin being dragged.
std::pair<char, int> componentPlaceAt(const UiState& s, float x, float y);
/// "Left", "Top"; on a triangle "in -", "V+".
std::string pinPlaceName(const ChipDrawing& d, const PinSpot& p);

}  // namespace ohm
