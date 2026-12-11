// src/app/ui.h - the state of the window and where everything is.  Shared by the drawing code, the mouse handling and the screenshots.
// All screen positions are in device-independent pixels (1/96 inch), origin at the top left of the window's client area.
#pragma once
#include <string>
#include <vector>
#include "editor.h"
#include "engine.h"
#include "settings.h"

struct ID2D1RenderTarget;

namespace ohm {

struct Rc {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool has(float x, float y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
    float w() const { return x1 - x0; }
    float h() const { return y1 - y0; }
};

enum class Mode { Select, Wire, Place };
enum class Tab { Scope, Bode, Results, Messages };
enum class Act { None, Run, Restart, New, Open, Save, Undo, Redo, Fit, Select, Wire, PlaceKind, PlaceGround, PlaceProbe, Field, TabScope, TabBode, Slower, Faster, Pause, Splitter,
                 TabResults, RunAnalysis, CancelAnalysis, RemoveAnalysis, PickAnalysis,
                 ToggleTrace, ViewFit, ViewCursors, ViewLogX, ViewLogY, ViewPart, AddPane, RemovePane, ExportCsv, ViewProbe, AddMath, PlaceLabel, PlaceNote, Renumber,
                 DetachScope, DetachProps, TabMessages, PickMessage, ClearMessages, FindPart, EditSource, PickWave, CloseDialog, WireBus, PlacePort, PlaceSheet, MakeSheet, GoSheet, Settings, About, Dialog };   ///< PickMessage: key is the row's index in messageList   ///< Detach*: the panel into its own window, or back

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

/// One entry of a context menu.  A separator has an empty label.
struct MenuItem {
    std::string label, shortcut;
    std::string cmd;                            ///< what App does when it is chosen (app_menu.cpp)
    bool enabled = true, checked = false;
};
/// The context menu open over the window: a right click on the sheet, a plot pane or a signal, or the menu key.
/// Drawn over everything in the window's theme; the App keeps it.
struct ContextMenu {
    bool open = false;
    float x = 0, y = 0;                         ///< where it was asked for; menuGeom keeps the box inside the window
    std::vector<MenuItem> items;
    int hot = -1;                               ///< the highlighted item: under the mouse or chosen with the arrow keys
    Vec at;                                     ///< sheet menus: the grid point clicked
    int pane = -1;                              ///< plot menus: the pane clicked
    double atX = 0;                             ///< plot menus: the x value clicked
};

/// The surfaces the picture is drawn on: the main window, and the scope panel and the properties panel when each is in a
/// window of its own.  All of them share one coordinate space: a detached panel lies far to the right of any main window
/// (at kScopeFloatX or kPropsFloatX, from y 0), so its window adds that offset to its mouse positions and draws shifted
/// back, and the layout, the clicks and the menus need nothing else.
enum class Surface { Main, Scope, Props };
inline constexpr float kScopeFloatX = 100000, kPropsFloatX = 200000;

/// One line of the message panel: an error, a warning or a note of a run, of reading a file or the library, or of the
/// checks of the circuit.  `source` says which ("Circuit", "Run", "File", "Library").
struct LogEntry {
    enum class Kind { Error, Warning, Info };
    Kind kind = Kind::Error;
    std::string source, text;
    bool operator==(const LogEntry&) const = default;
};

/// One thing the part search can find: a part type, a marker, or a library model or subcircuit (`model` then names it).
struct FinderRow {
    Part::Type what = Part::Type::Component;
    std::string type;                           ///< a TypeInfo name
    std::string model;
    int pins = 2;                               ///< a subcircuit's
    std::string label, detail, words;           ///< words: searched, not shown
};
/// The part search (Ctrl+F), and with `part` (an id) the picker of that part's model.  The App keeps it.
struct Finder {
    bool open = false;
    std::string part, text;
    std::vector<FinderRow> rows;                ///< what the text finds
    int hot = -1, top = 0;                      ///< the highlighted row; the first one shown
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
    std::vector<LogEntry> checks;               ///< what is wrong with the circuit now (the engine's error, the netlist's warnings)
    std::vector<LogEntry> log;                  ///< what happened, oldest first, at most 500
    int logScroll = 0;                          ///< Messages tab: the first row shown
    bool scopePaused = false;
    std::vector<Curve> frozen;                  ///< what the paused scope shows
    float mouseX = -1, mouseY = -1;             ///< -1: not over the window
    bool wireStarted = false, wireHorizontalFirst = true, wireBus = false;   ///< wireBus: the wire tool draws buses
    Pt wireStart;
    bool boxing = false;                        ///< box selection in progress
    Vec boxA, boxB;
    int editPart = -1;                          ///< the field being typed into (the window shows an edit box there)
    std::string editKey;
    std::string message;                        ///< shown in the status bar, red when messageIsError
    bool messageIsError = false;
    double animation = 0;                       ///< seconds, for the moving current dots
    std::string fileName;                       ///< "" for an unnamed document
    int analysis = -1;                          ///< the analysis of the document the Results tab shows and the panel edits
    bool analysesRunning = false;               ///< an analysis of the Simulate menu is running (the App keeps this current)
    Viewer view;                                ///< the Results tab's plot of the shown run (the App keeps it in step)
    ContextMenu menu;
    Settings prefs;                             ///< what the person has set
    SettingsDialog settings;
    bool aboutOpen = false;
    UpdateState update;
    bool scopeFloat = false, propsFloat = false;   ///< the panel is in a window of its own
    float scopeFW = 900, scopeFH = 420;            ///< the size of each such window's client area
    float propsFW = 280, propsFH = 640;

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
    Rc plot;                                    ///< the 10 x 8 grid inside the scope panel, or the Bode plot, or the result
    Rc list;                                    ///< Results tab: the column of the document's analyses
    Rc signals;                                 ///< Results tab: the rows of the shown run's signals in that column
    std::vector<Button> buttons;                ///< toolbar, palette (with symbols), property fields, scope controls and the splitter
};
/// The one place that decides positions.  Drawing and clicking both use it, so they always agree.
UiLayout layoutUi(const UiState& s, const Editor& e, const Engine& g);

/// Sets zoom and origin so that the whole circuit with its labels fills the canvas with a margin; an empty document: zoom 18, centred.
void fitView(UiState& s, const Editor& e, const Engine& g);

/// The node of every wire of the schematic in this netlist of it ("" when unknown).
std::vector<std::string> wireNodesOf(const Schematic& sch, const Netlist& net);

/// The area of a surface in the shared coordinates, and the surface a point lies on.
Rc surfaceRect(const UiState& s, Surface which);
Surface surfaceAt(const UiState& s, float x, float y);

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
    bool scopeFloat = false, propsFloat = false;
    Place scope, props;                         ///< the last place of each panel's window, also while docked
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

/// What the status bar says about the thing under the mouse ("R1  4.7kOhm   2.13 mA   10.0 V"), "" when nothing is there.
std::string describeHover(const UiState& s, const Editor& e, const Engine& g);

/// Draws one complete frame.  Keeps brushes, text formats and path geometries; call forget() when the render target was lost or changed.
class Renderer {
public:
    Renderer();
    ~Renderer();
    /// False: the render target is lost; the caller makes a new one and draws again.
    /// `surface`: what this target shows (the main window, or a detached panel's window, drawn shifted to its origin).
    bool draw(ID2D1RenderTarget& rt, const UiState& s, const UiLayout& l, const Editor& e, const Engine& g, const BodeData& bode,
              const std::vector<SimRun>& runs = {}, Surface surface = Surface::Main);
    void forget();
private:
    struct Impl;
    std::unique_ptr<Impl> p;
};

/// The command line "--screenshot" mode of SPEC.md.  Returns the exit code; messages go to stderr.  Never shows a window.
int runScreenshot(const std::vector<std::wstring>& args);

}  // namespace ohm
