// src/app/ui.h - the state of the window and where everything is.  Shared by drawing, mouse handling and screenshots.
// All screen positions are in device-independent pixels (1/96 inch), origin at the top left of the window's client area.
#pragma once
#include <string>
#include <vector>
#include "editor.h"
#include "engine.h"
#include "engine_measure.h"
#include "settings.h"
#include "ui_parts.h"

struct ID2D1RenderTarget;

namespace ohm {

enum class Mode { Select, Wire, Place };
enum class Tab { Scope, Bode, Results, Messages };
enum class Act { None, Run, Restart, New, Open, Save, Undo, Redo, Fit, Select, Wire, PlaceKind, PlaceGround, PlaceProbe, Field, TabScope, TabBode, Slower, Faster, Pause, Splitter,
                 TabResults, RunAnalysis, CancelAnalysis, RemoveAnalysis, PickAnalysis,
                 ToggleTrace, ViewFit, ViewCursors, ViewLogX, ViewLogY, ViewPart, AddPane, RemovePane, ExportCsv, ViewProbe, AddMath, PlaceLabel, PlaceNote, Renumber,
                 Overview, DetachScope, DetachProps, TabMessages, PickMessage, ClearMessages, FindPart, EditSource, PickWave, CloseDialog, WireBus, PlacePort, PlaceSheet, MakeSheet, GoSheet, Settings, About, Dialog, PaletteGroup,
                 Channel, ChannelShow, RealMode, Trigger, Single, Measure, MeasureRemove, MeasureReset, Ghosts, PanelGrip, DetachPalette, ResetPanels, Cursors, Math };   ///< PickMessage: key: its row in messageList
/// Act::Channel: the scope channel of probe `key` (a click or right click: its menu; the wheel: volts/div); Act::ChannelShow: shows or hides it.

/// UiState::editPart while a setting of the chosen analysis is typed (above any part index).
inline constexpr int kAnalysisEdit = 1 << 20;
/// UiState::editPart while the expression of a new math trace is typed.
inline constexpr int kMathEdit = 1 << 21;
/// UiState::editPart while a setting is typed (editKey: its key).
inline constexpr int kSettingEdit = 1 << 22;

/// What a trace of a pane shows of its signal: the value, or of a complex (AC) signal its gain in dB, phase in
/// degrees, magnitude, real or imaginary part.
enum class YPart { Value, Db, Phase, Mag, Re, Im };

/// One pane of the waveform viewer: its traces share a y axis.
struct Pane {
    std::vector<std::string> signals;           ///< names in the run's Dataset, at most 8
    YPart part = YPart::Value;
    bool logY = false;
    bool autoY = true;                          ///< the y range fits what is shown; else y0..y1
    double y0 = 0, y1 = 1;
};

/// A trace computed from the run's signals (viewer.h addMath): the difference of two signals (a differential
/// probe, complex for AC) or an expression of them.  It becomes a signal of the run's Dataset, named `name`.
struct MathTrace {
    std::string name;
    std::string a, b;                           ///< a difference a - b of these signals, when a is not empty
    std::string expr;                           ///< else this expression (sim_expr.h syntax)
    YPart part = YPart::Value;                  ///< what the expression reads of a complex signal
};

/// The waveform viewer of the Results tab: panes stacked on one x axis, two cursors.  viewer.h does the work.
struct Viewer {
    long long run = 0;                          ///< the SimRun::id it is set up for; 0: none
    int analysis = -1;                          ///< that run's analysis
    std::vector<std::string> names;             ///< the run's signals, for the list; empty for a table
    bool complex = false;                       ///< AC data: each pane shows a YPart other than Value
    std::vector<Pane> panes;                    ///< empty: the run is shown as a table (or there is none)
    int active = 0;                             ///< the pane the signal list, Log Y and the part act on
    bool logX = false, autoX = true;            ///< autoX: the whole sweep; else x0..x1
    double x0 = 0, x1 = 1;
    bool cursors = false;
    double cursorA = 0, cursorB = 0;            ///< x values
    bool boxing = false;                        ///< a box zoom is being dragged, from (bx0, by0) to (bx1, by1)
    float bx0 = 0, by0 = 0, bx1 = 0, by1 = 0;
    int listTop = 0;                            ///< the first signal row shown in the list (the wheel scrolls it)
    bool probing = false;                       ///< clicks on the schematic add voltages and currents to the active pane
    std::vector<MathTrace> maths;               ///< added to every new run of the same analysis
};

struct UiState {
    float w = 1600, h = 1000;
    float scopeShare = 0.35f;                   ///< of the height below the toolbar, 0.15 to 0.7
    double zoom = 18;                           ///< pixels per grid unit, 4 to 80
    double originX = 0, originY = 0;            ///< screen position of grid point (0, 0)
    Mode mode = Mode::Select;
    Part::Type placeType = Part::Type::Component;
    std::string placeKind = "R";                ///< a TypeInfo name
    int placeRot = 0;
    std::string placeModel;                     ///< the library model or subcircuit the placed part takes ("" for none)
    int placePins = 5;                          ///< the pins of that subcircuit, for the ghost
    Finder finder;
    bool sourceOpen = false;                    ///< the waveform editor of the selected source (sourcePart) is open
    Tab tab = Tab::Scope;
    std::vector<LogEntry> checks;               ///< what is wrong with the circuit now
    std::vector<LogEntry> log;                  ///< what happened, oldest first, at most 500
    int logScroll = 0;                          ///< Messages tab: the first row shown
    float paletteScroll = 0;                    ///< pixels of the palette scrolled away at its top
    bool scopePaused = false;
    std::vector<Curve> held;                    ///< Normal trigger mode: the last triggered screen, shown until the next
    bool singleArmed = false;                   ///< Single mode: waiting for its edge ...
    double armedAt = 0;                         ///< ... one after this simulated time
    int trigDrag = 0;                           ///< a trigger marker dragged: 1 the level, 2 the position
    std::vector<ScopeMeasure> measures;         ///< the scope's measurements (saved with the file) ...
    std::vector<ScopeStats> measureStats;     ///< ... and their statistics, one each
    std::string measureSource;                  ///< the channel the Measure menu adds to
    double measureT0 = -1;                      ///< the screen whose measurements were last counted
    std::string chanDrag;                       ///< the probe whose trace marker is being dragged ("" for none) ...
    double chanDragPos = 0;                     ///< ... and the offset in divisions it has now (kept on release)
    std::vector<Curve> frozen;                  ///< what the paused scope shows: the window below of the memory
    ScopeCapture memory;                        ///< paused: everything the scope kept
    ScopeCursors cursors;                       ///< the scope's X and Y cursors
    ScopeMath math;                             ///< its math channel (saved with the file)
    double viewT0 = 0, viewSpan = 0;            ///< paused: the window shown (zoomed and panned with the mouse)
    float mouseX = -1, mouseY = -1;             ///< -1: not over the window
    bool wireStarted = false, wireHorizontalFirst = true, wireBus = false;   ///< wireBus: the wire tool draws buses
    Pt wireStart;
    bool boxing = false;                        ///< box selection in progress
    Vec boxA, boxB;
    int editPart = -1;                          ///< the field being typed into (the window shows an edit box there)
    std::string editKey;
    EditHelp edit;
    double still = 0;                           ///< seconds the mouse has rested (tips after kTipDelay)
    std::string message;                        ///< shown in the status bar, red when messageIsError
    bool messageIsError = false;
    double animation = 0;                       ///< seconds, for the moving current dots
    std::string fileName;                       ///< "" for an unnamed document
    int analysis = -1;                          ///< the analysis the Results tab shows
    bool analysesRunning = false;               ///< an analysis of the Simulate menu runs
    Viewer view;                                ///< the Results tab's plot of the shown run
    ContextMenu menu;
    Settings prefs;                             ///< what the person has set
    SettingsDialog settings;
    bool aboutOpen = false;
    UpdateState update;
    Docks docks;                                ///< where the palette, the scope and the properties are
    Surface dockDrag = Surface::Main;           ///< the panel whose window is dragged (Main: none) ...
    Dock dockTarget = Dock::Float;              ///< ... and the marker under the mouse (Float: none)
    Dock splitDrag = Dock::Float;               ///< the side whose splitter is dragged

