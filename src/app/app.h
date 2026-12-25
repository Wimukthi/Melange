// src/app/app.h - all the program does with mouse, keys, menus and files, without a window (that passes events on).
#pragma once
#include <chrono>
#include <map>
#include <string>
#include <vector>
#include "../core/jobs.h"
#include "host.h"
#include "ui.h"

namespace ohm {

enum class MouseButton { Left, Right, Middle };
struct Mods { bool ctrl = false, shift = false, space = false; };   ///< space: the space bar is held down
enum class Cursor { Arrow, Cross, Hand, Move, SizeNS, SizeWE };

class App {
public:
    explicit App(Host& host);                   ///< starts with the "ce-amp" example, running, not dirty
    /// A line for the message panel's log (and, for an error, the status bar too).
    void note(LogEntry::Kind kind, const std::string& source, const std::string& text);
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    UiState ui;
    Editor ed;
    Engine eng;
    std::vector<SimRun> runs;                   ///< the runs of the Simulate menu, oldest first, at most 30
    UiLayout layout() const { return layoutUi(ui, ed, eng); }

    // Events.  Positions in device-independent pixels.  The window captures the mouse while a button is down.
    void resize(float w, float h);              ///< the first real size fits the view; later ones keep the canvas's middle
    void resizeSurface(Surface which, float w, float h);   ///< a detached panel's window has this client size now
    void detach(Surface which);                 ///< a panel into a window of its own, or back to its side (app_dock.cpp)
    void dock(Surface p, Dock side);            ///< a panel to a side, or into a window of its own
    void dockHover(Surface p, float x, float y);   ///< p's window dragged to (x, y): the markers
    void dockDrop();                            ///< let go: docked at the marker there, else it floats
    void mouseDown(MouseButton b, float x, float y, Mods m);
    void mouseMove(float x, float y, Mods m);
    void mouseUp(MouseButton b, float x, float y, Mods m);
    void doubleClick(float x, float y, Mods m); ///< instead of the second left mouseDown; its mouseUp follows
    void wheel(float x, float y, double notches, Mods m);   ///< > 0: away from the user
    void mouseLeave();
    void captureLost();                         ///< a drag in progress is cancelled
    /// A key went down.  Letters 'A'..'Z', digits, and the names below.  True when it was used.
    enum : int { kEscape = 27, kEnter = 13, kSpace = 32, kDelete = 127, kLeft = 256, kRight, kUp, kDown, kPlus, kMinus, kF5, kMenu, kBackspace, kTab, kDot };   ///< kMenu: also Shift+F10
    bool key(int k, Mods m, bool repeat);
    void character(unsigned c);                 ///< typed text (a UTF-16 unit): goes to the part search; '/' opens it
    void keyUp(int k);                          ///< Space pauses on release, unless it dragged
    void editTab(const std::string& text, int step);   ///< Tab in the edit box: to the next (-1: back)
    /// `stay` (Enter): the box stays open when the text cannot be used.
    void editDone(const std::string& text, bool stay = false);     ///< Enter, or the box lost the focus; bad text: a red message
    void editCancelled();
    void command(Act a);                        ///< a toolbar button or a menu entry; not for PlaceKind and Field

    // Files.
    // Every new document (also an example) goes to Select mode, fits the view and runs.
    void newFile();                             ///< asks about unsaved changes first, like the next two
    void openFile();
    void openExample(const std::string& key);
    bool load(const std::string& path);         ///< without asking; false and a message when unreadable
    bool save();                                ///< false: cancelled or failed; via a temporary file
    bool saveAs();
    /// The circuit as a SPICE netlist (spice.h writeSpice) with a .tran of the live simulation: its step, ten scope
    /// divisions, from the initial values.  False when cancelled or it failed (the status bar says why).
    bool exportNetlist();
    /// The sheet shown, or (plot) what the panel below it shows, as a PDF or SVG file; or on paper.  False when cancelled
    /// or it failed.
    bool exportPicture(bool plot);
    bool printPicture(bool plot);
    /// The Results tab's CSV button: what the waveform viewer shows (viewer.h viewerCsv).  False when cancelled or it failed.
    bool exportCsv();
    bool mayClose();                            ///< asks when there are unsaved changes; false: stay open

