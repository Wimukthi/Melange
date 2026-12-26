// src/app/dialogs.h - the dialogs: which are open, what their windows are called.  Each is a surface of its own (surfaces.h) in a
// window of its own; the main window stays usable beside them, and several may be open together.
#pragma once
#include <string>
#include "ui.h"

namespace ohm {

bool dialogOpen(const UiState& s, const Editor& e, Surface d);
std::string dialogTitle(const UiState& s, const Editor& e, Surface d);   ///< of its window
const char* dialogName(Surface d);              ///< of its place in Melange.ini: "find-window"
/// The dialog whose window covers x, open or not; Main for none.
Surface dialogAt(float x);
/// The rectangle everything of an open dialog is laid out in: its window's client area.
Rc dialogBox(const UiState& s, Surface d);

}  // namespace ohm
