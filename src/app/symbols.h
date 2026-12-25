// src/app/symbols.h - one function that draws every part symbol, at any position, scale,
// rotation and colour.  Used by the canvas, the palette, and the placing ghost.  Own header.
#pragma once
#include "../core/schematic.h"

struct ID2D1RenderTarget;
struct ID2D1Brush;

namespace ohm {

/// What and where to draw.  cx, cy are the screen position of the part's centre, in
/// device-independent pixels; scale is pixels per grid unit.
struct SymbolSpec {
    float cx = 0, cy = 0;
    double scale = 18;
    int rot = 0;                        ///< as Part::rot
    std::string type = "R";             ///< a TypeInfo name; the drawing is chosen by it
    bool probe = false;                 ///< draw the probe flag instead of a component
    bool ground = false;                ///< draw the ground symbol
    bool closed = false;                ///< the switch state
    bool current = false;               ///< a B source whose output is a current (an arrow instead of + and -)
    Wave::Type wave = Wave::Type::DC;   ///< a V or I source shows its waveform when not DC
    int variant = 0;                    ///< Gate, Inverter, DFF, JKFF: the function (parameter "kind" or "trigger"); X: 1 an op-amp (isAmp)
    int pins = 2;                       ///< X: its pin count; the box grows with it (schematic.h places the pins)
    int left = -1;                      ///< X: its pins on the left (Part::left); -1: the first half
    const ChipDrawing* chip = nullptr;  ///< X: its own drawing, instead of the three above
    bool led = false;                   ///< D: an LED, with its two arrows
    ID2D1Brush* lit = nullptr;          ///< an LED that shines: what its triangle is filled with
    ID2D1Brush* ink = nullptr;          ///< strokes and fills
    float width = 2;
};

/// Draws the symbol of a part.  The render target must be ready; nothing is clipped or cleared.
void drawSymbol(ID2D1RenderTarget& rt, const SymbolSpec& d);

/// The symbol line width: grows gently with the zoom, from 1.5 to 2.5.
float symbolStrokeWidth(double zoom);

}  // namespace ohm