    // Analyses (the Simulate menu and the Results tab).  They run on the job pool; the window never waits for them.
    /// The first analysis of this type (added when there is none) is chosen, the Results tab opens, it starts.
    void simulate(Analysis::Type t);
    void runAnalysis(int i, bool live = false);   ///< starts analysis i of the document as it is now
    void stepPart(const std::string& id);   ///< the chosen analysis (or a new transient) over a part's values
    void infoPress(const std::string& key);
    void runSpectrum();                         ///< the FFT of the last transient run
    void analyzeMenu(float x, float y);         ///< the toolbar's Analyze menu
    void cancelAnalyses();                      ///< every running one; each ends as cancelled
    void openSettings(const std::string& page = "");   ///< at this page, or the one it was left at
    void openAbout();
    void openGallery(const std::string& area);  ///< app_gallery.cpp
    void redraw() { dirtyPicture_ = true; }
    const std::string& path() const { return path_; }   ///< the document's file, "" for none
    std::string title() const;                  ///< "amp.ohm - Melange", a dot first when changed

    /// Once per frame: simulates, moves the dots.  `wall` is clamped to 0.1 s.  True when the picture must be drawn again.
    bool tick(double wall);
    Cursor cursor() const;
    void waitForJobs();                         ///< waits for the running jobs and takes their results (tests, screenshots)
    const std::vector<Curve>& scopeCurves();    ///< what the scope shows now
    void setTrigger(const ScopeTrigger& t);     ///< into the engine (kept with the time base: saved with the file, not undone)
    bool triggerMarks(float& levelY, float& posX); ///< where the level and position markers are drawn; false without a signal
    int cursorAt(float x, float y) const;       ///< the scope cursor line within 5 px: 1 X1, 2 X2, 3 Y1, 4 Y2; 0 none
    void cursorMenu(float x, float y);
    void mathMenu(float x, float y, const std::string& page);   ///< page "", "a", "b" or "win" (app_math.cpp)
    void mathCommand(const std::string& cmd);   ///< "math:op|fft", "math:a|P1", "math:win|5", "math:log", "math:page|a"
    void xyMenu(float x, float y, const std::string& page);     ///< page "", "x" or "y" (app_math.cpp)
    void xyCommand(const std::string& cmd);     ///< "xy:on", "xy:off", "xy:x|P1", "xy:y|P2", "xy:swap|P1|P2", "xy:page|x"
    bool saveRef(const std::string& probe);     ///< the channel's screen as the next free Ref A..D (app_refs.cpp)
    void refMenu(float x, float y);
    void refCommand(const std::string& cmd);    ///< "ref:save|P1", "ref:show|Ref A", "ref:clear|" (all)
    void glowMenu(float x, float y);            ///< app_glow.cpp
    UiLayout enterSecond();                     ///< the second panel plays the scope one (app_second.cpp); leaveSecond ends it
    void leaveSecond();
    void moveTab(Tab t, bool out);              ///< out: into the second panel (made when there is none); else back
    void showTab(Tab t);                        ///< in the panel that has it
    void tabMenu(Tab t, float x, float y);
    void glowCommand(const std::string& cmd);   ///< "glow:set|2", "glow:clear"
    void mathPress(const Button& b);            ///< Act::Math (header button, math box, its dot: key "off"); Act::Cursors
    void cursorCommand(const std::string& cmd); ///< a menu item "cur:time", "cur:volts", "cur:src|P1", "cur:home", "cur:off"

private:
    friend class SecondGuard;
    friend struct FrameDesk;
    Host& host_;
    SecondBook second_;
    void dragLater(Surface p, float gx, float gy);
    void tabTravelled();
    enum class DragKind { None, Maybe, Move, Box, Pan, Splitter, Probe, Channel, TrigLevel, TrigPos, ScopePan, ScopeCursor, Grip, ViewMaybe, ViewBox, ViewPan, ViewCursor } drag_ = DragKind::None;
    MouseButton dragButton_ = MouseButton::Left;
    float downX_ = 0, downY_ = 0;               ///< the press
    double panX_ = 0, panY_ = 0;                ///< the origin at that time
    Pt lastMove_;
    bool boxAdd_ = false, spacePanned_ = false, sized_ = false, dirtyPicture_ = true;
    bool spaceDown_ = false, wasSelected_ = false;  ///< wasSelected_: the part under the press was selected before it
    bool wantRun_ = true;                       ///< what the user chose with Run and Stop; an error does not change it
    double wheelRest_ = 0;                      ///< fractions of a notch from high-resolution wheels
    Pt clipCentre_;                             ///< the middle of what was copied
    std::map<std::string, Component> known_;    ///< the values the engine has
    void restartEngine();
    std::string seenPrefix_;                    ///< the sheet the engine speaks of
    void sheetShown();
    void goSheet(const std::vector<std::string>& ids);   ///< shows that sheet (Editor::show)
    void wireTo(Vec at);                        ///< a click of the wire tool
    int seenStructure_ = -1, seenValue_ = -1;   ///< the revisions the engine knows
    int circuit_ = 0;                           ///< counts the circuit's changes: an AC sweep shown follows them
    std::string path_, name_;                   ///< the file ("" for none) and the name to show
    void sync();                                ///< after each change: restart or update() the engine; ui.message
    Picture pictureOf(bool plot);               ///< no shapes, and a message, when there is nothing (app_export.cpp)
    std::string baseName() const;               ///< the document's name without ".ohm"
    bool askFirst();                            ///< unsaved changes: true when it is fine to go on
    void setDocument(Schematic s, const std::string& path, const std::string& name);
    void startEdit(int part, const std::string& key);
    void startMath();
    void openEdit(int part, const std::string& key, const Rc& at, const std::string& text, EditHelp help);   ///< app_edit.cpp
    bool editTake(int part, const std::string& key, const std::string& text);
    bool cardPress(MouseButton b, float x, float y);   ///< true: the press was on the edit box's card
    void press(const Button& b, float x, float y);
    void say(const std::string& text, bool error);
    void refreshChecks();                       ///< ui.checks in step with the engine (app_log.cpp)
    void showMessage(int row);                  ///< a message's row clicked: the part it names, selected and in view
    void followCircuit();                       ///< a new AC sweep when the circuit changed since the one shown
    void replaceFollowed(int i);                ///< its result takes the place of the one before
    bool takeRuns();                            ///< progress and the results of the analyses into runs; true when one changed
    void analysisCommand(Act a);                ///< TabResults, RunAnalysis, CancelAnalysis, RemoveAnalysis
    void pressField(const std::string& key);    ///< a properties row clicked: a choice steps, else typed
    // The waveform viewer (app_view.cpp).  Each returns true when the event was the viewer's.
    void syncView();                            ///< ui.view in step with the shown run
    void viewCommand(Act a, const std::string& key);
    bool viewDown(MouseButton b, float x, float y, Mods m);
    void viewMove(float x, float y);
    void viewUp(MouseButton b, float x, float y);
    bool viewWheel(float x, float y, double notches, Mods m);
    bool viewDouble(float x, float y);
    // The scope's channels (app_scope.cpp).  The bool ones: true when the event was theirs.
    double shownVdiv(const std::string& probe); ///< its trace's volts/div now
    bool setChannel(const std::string& probe, const std::string& key, const std::string& text);   ///< a probe's channel field, any sheet
    void channelPress(const Button& b);         ///< Act::Channel opens its menu, Act::ChannelShow shows or hides it
    void channelMenu(const std::string& probe, float x, float y);
    void channelCommand(const std::string& cmd);   ///< a menu item "ch:ID|key|text"
    std::string markerAt(float x, float y, double& pos);   ///< the trace marker there, "" for none
    bool scopeDown(MouseButton b, float x, float y);
    void scopeMove(float y);
    void scopeUp();
    bool scopeDouble(float x, float y);
    bool scopeWheel(float x, float y, int steps);
    // The trigger (app_trigger.cpp).
    void scopeTick();                           ///< after each advance: Normal keeps the triggered screen, Single freezes
    void triggerMenu(float x, float y);
    void triggerCommand(const std::string& cmd);   ///< a menu item "trig:key|value"
    void armSingle();
    bool triggerDown(MouseButton b, float x, float y);
    void triggerMove(float x, float y);
    bool triggerDouble(float x, float y);
    bool cursorDown(MouseButton b, float x, float y);   // the scope's cursors (app_cursors.cpp)
    void cursorMove(float x, float y);
    // A paused scope's memory (app_memory.cpp).
    void setView(double t0, double span);       ///< the window of the memory shown
    bool memoryWheel(float x, float y, int steps);
    bool memoryDown(MouseButton b, float x, float y);
    void memoryMove(float x);
    bool scopeDragMove(float x, float y);       ///< a channel or trigger marker or the memory dragged: true when one was
    bool scopeDragUp();
    bool memoryDouble(float x, float y);
    float panFromX_ = 0;
    double panFromT_ = 0;
    std::vector<Curve> curves_;                 ///< scopeCurves' copy while running
    double chanFrom_ = 0;                       ///< the marker's position when its drag started
    Viewer viewFrom_;                           ///< the view when a pan started
    int viewPane_ = -1, viewCursor_ = 0;        ///< the pane of the drag; the cursor dragged (1 A, 2 B)
    void splitTo(float x, float y);             ///< the panels (app_dock.cpp)
    void gripTravelled();
    void panelCommand(Act a);                   ///< Detach*, ResetPanels
    bool viewSpace_ = false;                    ///< the space bar was down at the press: a left drag pans
    // Probing the schematic for the viewer (app_probe.cpp).
    bool probeDown(float x, float y);           ///< true: a probe press on the canvas (probe mode in the Results tab)
    void probeUp(float x, float y);             ///< a click adds a voltage or current, a drag a difference
    void addMathTrace(const MathTrace& m);      ///< into the run shown and the active pane; a red message when it cannot be
    std::string probeFrom_;                     ///< the voltage signal under the press ("" for none)
    /// Adds the voltage of `node` or the current of `part` of the run shown (or the signal `add`) to the active pane (app_probe.cpp).
    void addProbed(const std::string& node, const std::string& part, const Netlist& net, const Dataset& d, std::string add = "");
    void plotAt(Vec g);                         ///< what a probe click at g adds
    // Context menus (app_menu.cpp).
    void openMenu(float x, float y);            ///< the menu of what is at (x, y), when it has one
    bool menuDown(MouseButton b, float x, float y);   ///< true: the press was the menu's
    void runMenu(int item);                     ///< closes the menu, then does the item
    void sheetMenu(float x, float y);
    void plotMenu(float x, float y, int pane);
    // The part search and the waveform editor (app_finder.cpp).
    bool dialogOpen() const;
    void closeDialogs();
    void openFinder(int part);                  ///< -1: the part search; a part: the picker of its model
    int finderPart() const;
    void findAgain();
    void showHot();
    void finderTake(int row);                   ///< places it, or gives the part that model
    // The Settings and About dialogs (app_settings.cpp).
    void settingsApplied(bool tell);
    void chooseColour(const std::string& key);
    void dragColour(float x, float y);
    bool colourDragged();                       ///< a button went up: true when a colour was being dragged
    void editSetting(const Button& b);
    void settingTyped(const std::string& key, const std::string& text);
    void settingsPress(MouseButton b, float x, float y);
    void settingsWheel(float x, float y, int steps);
    void openSource();                          ///< the waveform editor of the selected source
    bool dialogKey(int k, Mods m);
    void dialogDown(MouseButton b, float x, float y);
    void dialogWheel(float x, float y, double notches);
    bool editPartAt(float x, float y);          ///< a double click: the dialog of the part there; false when it has none
    bool swallowDouble_ = false;
    bool menuPress_ = false;                    ///< a button went down inside the open menu
    long long nextRunId_ = 0;
    struct RunJob {
        Job<Dataset> job;
        std::chrono::steady_clock::time_point start;
    };
    std::vector<RunJob> runJobs_;               ///< one per entry of runs
    JobPool jobs_{ 2 };                         ///< last member: destroyed first, its jobs cancelled and waited for
};

/// The program whose file this is, by the end of its name: "KiCad", "LTspice", "SPICE" (a netlist); "" for none that Open
/// imports.
std::string importedFrom(const std::string& path);
struct KicadImport;
KicadImport importFile(const std::string& path, const Library& lib);   ///< throws CircuitError

}  // namespace ohm
