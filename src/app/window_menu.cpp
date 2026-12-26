// src/app/window_menu.cpp - the menu bar, the file dialogs, the unsaved-changes box and the
// edit box over a property value.  The keys themselves go through App::key only once; there is
// no accelerator table.
#include "window.h"

#include "analyses.h"
#include "app_internal.h"
#include "render_internal.h"  // wide()
#include "theme.h"

#include <commdlg.h>
#include <shobjidl.h>

#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace ohm {

namespace {

/// The keys the Help box lists.
const wchar_t* kKeysText =
    L"Place:  R C L V I D N P M O S      G ground      T probe      A net label      Q text      W wire\n"
    L"Ctrl+. fix what is marked      Ctrl+Space what can come next at the pin under the mouse\n"
    L"Ctrl+E examples      Ctrl+L parts explorer      Ctrl+F or / find a part, a model or a block      Double-click a source or a transistor: its dialog\n"
    L"Y bus      Z port of a sheet      Enter into the selected sheet      Backspace out of it\n"
    L"F fit the view      Space pause the scope      Esc select or cancel\n"
    L"Arrow keys move the selection      Del delete      Ctrl+R rotate      Ctrl+M mirror\n"
    L"Ctrl+Z undo      Ctrl+Y redo      Ctrl+C copy      Ctrl+V paste      Ctrl+D duplicate\n"
    L", slower      . faster (the speed of the simulation)\n"
    L"Ctrl+A select all      Ctrl+P print      F5 run the shown analysis again, or restart      + and - zoom      Mouse wheel: zoom, fields, time base\n"
    L"In the panel below: click anything (a trace, its box, the time, the trigger) for its settings on the right; + Add for more\n"
    L"Right click or the menu key (Shift+F10): a menu of what can be done there";

/// Simulate > Speed: what it says, and the page's command (app_page.cpp).
const std::pair<const wchar_t*, const char*> kSpeeds[] = { { L"Slower\t,", "page:speed|-1" }, { L"Faster\t.", "page:speed|1" }, { L"Normal (a screen in 2 s)", "page:speed|normal" }, { L"Slow motion (1/10)", "page:speed|slow" },
                                                           { L"Real time", "page:speed|real" }, { L"As fast as possible", "page:speed|max" }, { L"Speed settings...", "page:open|speed" } };

}  // namespace

std::string Window::askOpen() { return askFile(false); }
std::string Window::askSketch() { return askFile(true); }

std::string Window::askFile(bool sketch) {
    Microsoft::WRL::ComPtr<IFileOpenDialog> dlg;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return {};
    const COMDLG_FILTERSPEC sketches[] = {{L"Arduino sketches and C programs (*.ino, *.c, *.cpp)", L"*.ino;*.pde;*.c;*.cpp"}};
    const COMDLG_FILTERSPEC filters[] = {{L"Circuits (*.ohm, *.kicad_sch, *.asc, *.cir, *.net, *.sp) and sketches (*.ino)", L"*.ohm;*.kicad_sch;*.asc;*.cir;*.net;*.sp;*.spi;*.ino"},
                                         {L"Melange circuit (*.ohm)", L"*.ohm"},
                                         {L"KiCad schematic (*.kicad_sch)", L"*.kicad_sch"},
                                         {L"LTspice drawing (*.asc)", L"*.asc"},
                                         {L"SPICE netlist (*.cir, *.net, *.sp)", L"*.cir;*.net;*.sp;*.spi"},
                                         {L"Arduino sketch (*.ino)", L"*.ino"}};
    dlg->SetFileTypes(sketch ? 1 : 6, sketch ? sketches : filters);
    dlg->SetDefaultExtension(sketch ? L"ino" : L"ohm");
    dlg->SetTitle(sketch ? L"Open a sketch" : L"Open a circuit or a sketch");
    const Modal modal(*this);
    if (FAILED(dlg->Show(sketch ? codeOwner(modal.owner) : modal.owner))) return {};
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

std::string Window::askSaveSketch(const std::string& suggested) {
    return askSave(suggested, L"Arduino sketch (*.ino)", L"*.ino", L"ino", L"Save the program", L"C program (*.c)", L"*.c");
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
    const Modal modal(*this);
    if (FAILED(dlg->Show(modal.owner))) return {};
    Microsoft::WRL::ComPtr<IShellItem> item;  // the whole path; GetFileName would give the bare name
    if (FAILED(dlg->GetResult(&item))) return {};
    PWSTR path = nullptr;
    if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) return {};
    const std::wstring out(path);
    CoTaskMemFree(path);
    return toUtf8(out);
}

