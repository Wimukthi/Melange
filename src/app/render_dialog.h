// src/app/render_dialog.h - drawing the dialogs (dialogs.h).
#pragma once
#include "dialogs.h"
#include "render_internal.h"

namespace ohm {

/// A dialog at its place in the shared coordinates, with its list and its edit card: all of its window.
void drawDialog(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Editor& e, Surface d);
/// For the pictures, which have no windows: every open dialog over the middle of the main window, in a frame with its title.
/// placeDialogs, first: none larger than the main window, and the mouse, when it is over one, in that one's coordinates.
void placeDialogs(UiState& s, const Editor& e);
void drawDialogFrames(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Editor& e);

}  // namespace ohm
