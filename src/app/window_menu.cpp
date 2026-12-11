// src/app/window_menu.cpp - the menu bar, the file dialogs, the unsaved-changes box and the
// edit box over a property value.  The keys themselves go through App::key only once; there is
// no accelerator table.
#include "window.h"

#include "render_internal.h"  // wide()
#include "theme.h"

#include <commdlg.h>
#include <shobjidl.h>

#include <iterator>
#include <string>
#include <vector>

namespace ohm {

namespace {

/// The keys the Help box lists.
const wchar_t* kKeysText =
    L"Place:  R C L V I D N P M O S      G ground      T probe      A net label      Q text      W wire\n"
    L"Ctrl+F or / find a part or a model      Double-click a source or a transistor: its dialog\n"
    L"Y bus      Z port of a sheet      Enter into the selected sheet      Backspace out of it\n"
    L"F fit the view      Space pause the scope      Esc select or cancel\n"
    L"Arrow keys move the selection      Del delete      Ctrl+R rotate      Ctrl+M mirror\n"
    L"Ctrl+Z undo      Ctrl+Y redo      Ctrl+C copy      Ctrl+V paste      Ctrl+D duplicate\n"
    L"Ctrl+A select all      Ctrl+P print      F5 restart      + and - zoom      Mouse wheel: zoom, fields, time base\n"
    L"Right click or the menu key (Shift+F10): a menu of what can be done there";

}  // namespace

std::string Window::askOpen() {
    Microsoft::WRL::ComPtr<IFileOpenDialog> dlg;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return {};
    const COMDLG_FILTERSPEC filters[] = {{L"Circuits (*.ohm, *.kicad_sch)", L"*.ohm;*.kicad_sch"},
                                         {L"Melange circuit (*.ohm)", L"*.ohm"},
                                         {L"KiCad schematic (*.kicad_sch)", L"*.kicad_sch"}};
    dlg->SetFileTypes(3, filters);
    dlg->SetDefaultExtension(L"ohm");
    dlg->SetTitle(L"Open a circuit");
    if (FAILED(dlg->Show(hwnd_))) return {};
    Microsoft::WRL::ComPtr<IShellItem> item;
    if (FAILED(dlg->GetResult(&item))) return {};
    PWSTR path = nullptr;
    if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) return {};
    const std::wstring wide(path);
    CoTaskMemFree(path);
    return toUtf8(wide);
}

std::string Window::askSaveAs(const std::string& suggested) {
    return askSave(suggested, L"Melange circuit (*.ohm)", L"*.ohm", L"ohm", L"Save the circuit");
}

std::string Window::askExport(const std::string& suggested) {
    return askSave(suggested, L"SPICE netlist (*.cir)", L"*.cir", L"cir", L"Export a SPICE netlist");
}

std::string Window::askCsv(const std::string& suggested) {
    return askSave(suggested, L"CSV (*.csv)", L"*.csv", L"csv", L"Save what the plot shows as CSV");
}

std::string Window::askPicture(const std::string& suggested) {
    return askSave(suggested, L"PDF document (*.pdf)", L"*.pdf", L"pdf", L"Export as a picture", L"SVG picture (*.svg)", L"*.svg");
}

std::string Window::askSave(const std::string& suggested, const wchar_t* kind, const wchar_t* pattern, const wchar_t* ext,
                            const wchar_t* title, const wchar_t* kind2, const wchar_t* pattern2) {
    Microsoft::WRL::ComPtr<IFileSaveDialog> dlg;
    if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return {};
    const COMDLG_FILTERSPEC filters[] = {{kind, pattern}, {kind2, pattern2}};
    dlg->SetFileTypes(kind2 != nullptr ? 2 : 1, filters);
    dlg->SetDefaultExtension(ext);
    dlg->SetTitle(title);
    const std::wstring sug = wide(suggested);
    dlg->SetFileName(sug.c_str());
    if (FAILED(dlg->Show(hwnd_))) return {};
    Microsoft::WRL::ComPtr<IShellItem> item;  // the whole path; GetFileName would give the bare name
    if (FAILED(dlg->GetResult(&item))) return {};
    PWSTR path = nullptr;
    if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) return {};
    const std::wstring out(path);
    CoTaskMemFree(path);
    return toUtf8(out);
}

