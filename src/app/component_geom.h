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
    std::vector<std::pair<Rc, int>> values;     ///< the rows of the datasheet's values shown, each with its place in the kind
    std::vector<Rc> steps;                      ///< of the page for an AI: where each one's words are
    Rc sheet;                                   ///< ... and what is said of the chosen datasheet
    Rc help;                                    ///< what the value under the mouse means
    float unitX = 0, pageX = 0, modelX = 0;     ///< their columns
    int valueTop = 0, valueCapacity = 0;        ///< the first row shown, how many are
    int valueLast = 0;                          ///< the highest valueTop that is of use
    std::vector<std::pair<Rc, int>> rows;       ///< the pin rows shown, each with its pin
    double scale = 10, cx = 0, cy = 0;          ///< the symbol's
    int top = 0, capacity = 0;                  ///< of the pin rows
};
ComponentGeom componentGeom(const UiState& s);
/// The box of many lines while it is typed in: larger, over the rows below it.
Rc roomToType(const ComponentGeom& g, const Rc& r);
/// The left side while the component is made from a datasheet's values: from y on, down to `bottom`.
void valuesGeom(const UiState& s, ComponentGeom& g, float x0, float x1, float y, float bottom);
/// The page for an AI (component_ai.cpp).
AiService formAi(const UiState& s);             ///< who reads the datasheet; without a name, a chat by copy and paste
void askGeom(const UiState& s, ComponentGeom& g, float x0, float x1, float y, float bottom);
Button dialogButton(const Rc& r, const char* kind, const std::string& key, const std::string& label, const std::string& tip = "", bool on = false, bool enabled = true);
/// A list below a rectangle, or a button of the component editor (app_kind.cpp): its entries, each with its command after `before`.
void listAt(UiState& ui, const Rc& above, const std::vector<std::pair<std::string, std::string>>& items, const std::string& now, const std::string& before);
void listField(UiState& ui, const Editor& ed, const Engine& eng, const std::string& key);   ///< under the box of a field of the panel or the waveform editor
void listBelow(UiState& ui, const std::string& key, const std::vector<std::pair<std::string, std::string>>& items, const std::string& now);
/// The model anew from the values; its values measured, on the pool or at once (null).
void makeFromValues(ComponentForm& f);
void checkValues(ComponentForm& f, JobPool* pool);
/// A text just read that this editor made from values shows them again, unless it was changed by hand since.
void recognizeValues(ComponentForm& f);
/// The library file of what the form holds.
std::string savedText(const ComponentForm& f);
/// The drawings of a document; the one it was opened on for a selection (named "\n") stays first.  One of them used.
void drawnSheets(ComponentForm& f, const Schematic& whole);
void useSheet(ComponentForm& f, int i, const std::string& title);
/// What an AI has to put right: lines of its answer, values that contradict or do not come out.
std::vector<std::string> askProblems(const ComponentForm& f);
/// The pin of the symbol at a position, -1 for none.
int componentPinAt(const UiState& s, const ComponentGeom& g, float x, float y);
/// The side and the place on it that a position means for the pin being dragged.
std::pair<char, int> componentPlaceAt(const UiState& s, float x, float y);
/// "Left", "Top"; on a triangle "in -", "V+".
std::string pinPlaceName(const ChipDrawing& d, const PinSpot& p);

}  // namespace ohm
