// src/app/app_internal.h - helpers shared by the controller files.  App itself is a fixed
// contract (app.h), so this holds the small pieces more than one of them needs.  Own header.
#pragma once
#include "app.h"
#include "gallery.h"

#include <cmath>
#include <filesystem>
#include <string>

namespace ohm {

/// How far a press must travel (in pixels) before it becomes a move, so that a click never
/// moves anything.
inline constexpr float kTravelPx = 4.0f;

/// The grid point a position snaps to.
inline Pt snapPt(Vec v) {
    return Pt{static_cast<int>(std::lround(v.x)), static_cast<int>(std::lround(v.y))};
}

/// The 1-2-5 time base ladder from 100 ns to 1 s per division; steps > 0 goes slower.
double stepTimeBase(double v, int steps);

/// Pause or resume the scope; the caller asks for a new picture.
// The scope's measurements (app_measure.cpp).
std::string measureSource(const App& a);                     ///< the channel the Measure menu adds to (the first probe by default)
void measureMenu(App& a, float x, float y, const std::string& page);   ///< page "", "amp", "time" or "two"
void measureCommand(App& a, const std::string& cmd);         ///< a menu item or button "meas:..."
void setMeasures(App& a, const std::vector<ScopeMeasure>& m); ///< a document's, statistics cleared
void stressTick(App& a);                                     ///< Real mode: messages for parts over their rating or burnt (app_stress.cpp)
bool replaceBurnt(App& a, const std::string& id);            ///< a new part for a burnt one; false when it is not burnt
std::string stressText(const PartStress& s);                 ///< "0.9 W where it is rated 250 mW"
/// The afterglow: keeps the screen shown when it is new, drops the faded ones (app_glow.cpp).
void glowTick(App& a);
/// For one mouse event: the second tabbed panel plays the scope panel when the event is its (app_second.cpp).
class SecondGuard {
public:
    SecondGuard(App& a, float x, float y);
    ~SecondGuard();
    SecondGuard(const SecondGuard&) = delete;
    SecondGuard& operator=(const SecondGuard&) = delete;
    static void grip(App& a, Act act);   ///< a tab button pressed: a drag moves it
    static void tabMove(App& a, float x, float y);   ///< a tab dragged (Docks::drag): where letting go would put it
    static bool tabDrop(App& a, float x, float y);   ///< false: no tab was being dragged
private:
    App& a_;
    bool on_ = false;
};
/// What the bottom panel's frame does (app_frame.cpp): its buttons (true: it was one), its menus' commands, + Add's menu
/// ("", "current" or "signals", from that name on), a trace's menu, a right click on a tab or a box, Auto set.
struct FrameDesk {
    static void load(App& a, const Schematic& s) { a.setDocument(s, {}, {}); }   ///< as opened from a file
    static bool press(App& a, const Button& b);
    static bool command(App& a, const std::string& cmd);
    static bool menuOf(App& a, const Button& b, float x, float y);
    static void addMenu(App& a, float x, float y, const std::string& what, size_t from);
    static void traceMenu(App& a, const std::string& name, float x, float y);
    static void probeCurrent(App& a, const std::string& part);
    static void autoSet(App& a);
    /// The right panel's page of settings (app_page.cpp, page.h): opened on a topic; a command as if from a menu at
    /// (x, y); a "page:..." command (true: it was one); a value typed; the wheel; a click let go in the bottom panel.
    static void open(App& a, const std::string& topic);
    static void run(App& a, const std::string& cmd, float x, float y);
    static bool pageCommand(App& a, const std::string& cmd);
    static void edit(App& a, const std::string& what);
    static void typed(App& a, const std::string& key, std::string text);
    static bool wheel(App& a, float x, float y, int steps);
    static void released(App& a, MouseButton b, float x, float y);
    static void timeStep(App& a, int steps);
    static bool repeat(App& a, const std::string& cmd);       ///< "rep:...": an analysis once, over values, over real builds (app_repeat.cpp)
    static bool addMath(App& a, ScopeMath m);                  ///< named, its settings opened (app_math.cpp)
    static void addSpectrum(App& a, const std::string& of);    ///< "": of the first trace without one
    static bool formula(App& a, const std::string& name, const std::string& text);
    /// The named layouts of the View menu: the panels as docks says (their windows keep their sizes until they have new
    /// ones) with the whole circuit shown again; the box that asks for a name; a line in the status bar.
    static void arrange(App& a, const Docks& docks, float share);
    static void nameLayout(App& a);
    static bool layoutNamed(App& a, const std::string& name);   ///< typed; false: it cannot be, a message says why
    static void tell(App& a, const std::string& text);
    /// The component editor (app_component.cpp, component_form.h): opened empty (`name`: what was searched for) or on a
    /// placed part; its buttons, boxes, the text, a pin dragged (done: let go), the wheel, Tab, and saving.
    static void newComponent(App& a, const std::string& name);
    static void editComponent(App& a, int part);
    static void formSays(App& a);
    static void formText(App& a, const std::string& text, bool fresh);
    static void formEdit(App& a, const std::string& key);
    static void formTyped(App& a, const std::string& key, const std::string& text);
    static std::string formNext(const App& a, const std::string& key, int step);
    static void formTab(App& a, const std::string& key, int step);
    static void formDo(App& a, const std::string& key);
    static void formSave(App& a);
    /// Its values (app_kind.cpp): the model made anew and measured, a kind or a choice picked, one typed, its card.
    static void formMade(App& a);
    static bool formKind(App& a, const std::string& key);
    static bool formAsk(App& a, const std::string& key);       ///< app_ask.cpp: a component from an AI chat
    static void formAnswer(App& a, const std::string& text);
    /// app_ai_setup.cpp: the page AI of the settings.
    static void aiReady(App& a);
    static void aiProvider(App& a, const std::string& name);
    static bool aiSetupPress(App& a, const Button& b);
    static void aiSetupNews(App& a, const AiNews& n);
    static bool aiTyped(App& a, const std::string& key, const std::string& text);
    static void galleryTake(App& a, int card);  ///< app_gallery.cpp: opens that example
    static void galleryText(App& a, const std::string& text);
    static void galleryKey(App& a, int k, Mods m);
    static void galleryPress(App& a, MouseButton b, float x, float y);
    static bool galleryMove(App& a, float x, float y);         ///< true: its scroll bar is dragged
    static void galleryWheel(App& a, float x, float y, int steps);
    static void openExplorer(App& a, const std::string& text);   ///< app_explorer.cpp, this and all below
    static void explorerText(App& a, const std::string& text);
    static void explorerPlace(App& a);
    static void explorerKey(App& a, int k, Mods m);
    static void explorerArea(App& a, int index);
    static void explorerPress(App& a, MouseButton b, float mx, float my);
    static void explorerTwice(App& a, float mx, float my);
    static bool explorerMove(App& a, float y);  ///< true: its scroll bar is dragged
    static void explorerWheel(App& a, float mx, int steps);
    /// app_dialogs.cpp: a dialog's window opened or brought to the front (before its state is set), closed; a document or
    /// sheet gone; every frame.
    static void showDialog(App& a, Surface d);
    static void closeDialog(App& a, Surface d);
    static void partsGone(App& a);
    static void dialogTick(App& a);
    /// app_ai.cpp: that AI asked for a component; the host tells how it goes.
    static bool formAi(App& a, const std::string& key);
    static void aiSend(App& a, bool correction);
    static void aiNews(App& a, const AiNews& n);
    /// ai_features.cpp, ai_work.h: the menu AI.
    static bool aiCommand(App& a, const std::string& cmd);     ///< "ai:open|ask", "ai:send", "ai:ask|..."
    static bool aiBox(App& a, const std::string& what, const Rc& at);
    static bool aiBoxTyped(App& a, const std::string& what, const std::string& text);
    static bool aiWorkNews(App& a, const AiNews& n);
    static bool aiStartWork(App& a, const char* feature, std::vector<std::string> turns);
    static void aiSendWork(App& a);
    static void aiTick(App& a);
    static void aiFresh(App& a);
    static void aiWait(App& a);
    static void aiAdoptWork(App& a, Schematic s, const std::string& said);
    static Job<AiTrial> aiTryWork(App& a, Schematic s, int divs);
    static AiBack aiBackWork(App& a);
    static std::string aiFile(App& a, const std::string& name);
    static void aiFileMissing(App& a, const std::string& name);
    static void aiCopy(App& a, const std::string& text);       ///< onto the clipboard
    static void aiShowPart(App& a, const std::string& id);     ///< "X1.R1": selected, in view, its sheet shown
    /// assist*.cpp, assist.h: the drawing assistant.  A press or a key: true when it was for its card; a wire that was
    /// let go; "hint:..." commands; the text typed so far into a value's box.
    static void assistTick(App& a, double wall);
    static void assistFresh(App& a);
    static void assistWait(App& a);
    static bool assistDown(App& a, MouseButton b, float x, float y);
    static bool assistNextAt(App& a, AssistEnd end);
    static bool assistKey(App& a, int k, Mods m);
    static void assistKeep(App& a);                           ///< writes the settings
    static void assistMove(App& a, float x, float y);
    static void assistPulled(App& a, Schematic before, Pt from);
    static bool assistCommand(App& a, const std::string& cmd);
    /// app_lists.cpp: the lists under boxes; their commands ("pick:KEY|TEXT", "pickset:KEY|N", "pickshown:N"); the keys
    /// (false: not one of a menu's) and the wheel of any open menu.
    static void listField(App& a, const std::string& key);
    static void listSetting(App& a, const Button& b);
    static void listShown(App& a);
    static bool listCommand(App& a, const std::string& cmd);
    static bool menuKey(App& a, int k);
    static void menuWheel(App& a, float x, float y, int steps);
    static Host& host(App& a) { return a.host_; }
    static void follow(App& a) { a.sync(), a.redraw(); }       ///< after the Editor was changed
    static void goTo(App& a, const std::vector<std::string>& ids) { a.goSheet(ids); }
    static void assistRead(App& a);                           ///< the rules again: the person has a new one
    static void assistFind(App& a);                           ///< the blocks among the search's rows
    static void assistTakeBlock(App& a, const std::string& key, const std::string& typed);
    static bool assistPlace(App& a, Pt at);                   ///< true when a block was being placed
    static void assistTyping(App& a, const std::string& text);
    static bool formDrawing(App& a, const std::string& key);   ///< app_drawn.cpp: a component from a drawing
    static void componentOfSelection(App& a);
    static void formValue(App& a, const std::string& key, const std::string& text);
    static bool formValueEdit(App& a, const Button& b);
    static void formTick(App& a);
    static bool formPress(App& a, MouseButton b, float x, float y);
    static bool formMove(App& a, float x, float y, bool done);
    static bool formWheel(App& a, float x, float y, int steps);
};
void measureTick(App& a);                                    ///< after each advance: counts a new screen's values

/// Pausing keeps the whole memory (UiState::memory) to zoom and pan through, starting at the screen shown.
inline void freezeScope(App& a) {
    a.ui.scopePaused = true;
    a.ui.memory = a.eng.capture();
    a.ui.viewT0 = a.ui.memory.t0;
    a.ui.viewSpan = a.ui.memory.span;
    a.ui.frozen = curvesOf(a.ui.memory, a.ui.viewT0, a.ui.viewSpan);
}
inline void togglePause(App& a) {
    if (!a.ui.scopePaused) {
        freezeScope(a);
        return;
    }
    a.ui.scopePaused = false;
    a.ui.frozen.clear();
    a.ui.memory = ScopeCapture{};
}

/// Enter place mode.  A fresh entry and the ground start the ghost at rotation 0; the other
/// kinds keep the last ghost rotation of this mode.  `typeName` is a TypeInfo name and is only
/// used for components; the markers keep the last type.
inline void enterPlace(App& a, Part::Type type, const std::string& typeName) {
    if (a.ui.mode != Mode::Place || type == Part::Type::Ground || type == Part::Type::Label || type == Part::Type::Note) a.ui.placeRot = 0;
    a.ui.mode = Mode::Place;
    a.ui.placeType = type;
    if (type == Part::Type::Component) a.ui.placeKind = typeName;
    a.ui.placeModel.clear();
    a.ui.placePins = 5;   // X: the library's first definition, an op-amp
}

/// A std::filesystem path from a UTF-8 string.
inline std::filesystem::path fromUtf8(const std::string& s) {
    return std::filesystem::path(std::u8string(s.begin(), s.end()));
}

/// The age of the current status message, in seconds (app.cpp).  App has no member for it (app.h is a fixed
/// contract) and only one message exists at a time, so this is enough; set it to 0 with a new message.
extern double messageAge;

/// The file name of a UTF-8 path, in UTF-8.
std::string baseNameOf(const std::string& utf8path);

}  // namespace ohm