Host::Answer Window::askUnsaved(const std::string& name) {
    TASKDIALOGCONFIG cfg = {};
    cfg.cbSize = sizeof(cfg);
    cfg.hwndParent = hwnd_;
    cfg.pszWindowTitle = L"Melange";
    const std::wstring text = L"Save the changes to " + wide(name) + L"?";
    cfg.pszMainInstruction = text.c_str();
    cfg.pszMainIcon = TD_WARNING_ICON;
    constexpr int kSave = 101, kDiscard = 102;  // not 1 and 2: those are IDOK and IDCANCEL
    static const TASKDIALOG_BUTTON buttons[] = {{kSave, L"&Save"}, {kDiscard, L"Do&n't save"}};
    cfg.dwCommonButtons = TDCBF_CANCEL_BUTTON;
    cfg.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
    cfg.nDefaultButton = kSave;
    cfg.pButtons = buttons;
    cfg.cButtons = static_cast<UINT>(std::size(buttons));
    int pressed = 0;
    if (FAILED(TaskDialogIndirect(&cfg, &pressed, nullptr, nullptr))) return Host::Answer::Cancel;
    if (pressed == kSave) return Host::Answer::Save;
    if (pressed == kDiscard) return Host::Answer::Discard;
    return Host::Answer::Cancel;
}

/// The edit box subclass: Enter and Escape end the edit, losing the focus commits it.
/// A friend of Window (window.h), in namespace ohm so that the friend declaration names it.
LRESULT CALLBACK editSubclassProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR refData) {
    auto* self = reinterpret_cast<Window*>(refData);
    if (self != nullptr) {
        if (msg == WM_KEYDOWN) {
            if (wp == VK_RETURN) {
                self->finishEdit(true);
                return 0;
            }
            if (wp == VK_ESCAPE) {
                self->finishEdit(false);
                return 0;
            }
        } else if (msg == WM_CHAR && (wp == L'\r' || wp == L'\t' || wp == 27)) {
            return 0;  // no beep
        } else if (msg == WM_KILLFOCUS && !self->editHandled_) {
            self->finishEdit(true);  // losing the focus commits, exactly once
        }
    }
    return DefSubclassProc(h, msg, wp, lp);
}

void Window::finishEdit(bool commit) {
    if (edit_ == nullptr || editHandled_) return;
    editHandled_ = true;
    wchar_t buf[1024];
    const int n = GetWindowTextW(edit_, buf, static_cast<int>(std::size(buf)));
    const std::string text = toUtf8(std::wstring(buf, n > 0 ? static_cast<size_t>(n) : 0));
    if (commit) app_.editDone(text);
    else app_.editCancelled();
    // The App hides the edit box through hideEdit(); editHandled_ keeps this from firing twice.
}

void Window::showEdit(const Rc& rIn, const std::string& text) {
    // The row may be in a detached panel's window: the box goes there, at the row's place in that window.
    const Surface where = surfaceAt(app_.ui, rIn.x0, rIn.y0);
    const HWND parent = surfaceWindow(where);
    const Rc area = parent == hwnd_ ? Rc{} : surfaceRect(app_.ui, where);
    const Rc r = {rIn.x0 - area.x0, rIn.y0 - area.y0, rIn.x1 - area.x0, rIn.y1 - area.y0};
    if (edit_ != nullptr && GetParent(edit_) != parent) SetParent(edit_, parent);
    if (edit_ == nullptr) {
        edit_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_CLIPSIBLINGS | ES_AUTOHSCROLL | ES_RIGHT, 0, 0, 0, 0, parent, nullptr, instance_,
                                nullptr);
        if (edit_ == nullptr) return;
        SetWindowSubclass(edit_, editSubclassProc, 1, reinterpret_cast<DWORD_PTR>(this));
    }
    {
        if (editFont_ != nullptr) DeleteObject(editFont_);
        // The font size of the properties panel, in device-independent pixels: the same
        // size the renderer draws the values at.
        const int px = -MulDiv(static_cast<int>(theme::kFont), static_cast<int>(GetDpiForWindow(parent)), 96);
        editFont_ = CreateFontW(px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        if (editFont_ != nullptr) SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(editFont_), TRUE);
    }
    editHandled_ = false;
    const float s = static_cast<float>(GetDpiForWindow(parent)) / 96.0f;
    // The right half of the row, where the value is; as high as the text, in the middle of the row.
    const float h = theme::kFont * 1.5f, y = r.y0 + (r.h() - h) / 2, x = r.x0 + r.w() / 2;
    SetWindowTextW(edit_, wide(text).c_str());
    SetWindowPos(edit_, HWND_TOP, static_cast<int>(x * s), static_cast<int>(y * s),
                 static_cast<int>((r.x1 - x - 3) * s), static_cast<int>(h * s), SWP_SHOWWINDOW);
    SetFocus(edit_);
    SendMessageW(edit_, EM_SETSEL, 0, -1);  // all text selected, with the focus
    SendMessageW(edit_, EM_SCROLLCARET, 0, 0);
}

