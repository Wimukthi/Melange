// src/app/render_component.h - the parts of the component editor's picture: its left side, where the model comes from.
#pragma once
#include "component_geom.h"
#include "render_internal.h"

namespace ohm {

inline D2D1_ROUNDED_RECT roundF(const Rc& r, float k) { return D2D1::RoundedRect(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), k, k); }
void wrapped(ID2D1RenderTarget& rt, StyleCache& sc, const std::string& t, const Rc& r, uint32_t ink, float font, size_t most);
void drawModelText(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const ComponentGeom& g);
void drawValues(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const ComponentGeom& g);
/// The steps with an AI chat, and what came of them.
std::string aiBoxText(const ComponentForm& f, const std::string& key, bool& guess);   ///< of the page for an AI; guess: shown dim
void drawAsk(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const ComponentGeom& g);
/// The sheets it can be made from, and how to draw one.
void drawDrawings(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const ComponentGeom& g);
/// A value of several lines: a program, a function table; without one the table the model gives.
void drawValueText(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Button& b, const std::string& text, bool guess, bool editing);

}  // namespace ohm
