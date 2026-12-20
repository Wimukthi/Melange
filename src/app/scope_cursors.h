// src/app/scope_cursors.h - what the scope's cursors read (ui_parts.h ScopeCursors): the times of the X lines from the
// trigger point, each channel's value at them, and the values of the Y lines on their channel; and the readout's lines.
// No Windows headers: the drawing is render_cursors.cpp, the mouse app_cursors.cpp.
#pragma once
#include <string>
#include <utility>
#include <vector>

#include "engine_channels.h"
#include "ui.h"

namespace ohm {

/// The value a curve shows at a position in divisions, interpolated between its slices.  NaN when it has none.
double valueAtDiv(const Curve& c, double xdiv);

/// The screen shown: its seconds per division, and where its time zero is in divisions from the left edge (the trigger
/// point; Roll mode: the right edge, the newest).  A paused scope: the window of the memory it shows.
void cursorTimeBase(const UiState& s, const Engine& g, double& perDiv, double& zeroDiv);

struct CursorReading {
    double t1 = 0, t2 = 0;                      ///< X1 and X2, seconds from time zero
    struct Row {
        std::string probe;
        int index = 0;                          ///< of the curve (its colour)
        double v1 = 0, v2 = 0;                  ///< its value at X1 and X2 (NaN off its data)
        const char* unit = "V";
    };
    std::vector<Row> rows;                      ///< every shown channel
    int source = -1;                            ///< the curve the Y lines read, -1 when none is shown
    double y1 = 0, y2 = 0;                      ///< the values at Y1 and Y2 on it
    const char* yunit = "V";
    std::string yprobe;                         ///< its probe
};

/// The curve the Y lines read: the cursors' source when it is shown, else the first shown curve; -1 for none.
int cursorSource(const ScopeCursors& c, const std::vector<Curve>& curves, const std::vector<Channel>& chans);

CursorReading cursorReading(const ScopeCursors& c, const std::vector<Curve>& curves, const std::vector<Channel>& chans,
                            const std::vector<TraceView>& views, double perDiv, double zeroDiv);

/// The readout, a line each: its text and the curve whose colour it takes (-1: the text colour).
std::vector<std::pair<std::string, int>> cursorLines(const ScopeCursors& c, const CursorReading& r);

}  // namespace ohm
