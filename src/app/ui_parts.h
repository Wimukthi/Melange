// src/app/ui_parts.h - the pieces of the window's state (ui.h UiState): menus, messages, the part search, the text box.
#pragma once
#include <string>
#include <vector>
#include "editor.h"
#include "engine.h"
#include "engine_channels.h"
#include "surfaces.h"

namespace ohm {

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
    int active = 0;                             ///< the pane + Add, Log Y and the part act on
    bool logX = false, autoX = true;            ///< autoX: the whole sweep; else x0..x1
    double x0 = 0, x1 = 1;
    bool cursors = false;
    double cursorA = 0, cursorB = 0;            ///< x values
    bool boxing = false;                        ///< a box zoom is being dragged, from (bx0, by0) to (bx1, by1)
    float bx0 = 0, by0 = 0, bx1 = 0, by1 = 0;
    bool probing = false;                       ///< schematic clicks add signals to the active pane
    std::vector<std::string> hidden;            ///< traces of the panes not drawn now (their boxes' dots); they keep place and colour
    std::vector<MathTrace> maths;               ///< added to every new run of the same analysis
};

/// The scope's cursors, as on a bench scope: two time lines (X1, X2) and two voltage lines (Y1, Y2) on one channel.
/// Not saved: they are a way of looking.
struct ScopeCursors {
    bool time = false, volts = false;           ///< which pair is shown
    double x1 = 3, x2 = 7;                      ///< divisions from the screen's left edge, 0 to 10
    double y1 = 2, y2 = -2;                     ///< divisions up from the middle line, -4 to 4
    std::string source;                         ///< the channel the voltage lines read ("" the first one shown)
    int drag = 0;                               ///< the line being dragged: 1 X1, 2 X2, 3 Y1, 4 Y2
};

/// The scope's afterglow: the screens shown lately, thinned, each fading out over the persistence the settings choose
/// (Settings::afterglow) behind the newest, as on an analog scope's phosphor.  Kept by glowTick (app_glow.cpp).
/// The chosen analysis's settings as last seen (app_analysis.cpp): once it has run, a change runs it again by itself.
/// spectrum: a transient run was started for Analyze > Spectrum, whose FFT follows when it is done.
struct AutoRun {
    int analysis = -1;
    size_t count = 0;
    std::string sig;
    bool spectrum = false;
};
/// What the properties panel says about the shown run (panel_info.cpp updateFacts): worked out once per run.
struct RunFacts {
    long long run = 0;                          ///< the SimRun::id; 0: none
    int analysis = -1;
    bool running = false, stale = false, failed = false, plots = false, spectrum = false, transient = false, stepped = false;
    bool random = false, histogram = false;     ///< builds of a Monte Carlo run; the histogram of one of their figures
    std::string error;
    std::vector<std::pair<std::string, std::string>> rows;
};
struct ScopeGlow {
    struct Screen {
        std::vector<Curve> curves;              ///< at most 500 slices each, x in divisions
        double at = 0;                          ///< glow clock when it was shown
    };
    std::vector<Screen> screens;                ///< oldest first
    double clock = 0;                           ///< seconds the scope has run unpaused
    double lastAnim = -1, lastTime = -1, perDiv = 0;   ///< the last tick's UiState::animation, circuit time, time base
};

/// A reference trace: a channel's screen saved to compare later ones with, as bench scopes' REF.  Kept while the program
/// runs, across circuits; drawn on its channel's present scale when that channel is there, else on the scale it had.
struct ScopeRef {
    std::string name;                           ///< "Ref A" .. "Ref D"
    std::string probe;                          ///< the channel it was saved from
    Curve curve;                                ///< x in divisions of perDiv
    double perDiv = 0;                          ///< seconds per division of the screen it came from
    Channel chan;                               ///< the channel's settings then ...
    TraceView view;                             ///< ... and its scale
    int colourOf = 0;                           ///< the curve index whose colour it takes
    bool shown = true;
};
inline constexpr size_t kMaxRefs = 4;

