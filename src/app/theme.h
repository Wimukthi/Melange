// src/app/theme.h - the colours (variables: settings.h applyTheme sets them to a scheme's), sizes and font sizes.  Own header.
#pragma once
#include <algorithm>
#include <cstdint>

namespace ohm {
namespace theme {

// Colours as 0xAARRGGBB.
inline uint32_t kBg = 0xFF14171Cu;
inline uint32_t kPanel = 0xFF1B1F26u;
inline uint32_t kLine = 0xFF2C323Cu;
inline uint32_t kText = 0xFFD7DCE4u;
inline uint32_t kDim = 0xFF8A93A2u;
inline uint32_t kAccent = 0xFF4CB4FFu;
inline uint32_t kError = 0xFFFF6B6Bu;
inline uint32_t kWarning = 0xFFFFC857u;

// The drawing, and the graphs.
inline uint32_t kCanvas = 0xFF14171Cu;
inline uint32_t kGrid = 0xFF2C323Cu;
inline uint32_t kPart = 0xFFD7DCE4u;
inline uint32_t kLabel = 0xFFD7DCE4u;
inline uint32_t kValue = 0xFF8A93A2u;
inline uint32_t kNet = 0xFF98CAF0u;
inline uint32_t kNote = 0xFF8A93A2u;
inline uint32_t kPlot = 0xFF14171Cu;
inline uint32_t kPlotGrid = 0xFF2C323Cu;
inline uint32_t kPlotAxis = 0xFF646C79u;
inline uint32_t kPlotText = 0xFF8A93A2u;
inline uint32_t kCursor = 0xFFD7DCE4u;

// Trace colours in probe order.
inline uint32_t kTraces[8] = {0xFFFFD24Au, 0xFF4CD7FFu, 0xFF7CFF8Au, 0xFFFF8AD8u,
                              0xFFFFA25Cu, 0xFFB49CFFu, 0xFFFF6B6Bu, 0xFF5EEAD4u};

// Wire colours: grey at 0 V, towards green (positive) and red (negative).
inline uint32_t kWireZero = 0xFF7A828Eu;
inline uint32_t kWirePos = 0xFF4ADE80u;
inline uint32_t kWireNeg = 0xFFF87171u;
inline uint32_t kWireIdle = 0xFF707A88u;   ///< a wire while the simulation is stopped
inline uint32_t kBus = 0xFF6C9BD2u;       ///< a bus
inline uint32_t kPort = 0xFFE0B36Bu;      ///< a port of a sheet
inline uint32_t kCurrentDot = 0xFFFDE68Au; ///< the moving dots that show the current

/// The trace colour of probe number i; the colours repeat after eight.
inline uint32_t traceColor(int i) { return kTraces[((i % 8) + 8) % 8]; }

/// Linear blend of two colours, t from 0 (a) to 1 (b).
inline uint32_t mix(uint32_t a, uint32_t b, double t) {
    t = std::clamp(t, 0.0, 1.0);
    auto ch = [](uint32_t c, int sh) { return static_cast<int>((c >> sh) & 0xFFu); };
    auto lerp = [&](int ca, int cb) {
        return static_cast<uint32_t>(static_cast<int>(static_cast<double>(ca) +
                                                      (static_cast<double>(cb) - ca) * t + 0.5));
    };
    return 0xFF000000u | (static_cast<uint32_t>(lerp(ch(a, 16), ch(b, 16))) << 16) |
           (static_cast<uint32_t>(lerp(ch(a, 8), ch(b, 8))) << 8) |
           static_cast<uint32_t>(lerp(ch(a, 0), ch(b, 0)));
}

/// The colour of a wire at voltage v: grey at 0 V, the full green or red at the largest voltage
/// in the circuit (vmax, in volts, always >= 0).
inline uint32_t wireColor(double v, double vmax) {
    if (vmax <= 0 || v != v) return kWireZero;
    const double t = std::min(1.0, std::abs(v) / vmax);
    return v >= 0 ? mix(kWireZero, kWirePos, t) : mix(kWireZero, kWireNeg, t);
}

/// How light a colour is, 0 to 1; whether the window's panels are dark; the strongest text on them.
inline double lightness(uint32_t c) { return (0.299 * ((c >> 16) & 0xFF) + 0.587 * ((c >> 8) & 0xFF) + 0.114 * (c & 0xFF)) / 255; }
inline bool dark() { return lightness(kPanel) < 0.5; }
inline uint32_t bright() { return dark() ? 0xFFFFFFFFu : 0xFF000000u; }

// Sizes in device-independent pixels.
inline constexpr float kToolbarH = 44;    ///< the toolbar on top
inline constexpr float kPaletteW = 150;   ///< the part palette on the left
inline constexpr float kPropsW = 240;     ///< the properties on the right
inline constexpr float kStatusH = 24;     ///< the status bar at the bottom
inline constexpr float kSplitterH = 6;    ///< the strip above the scope that resizes it
inline constexpr float kFieldRowH = 34;   ///< one row of the properties panel
inline constexpr float kScopeHeaderH = 20;
inline constexpr float kChannelBarH = 28;   // the scope's channel bar under the plot
inline constexpr float kMeasureRowH = 16;   // a row of the scope's measurement table, under the channel bar
inline constexpr float kBodeMarginL = 46, kBodeMarginR = 46, kBodeMarginT = 24, kBodeMarginB = 22;

/// The width of the scope readouts' column: 230, or 170 when the scope is narrower than 560.
inline float scopeReadoutWidth(float scopeW) { return scopeW < 560.0f ? 170.0f : 230.0f; }

// Font sizes.
inline constexpr float kFont = 13;
inline constexpr float kFontSmall = 11;
inline constexpr float kFontTiny = 10;
inline constexpr float kLabelFont = 11;  ///< part labels on the canvas

}  // namespace theme
}  // namespace ohm