// src/app/picture.h - a drawing as vector shapes: recorded from the same code that draws the window, then written as SVG
// or PDF, or printed.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "ui.h"

struct ID2D1RenderTarget;
struct HDC__;

namespace ohm {

struct UiState;
struct SimRun;
class Editor;
/// --screenshot of the Results tab (picture_run.cpp): runs the circuit's first analysis or the one `simulate` names ("ac",
/// "spectrum"; "ac:2": then the histogram of its third figure) and shows it.  False: there is none of that name.
bool pictureRun(UiState& ui, Editor& ed, std::string simulate, bool cursors, std::vector<SimRun>& runs);

struct StyleCache;

struct PicPt {
    float x = 0, y = 0;
};
/// One path, filled or stroked.  `ops` says what the points are: M and L take one, C (a cubic) takes three, Z none.
struct PicShape {
    std::string ops;
    std::vector<PicPt> pts;
    bool fill = true, evenOdd = false, roundCaps = false;
    uint32_t colour = 0xFF000000u;              ///< 0xAARRGGBB
    float width = 0;                            ///< of a stroke
    std::vector<float> dash;                    ///< lengths on and off; empty: a whole line
    bool clipped = false;
    Rc clip;
};
/// A text of the picture, whose letters are shapes too: a PDF carries it unseen, so that it can be searched and copied.
struct PicText {
    float x = 0, y = 0, size = 0;               ///< the baseline's start
    std::wstring text;
};
struct Picture {
    float w = 0, h = 0;                         ///< in device-independent pixels
    uint32_t background = 0xFFFFFFFFu;
    std::string title;
    std::vector<PicShape> shapes;
    std::vector<PicText> texts;
};

/// Runs `draw` with a render target that keeps what is drawn (record.cpp).  False when Direct2D cannot be had.
bool record(Picture& p, const std::function<void(ID2D1RenderTarget&, StyleCache&)>& draw);

/// The sheet shown, all of it; and what the panel below it shows: the scope, or the result of the chosen
/// analysis.  No shapes when there is nothing.  In the Paper scheme's colours, or the window's when the person has set
/// that (Settings::exportColours).
Picture circuitPicture(const UiState& s, const Editor& e, const Engine& g);
Picture plotPicture(const UiState& s, const Editor& e, const Engine& g, const std::vector<SimRun>& runs);

std::string pictureSvg(const Picture& p);
std::string picturePdf(const Picture& p);
/// "" when written; else what is wrong.  The path's ending says which kind: .svg or .pdf.
std::string writePicture(const Picture& p, const std::string& path);

/// Draws the picture on a device, its top left at (x, y), `scale` device pixels to one of its own (picture_gdi.cpp).
void paintPicture(HDC__* dc, const Picture& p, double x, double y, double scale);
/// Prints one page on a printer's device, as large as fits (at most twice its size); `output`: into this file, where the
/// printer makes files.  False when the printer refused.
bool printPicture(HDC__* dc, const Picture& p, const std::string& output = "");

}  // namespace ohm
