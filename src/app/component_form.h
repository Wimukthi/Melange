// src/app/component_form.h - the component editor's state; component_geom.h says where everything of it is.  Its model, name and pins are
// core's ComponentDraft (src/core/component.h); app_component.cpp works it, render_component.cpp draws it.
#pragma once
#include <string>
#include "../core/component.h"

namespace ohm {

/// UiState::settings.drag while a pin of the editor's symbol is dragged.
inline constexpr int kPinDrag = 9;

struct ComponentForm {
    bool open = false;
    ComponentDraft d;                           ///< stays when the window closes, until it is saved or cleared
    std::string part;                           ///< the placed part it was opened from (id), which takes the result; "" for none
    std::string says;                           ///< what saving under this name does to another one, "" for nothing
    int top = 0;                                ///< the first pin row shown
    int textTop = 0;                            ///< the first line of the text shown
    int drag = -1;                              ///< the pin being dragged in the symbol ...
    double scale = 0, cx = 0, cy = 0;           ///< ... and the symbol's size and centre, still meanwhile
};

}  // namespace ohm
