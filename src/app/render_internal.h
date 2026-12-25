// src/app/render_internal.h - the brushes, text formats and helpers shared by the renderer files.
// Own header.
#pragma once
#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <cmath>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include "symbols.h"
#include "editor.h"
#include "engine.h"
#include "theme.h"
#include "ui.h"

namespace ohm {

struct ScopeTraces;                             // scope_math.h
struct PageItem;                                // page.h

/// 0xAARRGGBB as a D2D1 colour.
inline D2D1_COLOR_F colorF(uint32_t argb) {
    return D2D1::ColorF(static_cast<float>((argb >> 16) & 0xFFu) / 255.0f,
                        static_cast<float>((argb >> 8) & 0xFFu) / 255.0f,
                        static_cast<float>(argb & 0xFFu) / 255.0f,
                        static_cast<float>((argb >> 24) & 0xFFu) / 255.0f);
}

/// UTF-8 to UTF-16.
std::wstring wide(const std::string& s);
/// As a text's weight: normal, in letters all as wide (SPICE text).
inline constexpr DWRITE_FONT_WEIGHT kFixedWidth = static_cast<DWRITE_FONT_WEIGHT>(399);
/// UTF-16 to UTF-8 (layout_hover.cpp).
std::string narrow(const std::wstring& s);

/// formatValue with a space between number and unit and the proper signs: "1.5 kΩ", "100 µF".
std::wstring num(double v, const char* unit = "");

/// The value shown beside a part's id, empty when the id alone is enough: R, C, L their value;
/// V, I their DC offset or "amplitude frequency"; Switch "open" or "closed".
std::wstring prettyField(const Field& f);   ///< a field's text and unit as shown: "68 kΩ"
std::wstring mainValue(const Component& c);

/// The measured voltage or current to show: 0 when it is below the noise floor (1e-9 V, 1e-12 A).
inline double showV(double v) { return std::abs(v) < 1e-9 ? 0.0 : v; }
inline double showA(double v) { return std::abs(v) < 1e-12 ? 0.0 : v; }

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

    /// A laid-out text and its size.  Laying out is the expensive part of drawing text, and most
    /// texts are the same in every frame.
    struct Text {
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
        float w = 0, h = 0;
    };
    std::map<std::tuple<std::wstring, float, int>, Text> texts;
    std::map<std::string, Microsoft::WRL::ComPtr<ID2D1Bitmap>> pictures;   ///< render_gallery.cpp: by key ...
    uint32_t pictureLook = 0;                   ///< ... for these colours and size
    float pictureW = 0, pictureH = 0;
    static constexpr size_t kMaxTexts = 2000;  ///< changing numbers add new texts: start again when full

    void forget() {
        brushes.clear();
        formats.clear();
        texts.clear();
        pictures.clear();
    }

