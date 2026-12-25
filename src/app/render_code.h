// src/app/render_code.h - shared by render_code.cpp and render_code_side.cpp.
#pragma once
#include "code_editor.h"
#include "render_internal.h"

namespace ohm {

D2D1_ROUNDED_RECT codeRound(const Rc& r, float k);
void codeFill(ID2D1RenderTarget& rt, StyleCache& sc, const Rc& r, uint32_t ink);
void codePlate(ID2D1RenderTarget& rt, StyleCache& sc, const Rc& r);     ///< a box above the rest, with a shadow
uint32_t codeInk(CodeKind k);
/// The buttons, the row of the search, the lists at the side and below, and the status bar.
void drawCodeSide(ID2D1RenderTarget& rt, StyleCache& sc, const CodeEditor& e, const CodeGeom& g);

}  // namespace ohm
