// src/app/component_form.h - the component editor's state; component_geom.h says where everything of it is.  Its model, name and pins are
// core's ComponentDraft (src/core/component.h); app_component.cpp works it, render_component.cpp draws it.
#pragma once
#include <string>
#include <vector>
#include "../core/component.h"
#include "../core/jobs.h"
#include "../core/kind.h"
#include "ai_desk.h"

namespace ohm {

/// UiState::settings.drag while a pin of the editor's symbol is dragged.
inline constexpr int kPinDrag = 9;

/// One value of the datasheet being measured on the model, in the background.
struct FormCheck {
    std::string key;
    Job<KindResult> job;
};

/// A drawing of the document that a component could be made from.
struct FormSheet {
    std::string name;                           ///< "" the main drawing
    std::string label;
    int pins = 0;
    std::string text, error;                    ///< the component, or why it cannot be one
};

struct ComponentForm {
    bool open = false;
    ComponentDraft d;                           ///< stays when the window closes, until it is saved or cleared
    bool values = true;                         ///< made from the datasheet's values (d.kind, d.given), not from a SPICE text
    bool drawing = false;                       ///< (not values) made from one of `sheets`
    std::vector<FormSheet> sheets;              ///< the document's, and first the parts it was opened on
    bool ask = false;                           ///< the page for an AI shows, over whichever of the others it is
    bool asked = false, answered = false;       ///< the question was copied; an answer was read
    std::string told;                           ///< what the answer brought
    std::vector<std::string> problems;          ///< lines of it that cannot be used
    std::string answer;                         ///< the last one, whole
    AiDesk ai;                                  ///< a service that is asked instead of a chat
    int picked = -1;                            ///< the one chosen
    std::string hand;                           ///< the SPICE text that was there before the values, until one is entered
    int valueTop = 0;                           ///< the first value row shown
    std::vector<FormCheck> checks;              ///< of the values, in the kind's order
    size_t seen = 0;                            ///< ... how many were done when the window was drawn
    std::string part;                           ///< the placed part it was opened from (id), which takes the result; "" for none
    std::string says;                           ///< what saving under this name does to another one, "" for nothing
    int top = 0;                                ///< the first pin row shown
    int textTop = 0;                            ///< the first line of the text shown
    int drag = -1;                              ///< the pin being dragged in the symbol ...
    double scale = 0, cx = 0, cy = 0;           ///< ... and the symbol's size and centre, still meanwhile
};

}  // namespace ohm
