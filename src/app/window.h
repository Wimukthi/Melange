// src/app/window.h - the window: it owns the App and the renderer, converts pixels to
// device-independent pixels in one place, and contains no logic of its own.  Own header.
#pragma once
#include <windows.h>
#include <commctrl.h>
#include <d2d1.h>
#include <dwmapi.h>
#include <wrl/client.h>

#include <memory>
#include <string>
#include <vector>

#include "app.h"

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
    kCmdRenumber,
    kCmdKeys = 100,
    kCmdExample0 = 200,
    kCmdSim0 = 300,       ///< + Analysis::Type: the Simulate menu's analyses
};

class Window : public Host {
public:
    explicit Window(HINSTANCE instance, bool visible = true);
    ~Window() override;

    /// Runs the message loop until the window closes; `file` is opened at startup.  The exit code.
    int run(const std::string& file);
    /// --smoke: the real window, hidden, driven by its own messages (tasks/4-window.md).
    int smoke(const std::vector<std::wstring>& args);

    HWND hwnd() const { return hwnd_; }
    App& app() { return app_; }

    // Host: the file dialogs, the unsaved-changes box and the edit box (window_menu.cpp).
    std::string askOpen() override;
    std::string askSaveAs(const std::string& suggested) override;
    std::string askExport(const std::string& suggested) override;
    std::string askCsv(const std::string& suggested) override;
    void wake() override { PostMessageW(hwnd_, WM_NULL, 0, 0); }   ///< from a worker thread: the loop runs tick
    std::string askSave(const std::string& suggested, const wchar_t* kind, const wchar_t* pattern, const wchar_t* ext, const wchar_t* title);
    Host::Answer askUnsaved(const std::string& name) override;
    void showEdit(const Rc& r, const std::string& text) override;
    void hideEdit() override;

private:
    static bool registerClass(HINSTANCE instance);
    static LRESULT CALLBACK wndProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT onMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

    void loadLibraries();              ///< the built-in library and the .lib files of the person's library folders
    bool createTarget();               ///< (re)creates the D2D target at the window's DPI
    void waitFor(double seconds);      ///< until the next frame is due or a message comes
    HANDLE frameTimer_ = nullptr;
    bool paint();                      ///< draws one frame; false when the target could not be made
    void setTitle();
    float dpiScale() const;            ///< the one place that converts pixels to DIPs
    Mods mods() const;                 ///< the modifier keys right now
    void finishEdit(bool commit);      ///< Enter or losing the focus in the edit box
    /// The edit control's subclass proc (window_menu.cpp); it reaches into the edit box state.
    friend LRESULT CALLBACK editSubclassProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    LRESULT editColours(HDC hdc);      ///< WM_CTLCOLOREDIT: dark colours, the font of the panel
    void buildMenu();                  ///< the menu bar (window_menu.cpp)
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
    bool editHandled_ = false;  ///< editDone or editCancelled was already forwarded, exactly once
    bool selfReleased_ = false;  ///< the window released the mouse capture itself
    bool trackingLeave_ = false;
    bool comIn_ = false;
    std::string lastTitle_;
};

/// UTF-16 to UTF-8.
std::string toUtf8(const std::wstring& s);

}  // namespace ohm