void Window::hideEdit() {
    if (edit_ == nullptr) return;
    editHandled_ = true;  // hiding takes the focus away; that must not count as a second end
    if (GetFocus() == edit_) SetFocus(GetParent(edit_));
    ShowWindow(edit_, SW_HIDE);
}

LRESULT Window::editColours(HDC hdc) {
    const COLORREF text = RGB((theme::kText >> 16) & 0xFF, (theme::kText >> 8) & 0xFF, theme::kText & 0xFF);
    const COLORREF panel = RGB((theme::kPanel >> 16) & 0xFF, (theme::kPanel >> 8) & 0xFF, theme::kPanel & 0xFF);
    SetTextColor(hdc, text);
    SetBkColor(hdc, panel);
    if (editBrush_ == nullptr) editBrush_ = CreateSolidBrush(panel);
    return reinterpret_cast<LRESULT>(editBrush_);
}

void Window::buildMenu() {
    const HMENU bar = CreateMenu();
    const HMENU file = CreatePopupMenu();
    AppendMenuW(file, MF_STRING, kCmdNew, L"New\tCtrl+N");
    AppendMenuW(file, MF_STRING, kCmdOpen, L"Open\tCtrl+O");
    AppendMenuW(file, MF_STRING, kCmdSave, L"Save\tCtrl+S");
    AppendMenuW(file, MF_STRING, kCmdSaveAs, L"Save as\tCtrl+Shift+S");
    AppendMenuW(file, MF_STRING, kCmdExport, L"Export SPICE netlist...");
    AppendMenuW(file, MF_STRING, kCmdExportCircuit, L"Export circuit as a picture...");
    AppendMenuW(file, MF_STRING, kCmdExportPlot, L"Export plot as a picture...");
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file, MF_STRING, kCmdPrintCircuit, L"Print circuit...\tCtrl+P");
    AppendMenuW(file, MF_STRING, kCmdPrintPlot, L"Print plot...");
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file, MF_STRING, kCmdExit, L"Exit");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(file), L"&File");

    const HMENU edit = CreatePopupMenu();
    AppendMenuW(edit, MF_STRING, kCmdUndo, L"Undo\tCtrl+Z");
    AppendMenuW(edit, MF_STRING, kCmdRedo, L"Redo\tCtrl+Y");
    AppendMenuW(edit, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(edit, MF_STRING, kCmdCopy, L"Copy\tCtrl+C");
    AppendMenuW(edit, MF_STRING, kCmdPaste, L"Paste\tCtrl+V");
    AppendMenuW(edit, MF_STRING, kCmdDuplicate, L"Duplicate\tCtrl+D");
    AppendMenuW(edit, MF_STRING, kCmdSelectAll, L"Select all\tCtrl+A");
    AppendMenuW(edit, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(edit, MF_STRING, kCmdRotate, L"Rotate\tCtrl+R");
    AppendMenuW(edit, MF_STRING, kCmdDelete, L"Delete\tDel");
    AppendMenuW(edit, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(edit, MF_STRING, kCmdFind, L"Find a part...\tCtrl+F");
    AppendMenuW(edit, MF_STRING, kCmdNewSheet, L"New sheet");
    AppendMenuW(edit, MF_STRING, kCmdMakeSheet, L"Make a sheet of the selection");
    AppendMenuW(edit, MF_STRING, kCmdRenumber, L"Renumber parts");
    AppendMenuW(edit, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(edit, MF_STRING, kCmdSettings, L"Settings...");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(edit), L"&Edit");

    const HMENU view = CreatePopupMenu();
    AppendMenuW(view, MF_STRING, kCmdFit, L"Fit\tF");
    AppendMenuW(view, MF_STRING, kCmdScope, L"Scope");
    AppendMenuW(view, MF_STRING, kCmdBode, L"Bode");
    AppendMenuW(view, MF_STRING, kCmdResults, L"Results");
    AppendMenuW(view, MF_STRING, kCmdPause, L"Pause\tSpace");
    AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(view, MF_STRING, kCmdUndockScope, L"Scope in its own window");
    AppendMenuW(view, MF_STRING, kCmdUndockProps, L"Properties in their own window");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(view), L"&View");

    const HMENU sim = CreatePopupMenu();
    static const struct {
        Analysis::Type type;
        const wchar_t* name;
    } kSims[] = { { Analysis::Type::OP, L"Operating point" }, { Analysis::Type::Tran, L"Transient" }, { Analysis::Type::AC, L"AC sweep" },
                  { Analysis::Type::DC, L"DC sweep" }, { Analysis::Type::Noise, L"Noise" }, { Analysis::Type::TF, L"Transfer function" },
                  { Analysis::Type::Sens, L"Sensitivity" } };
    for (const auto& e : kSims) AppendMenuW(sim, MF_STRING, kCmdSim0 + static_cast<int>(e.type), e.name);
    AppendMenuW(sim, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(sim, MF_STRING, kCmdSimRun, L"Run the chosen analysis\tF5 in Results");
    AppendMenuW(sim, MF_STRING, kCmdSimCancel, L"Cancel");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(sim), L"&Simulate");

    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(examplesMenu()), L"E&xamples");

    const HMENU help = CreatePopupMenu();
    AppendMenuW(help, MF_STRING, kCmdKeys, L"Keys");
    AppendMenuW(help, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(help, MF_STRING, kCmdAbout, L"About Melange");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(help), L"&Help");

    SetMenu(hwnd_, bar);
}