    Vec toGrid(float x, float y) const { return {(x - originX) / zoom, (y - originY) / zoom}; }
    float sx(double gx) const { return static_cast<float>(originX + gx * zoom); }
    float sy(double gy) const { return static_cast<float>(originY + gy * zoom); }
};

struct Button {
    Rc r;
    Act act = Act::None;
    std::string kind;                           ///< PlaceKind: a TypeInfo name
    std::string key;                            ///< Field: the field's key; PickAnalysis: the analysis's index
    std::string label, shortcut, tip;
    bool on = false, enabled = true;
};

/// One run of an analysis of the document, newest last in App::runs.
struct SimRun {
    long long id = 0;               ///< 1, 2, 3 ... in the order they started
    int analysis = -1;              ///< its index in the document's analyses (-1 once that analysis was removed)
    std::string title;              ///< analysisSummary when it started
    Analysis::Type type = Analysis::Type::OP;
    bool running = true;
    bool cancelled = false;
    double progress = 0;            ///< 0 to 1 while it runs
    double seconds = 0;             ///< how long it took
    Dataset data;                   ///< when it worked
    std::string error;              ///< "" when it worked
};

/// What the properties panel edits: the one selected part, or - with the Results tab open and no part selected - the
/// chosen analysis.  Both -1: nothing.
struct PanelTarget { int part = -1, analysis = -1; };
PanelTarget panelTarget(const UiState& s, const Editor& e);
std::vector<Field> panelFields(const UiState& s, const Editor& e);   ///< the fields of the target, in panel order
/// The newest run of the chosen analysis, null when it has none.
const SimRun* shownRun(const UiState& s, const std::vector<SimRun>& runs);

struct UiLayout {
    Rc toolbar, palette, canvas, props, scope, status;
    Rc paletteList;                             ///< the palette below its header: its groups, scrolled
    float scopeHead = 0;                        ///< the scope's header: one row, two when it is narrow
    Rc fft;                                     ///< the FFT's pane above the plot (empty without)
    Rc plot;                                    ///< the 10 x 8 grid inside the scope panel, or the Bode plot, or the result
    Rc list;                                    ///< Results tab: the column of the document's analyses
    Rc signals;                                 ///< Results tab: the rows of the shown run's signals in that column
    std::vector<Button> buttons;                ///< every control of the window
    float paletteTotal = 0;                     ///< the height of the whole palette, which may not fit
};
/// The one place that decides positions.  Drawing and clicking both use it, so they always agree.
UiLayout layoutUi(const UiState& s, const Editor& e, const Engine& g);

/// Sets zoom and origin so that the whole circuit with its labels fills the canvas with a margin; an empty document: zoom 18, centred.
void fitView(UiState& s, const Editor& e, const Engine& g);

/// The node of every wire of the schematic in this netlist of it ("" when unknown).
std::vector<std::string> wireNodesOf(const Schematic& sch, const Netlist& net);

/// The message panel's rows: the checks of the circuit as it is now, then the log, newest first.
std::vector<LogEntry> messageList(const UiState& s);
/// What is wrong with the circuit now: the engine's error, the netlist's warnings (each once); nothing for an empty sheet.
std::vector<LogEntry> circuitChecks(const Schematic& doc, const Engine& g);
/// The id of the first part of the document that the text names ("R3 has an unconnected pin" names R3), "" for none.
std::string partNamed(const std::string& text, const Schematic& doc);

/// The window layout kept between runs (the window keeps it in Melange.ini): the main window's
/// place, the splitter, and each panel's window when it is detached.  Rectangles in screen pixels.
struct SavedLayout {
    struct Place {
        int x = 0, y = 0, w = 0, h = 0;
        bool valid() const { return w > 0 && h > 0; }
    };
    Place main;
    bool maximized = false;
    float scopeShare = 0.35f;
    Docks docks;
    Place places[3];                            ///< the last place of each panel's window (kPanels order), also while docked
};
std::string formatLayout(const SavedLayout& l);
bool parseLayout(const std::string& text, SavedLayout& l);   ///< false: not a layout of this program; l is then unchanged

/// Where the open context menu is: its box and one row per item (a separator's is thin), inside the window.
struct MenuGeom { Rc box; std::vector<Rc> rows; };
MenuGeom menuGeom(const UiState& s);
int menuItemAt(const UiState& s, float x, float y);   ///< the enabled item under (x, y), -1 for none
/// The menu of the sheet at grid point `at` in Select mode (app_menu.cpp): the selection's when `at` is on it, else the
/// empty sheet's.  canPlot: the Results tab shows a plot, so a net or a part can be added to it.
std::vector<MenuItem> sheetMenuItems(const Editor& e, Vec at, bool canPlot);
/// The next enabled item after `from` going `step` (+1 down, -1 up), wrapping; -1 when none is enabled.
int menuStep(const ContextMenu& m, int from, int step);

/// What the part search finds for a text: rows whose name or words hold every word of it, the best matches first.  With
/// `picker`, only the models (or subcircuits) that component can take.
std::vector<FinderRow> finderRows(const Library& lib, const Component* picker, const std::string& text, const std::vector<std::string>& sheets = {});
struct FinderGeom { Rc box, input, foot; std::vector<Rc> rows; int top = 0, capacity = 0; };   ///< rows: the ones shown, from row `top`
FinderGeom finderGeom(const UiState& s);
int finderRowAt(const UiState& s, float x, float y);   ///< -1 for none

/// The preview of a waveform: from t = 0 over the delay and two periods, or all of a pulse or of PWL points.
struct WavePreview {
    double t1 = 1e-3;
    std::vector<std::pair<double, double>> points;
    double min = 0, max = 0, mean = 0, rms = 0;   ///< over the time shown
};
WavePreview wavePreview(const Wave& w);
int sourcePart(const UiState& s, const Editor& e);   ///< the V or I the open waveform editor shows, -1 when it is not open
struct SourceGeom { int part = -1; Rc box, plot; std::vector<Button> buttons; };   ///< PickWave (key: the choice), Field, CloseDialog
SourceGeom sourceGeom(const UiState& s, const Editor& e);

/// The Settings dialog and the About dialog (settings_dialog.cpp).  Every button is an Act::Dialog; its kind says what
/// it does: "page", "scheme", "colour", "set" (a setting's row), "act", "close".
struct SettingsGeom {
    Rc box, page, list, square, hue, preview, text;
    std::vector<Button> buttons;
    std::vector<std::pair<Rc, std::string>> headings;
    int top = 0, total = 0, capacity = 0;       ///< the rows that scroll
};
SettingsGeom settingsGeom(const UiState& s);
SettingsGeom aboutGeom(const UiState& s);

/// The card beside the text box being typed into (edit_card.cpp).
struct EditCardGeom {
    Rc card, input, ok, cancel;
    float errorY = 0, hintY = 0, exampleY = 0, chipY = 0;
    std::vector<std::string> error, hint;       ///< lines
    std::vector<Rc> rows, chips;                ///< the examples, the names
};
EditCardGeom editCardGeom(const UiState& s);
bool onEditCard(const UiState& s, float x, float y);
Rc valueBox(const Rc& row);                     ///< where a property row's value is
EditHelp fieldHelp(const Field& f, const std::string& type, const Schematic& doc);   ///< type: as help_text.h fieldHint
EditHelp settingHelp(const std::string& key);
EditHelp mathHelp(const Viewer& v);
inline constexpr double kTipDelay = 0.45;

/// What the status bar says about the thing under the mouse ("R1  4.7kOhm   2.13 mA   10.0 V"), "" when nothing is there.
std::string describeHover(const UiState& s, const Editor& e, const Engine& g);

/// Draws one complete frame.  Keeps brushes, text formats and path geometries; call forget() when the render target was lost or changed.
class Renderer {
public:
    Renderer();
    ~Renderer();
    /// False: the render target is lost; the caller makes a new one and draws again.
    /// `surface`: what this target shows (the main window, or a detached panel's window, drawn shifted to its origin).
    /// `hold`: released once everything is drawn, before EndDraw waits for the display.
    bool draw(ID2D1RenderTarget& rt, const UiState& s, const UiLayout& l, const Editor& e, const Engine& g, const BodeData& bode,
              const std::vector<SimRun>& runs = {}, Surface surface = Surface::Main, Engine::Hold* hold = nullptr);
    void forget();
private:
    struct Impl;
    std::unique_ptr<Impl> p;
};

/// The command line "--screenshot" mode of SPEC.md.  Returns the exit code; messages go to stderr.  Never shows a window.
int runScreenshot(const std::vector<std::wstring>& args);

}  // namespace ohm
