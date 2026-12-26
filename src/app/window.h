// src/app/window.h - the window: it owns the App and the renderer, converts pixels to
// device-independent pixels in one place, and contains no logic of its own.  Own header.
#pragma once
#include <windows.h>
#include <commctrl.h>
#include <d2d1.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <wrl/client.h>

#include <memory>
#include <string>
#include <vector>

#include "app.h"
#include "layouts.h"

struct ID2D1Factory;
struct ID2D1HwndRenderTarget;

namespace ohm {

class Renderer;

/// The menu entry ids; --smoke drives the window through them.
enum MenuCmd {
    kCmdNew = 1,
    kCmdOpen,
    kCmdSave,
    kCmdSaveAs,
    kCmdExport,
    kCmdExit,
    kCmdUndo,
    kCmdRedo,
    kCmdCopy,
    kCmdPaste,
    kCmdDuplicate,
    kCmdSelectAll,
    kCmdRotate,
    kCmdDelete,
    kCmdFit,
    kCmdScope,
    kCmdBode,
    kCmdPause,
    kCmdResults,
    kCmdSimRun,
    kCmdSimCancel,
    kCmdReal,
    kCmdRenumber,
    kCmdUndockScope,
    kCmdUndockProps,
    kCmdUndockPalette,
    kCmdResetPanels,
    kCmdFind,
    kCmdNewComponent, kCmdExplorer,
    kCmdMakeSheet,
    kCmdNewSheet,
    kCmdSettings,
    kCmdAbout,
    kCmdExportCircuit,
    kCmdExportPlot,
    kCmdPrintCircuit,
    kCmdPrintPlot,
    kCmdSaveLayout,
    kCmdKeys = 100,
    kCmdSim0 = 300,       ///< + its index in analysisChoices (analyses.h)
    kCmdLayout0 = 400,    ///< + its index: View > Layout
    kCmdSpeed0 = 480,     ///< + its index: Simulate > Speed
    kCmdAiSettings = 499,
    kCmdAi0 = 500,        ///< + its index in aiFeatures (ai_work.h)
    kCmdExamples = 600,   ///< the examples browser ...
    kCmdArea0 = 601,      ///< ... at an area: + its index in galleryAreas
    kCmdAreaEnd = 700,
};

class Window : public Host {
public:
    explicit Window(HINSTANCE instance, bool visible = true);
    ~Window() override;

    /// Runs the message loop until the window closes; `file` is opened at startup.  The exit code.
    int run(const std::string& file);
    /// --smoke: the real window, hidden, driven by its own messages (tasks/4-window.md).
    int smoke(const std::vector<std::wstring>& args);
    /// --window-shot PATH: the real window shown, a picture of it as the screen has it (the dark title and menu bar),
    /// then of it with the File menu open (PATH with "-menu" before the extension).  For checking the parts Windows draws.
    int windowShot(const std::vector<std::wstring>& args);

    HWND hwnd() const { return hwnd_; }
    App& app() { return app_; }

    // Host: the file dialogs, the unsaved-changes box and the edit box (window_menu.cpp).
    std::string askOpen() override;
    std::string askSaveAs(const std::string& suggested) override;
    std::string askSketch() override;
    std::string askSaveSketch(const std::string& suggested) override;
    std::string askExport(const std::string& suggested) override;
    std::string askCsv(const std::string& suggested) override;
    std::string askPicture(const std::string& suggested) override;
    Host::Printed print(const Picture& picture) override;   ///< window_print.cpp
    void wake() override { PostMessageW(hwnd_, WM_NULL, 0, 0); }   ///< from a worker thread: the loop runs tick
    std::string askFile(bool sketch);
    HWND codeOwner(HWND otherwise) const;   ///< the program editor's window for its dialogs, when it is open
    std::string askSave(const std::string& suggested, const wchar_t* kind, const wchar_t* pattern, const wchar_t* ext, const wchar_t* title,
                        const wchar_t* kind2 = nullptr, const wchar_t* pattern2 = nullptr);
    Host::Answer askUnsaved(const std::string& name) override;
    void showEdit(const Rc& r, const std::string& text) override;
    void hideEdit() override;
    void typeEdit(const std::string& text, bool all) override;
    std::string modelText(ModelFrom from, const std::string& name) override;   ///< window_component.cpp
    std::string saveComponent(const std::string& name, const std::string& text) override;
    std::string saveTip(const std::string& name, const std::string& text) override;
    bool copyText(const std::string& text) override;
    Datasheet askDatasheet() override;
    bool keyKept(const std::string& host) override;   ///< window_ai.cpp
    std::string keepKey(const std::string& host, const std::string& key) override;
    int askAi(const AiAsk& q) override;
    void stopAi() override;
    void showText(const Rc& r, const std::string& text) override;
    void finishText();
    bool tabText(int step);                     ///< Tab in a value of the component editor: on to the next box                 ///< the box of many lines lost the focus: its text goes to the App
    void endEdit() override { finishEdit(true, true); }
    void settingsChanged() override;
    void checkUpdates() override;
    void installUpdate() override;
    void openLink(const std::string& url) override;
    bool saveScheme(const std::string& name, const std::string& text) override;
    std::string saveLayout(const std::string& name) override;   ///< window_layouts.cpp
    void dragPanel(Surface p, float gx, float gy) override;   ///< window_float.cpp
    void placePanel(Surface p, float x, float y) override;
    bool mouseInMain(float& x, float& y) override;

private:
    static bool registerClass(HINSTANCE instance);
    static LRESULT CALLBACK wndProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT onMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