    /// The laid-out text, made on demand.  The layout is null when it cannot be made; the size is then an estimate.
    Text text(const std::wstring& s, float size, DWRITE_FONT_WEIGHT weight);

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
/// Draws s centred inside r, shrunk or shortened to fit its width.
void drawCentered(ID2D1RenderTarget& rt, StyleCache& sc, const std::wstring& s, Rc r, uint32_t color, float size,
                  DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL);

/// The node name a wire sits at ("" when unknown): a node of a pin that lies on it, or - through
/// wire ends that touch other wires - a node a short hop away.  Used for the wire colours and the
/// status bar; the connection rules of schematic.h decide what is connected.
std::vector<std::string> wireNodes(const Editor& e, const Engine& g);

/// The scale of the wire colours: the largest |offset| + |amplitude| of the V sources (|offset|
/// for DC), at least 1 V without any V source, and the largest present node voltage.
double circuitMaxVoltage(const Editor& e, const Engine& g);

/// Draws the drawing area: dot grid, wires, joints, parts, labels, selection and the overlays.
void drawCanvas(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e,
                const Engine& g);

/// Draws the scope panel: grid, curves, readouts and the value at the mouse.
void drawScopePanel(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e,
                    const Engine& g);

/// Draws the Results tab (render_results.cpp).
void drawResultsPanel(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e,
                      const std::vector<SimRun>& runs);
void drawResultTable(ID2D1RenderTarget& rt, StyleCache& sc, const Rc& r, const Dataset& d);   ///< one without a sweep
/// The frame of the bottom panel (layout_frame.cpp, render_frame.cpp): its tabs, controls, plot and trace boxes; the
/// name of each analysis's tab; the boxes under an analysis's plot, a colour's index each; + Add after them.
void layoutFrame(UiLayout& l, const UiState& s, const Editor& e, const Engine& g);
std::vector<std::string> analysisTabs(const Schematic& doc);
struct TraceBox { std::string name; int index = 0; bool shown = true; };
std::vector<TraceBox> traceBoxes(const Viewer& v);
inline constexpr float kAddBoxW = 62;
/// + Add's menu in the view shown (run: its run); what: "", "current" or "signals", from that name on (app_frame.cpp).
std::vector<MenuItem> addItems(const UiState& ui, const Editor& ed, const SimRun* run, const std::string& what, size_t from);
void addBox(UiLayout& l, float x, float y0, float y1);
bool isTabButton(const Button& b);
void drawTab(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover);
void drawAddBox(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover);
void drawCaptions(ID2D1RenderTarget& rt, StyleCache& sc, const UiLayout& l);
void drawTraceBoxes(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l);
void drawNoAnalyses(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Rc& r);
/// Draws the waveform viewer inside the plot area (render_viewer.cpp).
/// The builds of a run within the tolerances (render_spread.cpp): the band of a trace; the line under the legend; the
/// readout's rows at the cursors (gives the y below them); a histogram's bars; how many samples lie between a and b;
/// the table of single values.
void drawBand(ID2D1RenderTarget& rt, StyleCache& sc, const Dataset& d, const std::string& signal, YPart part, const struct Axis& ax, const Axis& ay, uint32_t colour);
void drawSpreadLine(ID2D1RenderTarget& rt, StyleCache& sc, const Dataset& d, const Rc& r);
float drawSpreadAt(ID2D1RenderTarget& rt, StyleCache& sc, const Dataset& d, const std::string& signal, YPart part, const Viewer& v, float x, float y, float w);
void drawBars(ID2D1RenderTarget& rt, StyleCache& sc, const Dataset& d, const Rc& r, const Axis& ax, const Axis& ay, uint32_t colour);
std::wstring samplesBetween(const Dataset& d, double a, double b);
void drawSpreadTable(ID2D1RenderTarget& rt, StyleCache& sc, const Rc& r, const Dataset& d);
void drawViewer(ID2D1RenderTarget& rt, StyleCache& sc, const Viewer& v, const Rc& plot, const Dataset& d, float width);

/// The Messages tab (layout_messages.cpp, render_messages.cpp): its rows as PickMessage buttons (kind: "error",
/// "warning" or "info"; shortcut: the source; tip: what a click does), the panel's text, one row.
void layoutMessages(UiLayout& l, const UiState& s, const Editor& e);
/// The scope's channel bar below l.plot (layout_scope.cpp): an Act::ChannelShow dot and an Act::Channel box per probe.
struct Channel;
struct TraceView;
/// The trigger's markers and state on the scope (render_trigger.cpp); the channels and views are the curves'.
void drawTrigger(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Engine& g, const ScopeState& st,
                 const std::vector<Curve>& curves, const std::vector<Channel>& chans, const std::vector<TraceView>& views);
/// The scope's cursors: their dashed lines with a tab each, and the readout at the plot's top left (render_cursors.cpp).
void drawCursors(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Engine& g,
                 const std::vector<Curve>& curves, const std::vector<Channel>& chans, const std::vector<TraceView>& views);
/// The math channel's box in the channel bar (render_math.cpp), and the FFT's pane (UiLayout::fft) of the probes' curves.
void drawMathBoxes(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e,
                 const std::vector<Curve>& curves, const std::vector<Channel>& chans, const std::vector<TraceView>& views);
void drawSpectra(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e,
                  const std::vector<Curve>& curves, const std::vector<Channel>& chans, double perDiv);
/// XY mode in the plot (render_xy.cpp): the y channel against the x channel on their own scales, the readout of the
/// two, and the values at the mouse.
void drawXY(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const std::vector<Curve>& curves,
            const std::vector<Channel>& chans, const std::vector<TraceView>& views);
/// The colour of the scope's curve k: its trace colour; a reference's near white, tinted by its channel's (render_cursors.cpp).
/// drawRefBoxes: each reference's box in the channel bar (render_math.cpp).
uint32_t curveColour(const std::vector<Channel>& chans, size_t k);
void drawRefBoxes(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const std::vector<Curve>& curves,
                  const std::vector<Channel>& chans, const std::vector<TraceView>& views);
/// The scope's table of values under the channel bar (render_table.cpp).
void drawValues(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Engine& g, const Editor& e, const ScopeTraces& all);
void layoutChannels(UiLayout& l, const UiState& s, const Editor& e);
/// The live view's tools in order of use, each with its width in r (layout_scope.cpp); More's menu lists the rest.
std::vector<Button> scopeTools(const UiState& s, const Editor& e);
void drawMessagesPanel(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l);
void drawMessageRow(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover);

/// Draws a net label's tag (its pin at x, y, pointing as rot says, the name inside) or a note's text (from x, y), `zoom`
/// pixels a grid unit (render_marks.cpp).
void drawAnnotation(ID2D1RenderTarget& rt, StyleCache& sc, Part::Type type, const std::string& text, float x, float y, int rot,
                    double zoom, uint32_t color);

/// The moving dots of the current through the two-terminal parts of a running simulation (render_marks.cpp).
void drawCurrentDots(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Schematic& sch, const Engine& g);

/// Docking (render_dock.cpp): a docked panel's background with its edge lines, the palette's header, the six dots of
/// a panel's grip, and the drop markers with the place under the mouse while a panel's window is dragged.
void drawPanelBack(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Rc& r, Surface p);
void drawPaletteHead(ID2D1RenderTarget& rt, StyleCache& sc, const UiLayout& l);
void drawGrip(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover);
void drawDockMarkers(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s);   ///< and a dragged tab
void drawSplitIcons(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Rc* within);
std::wstring tabDragHint(const UiState& s);
/// The properties panel's title, or the help when nothing is selected (render_props.cpp).
/// The right panel's page of settings (render_page.cpp).
void drawPage(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e, const Engine& g);
void drawPageItems(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Editor& e, const std::vector<PageItem>& items);
void drawPropsText(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e, const Engine& g);
/// A row of the overview (overview.h): a check (b.on; b.kind "e" an error, "w" a warning: a dot of its colour), a probe with its
/// reading (b.shortcut) at the right, or an analysis.
void drawOverviewRow(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover);

/// A port's tag, and the block of a sheet with its pins' names (render_marks.cpp).
void drawPort(ID2D1RenderTarget& rt, StyleCache& sc, const std::string& text, float x, float y, int rot, double zoom, uint32_t color);
void drawBlock(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Part& block, uint32_t color, float width);
/// The names of a microcontroller's pins, inside its box (render_marks.cpp).
/// Real mode: a part's stress (render_stress.cpp); called below the symbol (over = false) and above it (true).
void drawStress(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Part& q, const PartStress& st, bool over);
void drawPinTexts(ID2D1RenderTarget& rt, StyleCache& sc, const ChipDrawing& d, float cx, float cy, double scale, int rot);   ///< a chip's own drawing: its pins' labels and numbers
void drawChipNames(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Part& chip);
/// The wires, the buses and the dots where they join (render_wires.cpp).
void drawWires(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Editor& e, const Engine& g);

/// One row of the properties panel (render.cpp), the part search and the waveform editor (render_finder.cpp), the icon of
/// a toolbar button in the 16 x 16 box at x, y (render_icons.cpp).
void drawFieldRow(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, const Editor& e, const UiState& s, bool hover);
void drawDialogButton(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover);
void drawComponentForm(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s);
void drawFinder(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s);
void drawSource(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Editor& e);
void drawIcon(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, float x, float y, uint32_t color);

/// The box of a dialog over the window, which darkens behind it by `shade` (render_finder.cpp); the Settings and About
/// dialogs (render_settings.cpp).
void dialogBox(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Rc& b, uint32_t shade);
void drawSettings(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s);
void drawAbout(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s);

/// A box with a value: typed into, chosen from a list, opening a dialog, or being typed into now (render_help.cpp).
enum class BoxLook { Text, Choice, Dialog, Editing };
uint32_t boxColour();                           ///< the background of a text box
void drawValueBox(ID2D1RenderTarget& rt, StyleCache& sc, const Rc& r, const std::wstring& value, BoxLook look, bool hover);
/// The card beside the text box being typed into; the tip of the button under the mouse; what the tool in hand does;
/// how to start, on an empty sheet (render_help.cpp).
void drawEditCard(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s);
void drawTip(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, Surface surface);
/// An LED (led.h): its arrows, and with the circuit's engine its light, the colour of its triangle and a glow around it
/// that is drawn at once, below the symbol (render_light.cpp).  Nothing for other parts.
void lightUp(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Part& q, const Library& lib, const Engine* g, SymbolSpec& d);
/// The symbol of a part of the document where it is (render_assist.cpp); the caller gives it its ink.
SymbolSpec partSymbol(const UiState& s, const Part& q);
/// The drawing assistant: marks, light bulbs, ghosts and its card.
void drawAssist(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Editor& e);
void drawToolHint(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Rc& canvas);
void drawStart(ID2D1RenderTarget& rt, StyleCache& sc, const Rc& canvas, const Editor& e);

/// The open context menu, over everything (render_menu.cpp).
void drawMenu(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s);


}  // namespace ohm