Host::Answer Window::askUnsaved(const std::string& name) {
    const Modal modal(*this);
    TASKDIALOGCONFIG cfg = {};
    cfg.cbSize = sizeof(cfg);
    cfg.hwndParent = modal.owner;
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
    AppendMenuW(edit, MF_STRING, kCmdExplorer, L"Parts explorer...\tCtrl+L");
    AppendMenuW(edit, MF_STRING, kCmdNewComponent, L"New component...");
    AppendMenuW(edit, MF_STRING, kCmdNewSheet, L"New sheet");
    AppendMenuW(edit, MF_STRING, kCmdMakeSheet, L"Make a sheet of the selection");
    AppendMenuW(edit, MF_STRING, kCmdRenumber, L"Renumber parts");
    AppendMenuW(edit, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(edit, MF_STRING, kCmdSettings, L"Settings...");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(edit), L"&Edit");

    const HMENU view = CreatePopupMenu();
    AppendMenuW(view, MF_STRING, kCmdFit, L"Fit\tF");
    AppendMenuW(view, MF_STRING, kCmdScope, L"Live scope");
    AppendMenuW(view, MF_STRING, kCmdBode, L"Bode plot (AC sweep)");
    AppendMenuW(view, MF_STRING, kCmdResults, L"Analyses");
    AppendMenuW(view, MF_STRING, kCmdPause, L"Pause\tSpace");
    AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(view, MF_POPUP, reinterpret_cast<UINT_PTR>(layoutsMenu()), L"Layout");
    AppendMenuW(view, MF_STRING, kCmdUndockScope, L"Scope in its own window");
    AppendMenuW(view, MF_STRING, kCmdUndockProps, L"Properties in their own window");
    AppendMenuW(view, MF_STRING, kCmdUndockPalette, L"Parts in their own window");
    AppendMenuW(view, MF_STRING, kCmdResetPanels, L"Reset the panels");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(view), L"&View");

    const HMENU sim = CreatePopupMenu();
    for (size_t k = 0; k < analysisChoices().size(); ++k) AppendMenuW(sim, MF_STRING, kCmdSim0 + k, wide(analysisChoices()[k].name).c_str());
    AppendMenuW(sim, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(sim, MF_STRING, kCmdSimRun, L"Run the shown analysis again\tF5");
    AppendMenuW(sim, MF_STRING, kCmdSimCancel, L"Cancel");
    AppendMenuW(sim, MF_SEPARATOR, 0, nullptr);
    const HMENU speed = CreatePopupMenu();
    for (size_t k = 0; k < std::size(kSpeeds); ++k) AppendMenuW(speed, MF_STRING, kCmdSpeed0 + k, kSpeeds[k].first);
    AppendMenuW(sim, MF_POPUP, reinterpret_cast<UINT_PTR>(speed), L"Speed");
    AppendMenuW(sim, MF_STRING, kCmdReal, L"Real parts");   // ticked while it is so
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(sim), L"&Simulate");

    const HMENU ai = CreatePopupMenu();
    for (size_t k = 0; k < aiFeatures().size(); ++k) AppendMenuW(ai, MF_STRING, kCmdAi0 + k, wide(aiFeatures()[k].menu).c_str());
    AppendMenuW(ai, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(ai, MF_STRING, kCmdAiSettings, L"Set up the AI...");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(ai), L"&AI");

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
    if (id >= kCmdSpeed0 && id < kCmdSpeed0 + static_cast<int>(std::size(kSpeeds))) {
        FrameDesk::pageCommand(app_, kSpeeds[id - kCmdSpeed0].second);
        return;
    }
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
        case kCmdExplorer:
            app_.command(Act::ExploreParts);
            break;
        case kCmdNewComponent:
            app_.command(Act::NewComponent);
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
            app_.simulate(Analysis::Type::AC);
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
        case kCmdUndockPalette:
            app_.command(id == kCmdUndockScope ? Act::DetachScope : id == kCmdUndockProps ? Act::DetachProps : Act::DetachPalette);
            syncFloats();
            break;
        case kCmdResetPanels:
            app_.command(Act::ResetPanels);
            syncFloats();
            break;
        case kCmdSimRun:
            app_.command(Act::RunAnalysis);
            break;
        case kCmdSimCancel:
            app_.command(Act::CancelAnalysis);
            break;
        case kCmdReal:
            FrameDesk::run(app_, "rep:parts", 0, 0);
            break;
        case kCmdKeys:
            MessageBoxW(Modal(*this).owner, kKeysText, L"Melange keys", MB_OK | MB_ICONINFORMATION);
            break;
        default: {
            if (layoutCommand(id)) break;
            if (id == kCmdAiSettings) {
                FrameDesk::run(app_, "ai:settings", 0, 0);
                break;
            }
            if (id >= kCmdAi0 && id < kCmdAi0 + static_cast<int>(aiFeatures().size())) {
                FrameDesk::run(app_, std::string("ai:open|") + aiFeatures()[static_cast<size_t>(id - kCmdAi0)].key, 0, 0);
                break;
            }
            if (id >= kCmdSim0 && id < kCmdSim0 + static_cast<int>(analysisChoices().size())) {
                FrameDesk::run(app_, analysisChoices()[static_cast<size_t>(id - kCmdSim0)].cmd, 0, 0);
                break;
            }
            if (id == kCmdExamples) {
                app_.openGallery("*");
                break;
            }
            const std::vector<GalleryArea> areas = galleryAreas("");
            const int i = id - kCmdArea0;
            if (i >= 0 && i < static_cast<int>(areas.size())) app_.openGallery(areas[static_cast<size_t>(i)].group);
            break;
        }
    }
}

}  // namespace ohm