    void loadExamples();               ///< the examples folder beside the program and Documents\Melange\Examples (window_examples.cpp)
    HMENU examplesMenu() const;        ///< the Examples menu: a submenu for each group
    void loadLibraries();              ///< the .lib files beside the program and in the person's library folders
    bool createTarget();               ///< (re)creates the D2D target at the window's DPI
    void waitFor(double seconds);      ///< until the next frame is due or a message comes
    HANDLE frameTimer_ = nullptr;
    bool paint();                      ///< draws one frame; false when the target could not be made
    void setTitle();
    float dpiScale() const;            ///< the one place that converts pixels to DIPs
    Mods mods() const;                 ///< the modifier keys right now
    void finishEdit(bool commit, bool stay = false, int tab = 0);      ///< Enter or losing the focus in the edit box
    /// The edit control's subclass proc (window_menu.cpp); it reaches into the edit box state.
    friend LRESULT CALLBACK editSubclassProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    LRESULT editColours(HDC hdc);      ///< WM_CTLCOLOREDIT: dark colours, the font of the panel
    void buildMenu();                  ///< the menu bar (window_menu.cpp)
    /// The dark menu bar (window_dark.cpp): true when it handled the message, with its result.
    bool darkMenuMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, LRESULT& result);
    HTHEME menuTheme_ = nullptr;       ///< the "Menu" theme, for the bar's text
    void darkenMenus();                ///< every drop-down entry owner-drawn, on the dark background (after buildMenu)
    HFONT menuFont();                  ///< the menu font at the window's DPI
    HFONT menuFont_ = nullptr;
    UINT menuFontDpi_ = 0;
    HBRUSH menuBrush_ = nullptr;
    std::vector<std::wstring> menuTexts_;   ///< the drop-down entries' texts; an entry's item data is its index + 1
    void menuCommand(int id);          ///< a menu entry (window_menu.cpp)

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    App app_;
    std::unique_ptr<Renderer> renderer_;
    Microsoft::WRL::ComPtr<ID2D1Factory> factory_;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> target_;
    HFONT editFont_ = nullptr;
    HBRUSH editBrush_ = nullptr;
    HWND edit_ = nullptr;
    void hideText();
    HWND text_ = nullptr;        ///< the edit box of many lines
    HFONT textFont_ = nullptr;
    bool textOpen_ = false;
    bool editHandled_ = false;  ///< editDone or editCancelled was already forwarded, exactly once
    bool selfReleased_ = false;  ///< the window released the mouse capture itself
    unsigned tracking_ = 0;      ///< the surfaces (a bit each) whose window asked for WM_MOUSELEAVE
    /// The mouse and keys of the main window (ox 0) or of a panel's or dialog's (ox its offset) (window_input.cpp).
    bool inputMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, float ox, LRESULT& result);
    static constexpr UINT kPanelMove = WM_APP + 30, kPanelDrop = WM_APP + 31;   ///< wParam: the panel's window
    // The detached panels' windows (window_float.cpp): 0 the scope, 1 the properties, 2 the palette.
    struct Float {
        HWND hwnd = nullptr;
        Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> target;
        std::unique_ptr<Renderer> renderer;
        bool moving = false;           ///< moved with the mouse right now: the markers show in the main window
    };
    Float floats_[4];
    bool floatMoved(int k, bool done, const POINT* at = nullptr);   ///< a panel's window moved (or stopped): the markers, the drop; at: the mouse (screen) for the pictures
    void panelMessage(UINT msg, int k);  ///< the posted steps of a panel drag
    static LRESULT CALLBACK floatProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT floatMessage(int k, HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    void syncFloats();                 ///< opens and closes the panels' windows as app_.ui says
    void paintFloat(int k);
    bool floatTarget(Float& f);        ///< its render target, made when it has none
    // The dialogs' windows (window_dialog.cpp), in kDialogs order.
    Float dialogs_[kDialogCount];
    std::wstring dialogTitles_[kDialogCount];
    int dialogAsked_[kDialogCount] = {};   ///< DialogPlace::asked as each was last brought to the front
    static LRESULT CALLBACK dialogProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT dialogMessage(Surface d, HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    void syncDialogs(bool openOnly);
    bool makeDialog(Surface d);
    void paintDialog(Surface d);
    void dialogFrame();                ///< opens and closes them as app_.ui says, and draws them when something changed
    const wchar_t* smokeDialogs();     ///< a part of --smoke: each window opened, drawn and closed; what went wrong, or null
    /// While a box of the system's is up (a file dialog, a question): it belongs to the window in front, the others wait.
    struct Modal {
        explicit Modal(Window& w);
        ~Modal();
        Modal(const Modal&) = delete;
        Modal& operator=(const Modal&) = delete;
        HWND owner = nullptr;
    private:
        std::vector<HWND> off_;
    };
    struct Click { HWND hwnd = nullptr; LONG time = 0; POINT at = {}; } lastClick_;   ///< the last press of the left button
    bool secondOfClosed(HWND hwnd, POINT at);   ///< the second click of a double click whose first one closed the window it was in
    // The program editor's window (window_code.cpp).
    std::shared_ptr<struct CodeWindow> code_;
    static LRESULT CALLBACK codeProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT codeMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    void codeFrame(double wall);       ///< opens and closes it as app_.ui.code says, moves it on and draws what changed
    void paintCode();
    const wchar_t* smokeCode();        ///< a part of --smoke: its window opened, typed into and closed; what went wrong, or null
    void loadCode();                   ///< the programs to begin with: lib\Code and Documents\Melange\Code
    HWND surfaceWindow(Surface which) const;   ///< the window a surface is drawn in
    SavedLayout saved_;                ///< the layout read at the start, the places of the panels' windows
    void takeLayout(const std::string& text);   ///< before the main window exists
    SavedLayout layoutNow() const;
    void loadSettings();               ///< Melange.ini and the colour schemes (window_settings.cpp)
    void saveSettings();
    void themeChanged();
    void rebuildMenu();
    bool writeOwn(const wchar_t* into, const std::string& name, const std::string& text);
    std::vector<NamedLayout> layouts_;   ///< the program's, then the person's own (window_layouts.cpp)
    void loadLayouts();
    HMENU layoutsMenu() const;
    void applyLayout(const NamedLayout& n);
    bool layoutCommand(int id);        ///< false: not one of the Layout menu's
    std::vector<ScreenRect> monitors() const;   ///< the work areas, that of the main window's monitor first
    void lookForUpdates(bool automatic);   ///< window_update.cpp
    void updatesAtStart();
    bool updateMessage(UINT msg, LPARAM lp);
    bool aiMessage(UINT msg, LPARAM lp);
    bool editSecret_ = false;          ///< the edit box holds a key: dots, and emptied when it closes
    Settings seenSettings_;            ///< as settingsChanged last saw them
    bool savedMain(RECT& r, bool& maximized) const;   ///< the main window's last place, when it is still on a monitor
    bool comIn_ = false;
    bool keepLayout_ = false;          ///< the shown window reads and writes Melange.ini; --smoke and --window-shot do not
    std::string lastTitle_;
};

/// A window's place on the screen; whether a good part of a place is on a monitor that is there now.
SavedLayout::Place windowPlace(HWND w);
bool placeOnScreen(const SavedLayout::Place& p);
/// The title bar dark or light, as the colours are.
void darkTitle(HWND w);
Datasheet readDatasheet(const std::wstring& path);
AiNews askAiHere(const AiAsk& q);                ///< asks and waits: for the tool that tries the AI's features (tests/ai_try.cpp)
int askAiNow(const std::vector<std::wstring>& args);
int lookForUpdatesNow(const std::wstring& repository, const std::wstring& file);
/// UTF-16 to UTF-8.
std::string toUtf8(const std::wstring& s);
std::string dropped(WPARAM drop);   ///< of WM_DROPFILES: the first file, UTF-8

}  // namespace ohm