struct Rc {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool has(float x, float y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
    float w() const { return x1 - x0; }
    float h() const { return y1 - y0; }
};
/// A text of the bottom panel's control row (layout_frame.cpp).  tone: 0 dim, 1 plain, 2 good, 3 warning, 4 error, 5 accent.
struct Caption {
    Rc r;
    std::string text;
    int tone = 0;
    bool strong = false;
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
    Rc under;                                   ///< a list's box: the list is at least as wide and opens below or above it
    int top = 0;                                ///< the first item shown, of a list too long for its window
};

enum class Tab { Scope, Results = 2, Messages };   ///< 1 was the Bode tab, now the AC sweep in Results; saved layouts keep the numbers
inline constexpr unsigned tabBit(Tab t) { return 1u << static_cast<unsigned>(t); }

/// Where a panel is: on a side of the main window or in a window of its own (Float).  The palette and the properties
/// go left or right; the scope goes on any side.
/// Beside: only the second tabbed panel, sharing the scope's place (the right part of its strip; in its column, below it).
enum class Dock { Left, Right, Top, Bottom, Float, Beside };
struct PanelPlace {
    Dock side = Dock::Left;
    Dock home = Dock::Left;                     ///< the side it was last on: Dock (its button, closing its window) puts it back there
    float width = 240;                          ///< docked left or right; on top or below, the scope's height is UiState::scopeShare
    float fw = 300, fh = 600;                   ///< its window's client area while it floats
    int order = 0;                              ///< panels on one side: the lower first (higher up, or further left)
};
struct Docks {
    PanelPlace palette{Dock::Left, Dock::Left, 150, 220, 640, 0};
    PanelPlace scope{Dock::Bottom, Dock::Bottom, 520, 900, 420, 0};
    PanelPlace props{Dock::Right, Dock::Right, 240, 280, 640, 0};
    PanelPlace tabs{Dock::Beside, Dock::Beside, 460, 640, 460, 1};
    /// The second panel (Surface::Tabs): tabBit of each tab moved there, none while there is no such panel; tab2 the
    /// one it shows.  The Scope tab stays in the scope panel.  swapped: while the second panel is drawn or has the
    /// mouse, it plays the scope panel (swapPanels): the tabs, the active tab and the places of the two change over.
    unsigned moved = 0;
    Tab tab2 = Tab::Results;
    bool swapped = false;
    float besideShare = 0.45f;                  ///< docked beside the scope: its part of their width
    /// A tab being dragged (tab Scope: none; app_second.cpp): from which panel, where the mouse is, and what letting go
    /// does there: nothing, back into the scope panel, into the second panel, the second panel docked at side, or its
    /// own window; preview: where it would show.
    struct TabDrag {
        enum class To { None, Back, Join, Side, Window };
        Tab tab = Tab::Scope;
        bool fromSecond = false;
        float x = 0, y = 0;
        To to = To::None;
        Dock side = Dock::Float;
        Rc preview;
    } drag;
    PanelPlace& of(Surface s) { return s == Surface::Palette ? palette : s == Surface::Scope ? scope : s == Surface::Tabs ? tabs : props; }
    const PanelPlace& of(Surface s) const { return s == Surface::Palette ? palette : s == Surface::Scope ? scope : s == Surface::Tabs ? tabs : props; }
    bool present(Surface s) const { return s != Surface::Tabs || moved != 0; }
    bool floating(Surface s) const { return of(s).side == Dock::Float && present(s); }
};
const char* panelName(Surface s);               ///< "palette", "scope", "props", "tabs" (layout_dock.cpp)
const char* dockName(Dock d);                   ///< "left", "right", "top", "bottom", "float"
bool dockOf(const std::string& name, Dock& d);  ///< false: not a name of dockName
bool dockAllowed(Surface p, Dock d);
float minWidth(Surface p);                      ///< of the panel docked left or right

/// Where the panels and the drawing are in the main window.  A floating panel's rectangle is its window's (surfaceRect).
struct DockGeom {
    Rc palette, scope, props, tabs, canvas;
    struct Split { Dock side; Rc r; };          ///< the strip at a side's inner edge that resizes the panels there
    std::vector<Split> splits;
    Rc of(Surface p) const { return p == Surface::Palette ? palette : p == Surface::Scope ? scope : p == Surface::Props ? props : p == Surface::Tabs ? tabs : canvas; }
    Rc& slot(Surface p) { return p == Surface::Palette ? palette : p == Surface::Scope ? scope : p == Surface::Tabs ? tabs : props; }
};
struct UiState;
/// The area of a surface in the shared coordinates, and the surface a point lies on (layout_menu.cpp).
Rc surfaceRect(const UiState& s, Surface which);
Surface surfaceAt(const UiState& s, float x, float y);
DockGeom dockGeom(const UiState& s);
DockGeom dockGeomWith(const UiState& s, const Docks& d);   ///< as if the panels were as d says
/// The second panel plays the scope panel, or stops (swapping twice is no change); tabShown: in either panel.
void swapPanels(UiState& s);
bool tabShown(const UiState& s, Tab t);
struct UiLayout;
/// The second panel's drawing in the main window: enter() lets it play the scope panel and gives its layout, leave() ends it.
struct PanelPass {
    virtual UiLayout enter() = 0;
    virtual void leave() = 0;
protected:
    ~PanelPass() = default;
};
/// The App's notes on the second panel (app_second.cpp): whether the drag and the open menu began there; a tab pressed
/// (grip: dragged, it moves; Scope for none); and what waits for the swap to end: a panel's drag, a tab to move.
struct SecondBook {
    bool drag = false, menu = false, out = false;
    Tab grip = Tab::Scope, later = Tab::Scope;
    Surface tear = Surface::Main;
    float tx = 0, ty = 0;
};
/// The panel p is when the panels are not swapped (Scope and Tabs change over while they are).
Surface realPanel(const UiState& s, Surface p);
/// While panel p's window is dragged: a marker for each side it may go to, and where p would then be.
struct DockMarker { Dock side; Rc r, preview; };
/// with: the panels as these say instead (a tab dragged out: the second panel there before it is).
std::vector<DockMarker> dockMarkers(const UiState& s, Surface p, const Docks* with = nullptr);
Dock dockTargetAt(const UiState& s, Surface p, float x, float y, const Docks* with = nullptr);   ///< the marker there, or the strip along an edge; Float for none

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
/// FinderRow::type of the last row, which opens the component editor.
inline constexpr char kNewComponentRow[] = "new";
/// ... of a ready-made block; its model is the block's key (assist.h).
inline constexpr char kBlockRow[] = "block";
/// The part search (Ctrl+F), and with `part` (an id) the picker of that part's model.  The App keeps it.
struct Finder {
    bool open = false;
    std::string part, text;
    std::vector<FinderRow> rows;                ///< what the text finds
    int hot = -1, top = 0;                      ///< the highlighted row; the first one shown
};
/// An area of the examples (a folder) and how many of its circuits fit the text; the first is "All examples", group "".
struct GalleryArea {
    std::string group, name;
    int count = 0;
};
/// The examples browser (Ctrl+E).  The App keeps it; gallery.h says where all is.
struct Gallery {
    bool open = false, drag = false;            ///< drag: its scroll bar follows the mouse
    std::string group, text;                    ///< the area shown ("": all) and what is searched for
    std::vector<GalleryArea> areas;
    std::vector<int> found;                     ///< indices in examples()
    int hot = -1, top = 0;                      ///< the chosen card; the first row shown
};
/// An area of the parts explorer: a group of the library, or with `section` one of its sections.  Group "": all parts.
struct ExplorerArea {
    std::string group, section;
    int count = 0;                              ///< the parts in it that fit the text
};
struct ExplorerRow {
    FinderRow part;
    std::string group, section;
    double volts = 0, amps = 0;                 ///< the first of its description, of a range the most; 0: none
};
/// The parts explorer (Ctrl+L).  The App keeps it; explorer.h says what is in it and where all is.
struct Explorer {
    bool open = false, drag = false;            ///< drag: the scroll bar follows the mouse
    std::string group, section, text;
    int sort = 0;                               ///< by 1 name, 2 voltage, 3 current; negative: the largest first; 0: as in the library
    std::vector<ExplorerArea> areas;            ///< every group, and the sections of the chosen one
    std::vector<ExplorerRow> found;
    int hot = -1, top = 0, areaTop = 0;         ///< the chosen part; the first row and area shown
    std::vector<int> uses;                      ///< the examples() with the chosen part
};
/// The text box being typed into, and the card beside it that says what to type (edit_card.cpp).
struct EditHelp {
    struct Example { std::string text, meaning; };
    std::string title, hint, error;
    std::string live;                           ///< what the value typed so far would do in this circuit (assist.h)
    bool liveWrong = false;                     ///< ... and that would be a mistake
    std::vector<Example> examples;              ///< a click puts one into the box
    std::vector<std::string> names;             ///< Math: the signals; a click inserts one
    bool own = false;                           ///< the box is in the card (wide, with OK and Cancel), not in a row
    bool above = false;                         ///< the card goes above what was clicked
    bool entered = false;                       ///< ended with Enter, Tab or OK, not by a click elsewhere
    Rc anchor, input;                           ///< the row or button clicked; the box
};

}  // namespace ohm
