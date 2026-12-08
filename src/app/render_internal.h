// src/app/render_internal.h - the brushes, text formats and helpers shared by the renderer files.
// Own header.
#pragma once
#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <map>
#include <string>
#include <vector>

#include "editor.h"
#include "engine.h"
#include "theme.h"
#include "ui.h"

namespace ohm {

/// 0xAARRGGBB as a D2D1 colour.
inline D2D1_COLOR_F colorF(uint32_t argb) {
    return D2D1::ColorF(static_cast<float>((argb >> 16) & 0xFFu) / 255.0f,
                        static_cast<float>((argb >> 8) & 0xFFu) / 255.0f,
                        static_cast<float>(argb & 0xFFu) / 255.0f,
                        static_cast<float>((argb >> 24) & 0xFFu) / 255.0f);
}

/// UTF-8 to UTF-16.
std::wstring wide(const std::string& s);

/// formatValue, ready to draw.
std::wstring num(double v, const char* unit = "");

/// The brushes and text formats of a frame, kept between calls.  Call forget() when the render
/// target was lost or changed.
struct StyleCache {
    Microsoft::WRL::ComPtr<IDWriteFactory> dw;
    std::map<uint32_t, Microsoft::WRL::ComPtr<ID2D1SolidColorBrush>> brushes;
    struct FmtKey {
        float size;
        int weight;
        bool operator<(const FmtKey& o) const {
            if (size != o.size) return size < o.size;
            return weight < o.weight;
        }
    };
    std::map<FmtKey, Microsoft::WRL::ComPtr<IDWriteTextFormat>> formats;

    void forget() {
        brushes.clear();
        formats.clear();
    }

    /// The solid brush of a colour, created on demand.  Null when it cannot be created.
    ID2D1SolidColorBrush* brush(ID2D1RenderTarget& rt, uint32_t argb);

    /// A text format; the alignments are the caller's choice through the draw helpers.
    IDWriteTextFormat* format(float size, DWRITE_FONT_WEIGHT weight);
};

/// The measured size of a string; w and h are set even when the measurement fails (a rough estimate).
void textSize(StyleCache& sc, const std::wstring& s, float size, DWRITE_FONT_WEIGHT weight, float& w, float& h);

/// Draws s with its top-left at (x, y).  When maxW is given and the text is wider, the font shrinks
/// (to 8 px at least) and, if it still does not fit, the text is shortened with an ellipsis, so it
/// is never cut off.  Colour via the cached brush.
void drawText(ID2D1RenderTarget& rt, StyleCache& sc, const std::wstring& s, float x, float y, uint32_t color,
              float size, float maxW, DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL);

/// The node name a wire sits at ("" when unknown): a node of a pin that lies on it, or - through
/// wire ends that touch other wires - a node a short hop away.  Used for the wire colours and the
/// status bar; the connection rules of schematic.h decide what is connected.
std::vector<std::string> wireNodes(const Editor& e, const Engine& g);

/// The largest |voltage| of the circuit, for the wire colours; 0 when there is none.
double circuitMaxVoltage(const Editor& e, const Engine& g);

/// Draws the drawing area: dot grid, wires, joints, parts, labels, selection and the overlays.
void drawCanvas(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e,
                const Engine& g);

/// Draws the scope panel: grid, curves, readouts and the value at the mouse.
void drawScopePanel(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e,
                    const Engine& g);

/// Draws the Bode plot panel.
void drawBodePanel(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e,
                   const BodeData& b);

}  // namespace ohm