void Window::menuCommand(int id) {
    if (edit_ != nullptr && GetFocus() == edit_) SetFocus(hwnd_);  // finish typing first
    const Mods ctrl{true, false, false};
    switch (id) {
        case kCmdNew:
            app_.newFile();
            break;
        case kCmdOpen:
            app_.openFile();
            break;
        case kCmdSave:
            app_.save();
            break;
        case kCmdSaveAs:
            app_.saveAs();
            break;
        case kCmdExport:
            app_.exportNetlist();
            break;
        case kCmdExportCircuit:
        case kCmdExportPlot:
            app_.exportPicture(id == kCmdExportPlot);
            break;
        case kCmdPrintCircuit:
        case kCmdPrintPlot:
            app_.printPicture(id == kCmdPrintPlot);
            break;
        case kCmdExit:
            PostMessageW(hwnd_, WM_CLOSE, 0, 0);
            break;
        case kCmdUndo:
            app_.command(Act::Undo);
            break;
        case kCmdRedo:
            app_.command(Act::Redo);
            break;
        case kCmdCopy:
            app_.key('C', ctrl, false);
            break;
        case kCmdPaste:
            app_.key('V', ctrl, false);
            break;
        case kCmdDuplicate:
            app_.key('D', ctrl, false);
            break;
        case kCmdSelectAll:
            app_.key('A', ctrl, false);
            break;
        case kCmdRotate:
            app_.key('R', ctrl, false);
            break;
        case kCmdDelete:
            app_.key(App::kDelete, {}, false);
            break;
        case kCmdFind:
            app_.command(Act::FindPart);
            break;
        case kCmdNewSheet:
        case kCmdMakeSheet:
            app_.command(id == kCmdNewSheet ? Act::PlaceSheet : Act::MakeSheet);
            break;
        case kCmdSettings:
        case kCmdAbout:
            app_.command(id == kCmdSettings ? Act::Settings : Act::About);
            break;
        case kCmdFit:
            app_.command(Act::Fit);
            break;
        case kCmdScope:
            app_.command(Act::TabScope);
            break;
        case kCmdBode:
            app_.command(Act::TabBode);
            break;
        case kCmdPause:
            app_.command(Act::Pause);
            break;
        case kCmdResults:
            app_.command(Act::TabResults);
            break;
        case kCmdRenumber:
            app_.command(Act::Renumber);
            break;
        case kCmdUndockScope:
        case kCmdUndockProps:
            app_.command(id == kCmdUndockScope ? Act::DetachScope : Act::DetachProps);
            syncFloats();
            break;
        case kCmdSimRun:
            app_.command(Act::RunAnalysis);
            break;
        case kCmdSimCancel:
            app_.command(Act::CancelAnalysis);
            break;
        case kCmdKeys:
            MessageBoxW(hwnd_, kKeysText, L"Melange keys", MB_OK | MB_ICONINFORMATION);
            break;
        default: {
            if (id >= kCmdSim0 && id <= kCmdSim0 + static_cast<int>(Analysis::Type::Sens)) {
                app_.simulate(static_cast<Analysis::Type>(id - kCmdSim0));
                break;
            }
            const std::vector<Example>& list = examples();
            const int i = id - kCmdExample0;
            if (i >= 0 && i < static_cast<int>(list.size())) app_.openExample(list[static_cast<size_t>(i)].key);
            break;
        }
    }
}

}  // namespace ohm