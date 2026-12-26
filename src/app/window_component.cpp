// src/app/window_component.cpp - what the component editor needs of Windows: the clipboard, a file to read, the edit
// box of many lines for the model's text, and the person's own components, Documents\Melange\Libraries\NAME.lib.
#include "window.h"

#include "app_internal.h"
#include "beside.h"
#include "own_component.h"
#include "render_internal.h"  // wide()

#include <shlobj.h>
#include <shobjidl.h>

#include <algorithm>
#include <filesystem>
#include <vector>

namespace ohm {

namespace {

namespace fs = std::filesystem;

fs::path ownFolder() {
    PWSTR docs = nullptr;
    fs::path p;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs))) p = fs::path(docs) / L"Melange" / L"Libraries";
    CoTaskMemFree(docs);
    return p;
}

/// The person's rules for the drawing assistant: every .txt there, in name order.
std::string ownHints(const fs::path& folder) {
    std::vector<fs::path> files;
    std::error_code none;
    for (const fs::directory_entry& f : fs::directory_iterator(folder, none))
        if (f.path().extension() == L".txt") files.push_back(f.path());
    std::sort(files.begin(), files.end());
    std::string all;
    for (const fs::path& f : files) all += readModelText(f) + "\n";
    return all;
}

std::string clipboardText(HWND hwnd) {
    if (!OpenClipboard(hwnd)) return {};
    std::string out;
    if (const HANDLE h = GetClipboardData(CF_UNICODETEXT); h != nullptr)
        if (const auto* t = static_cast<const wchar_t*>(GlobalLock(h)); t != nullptr) {
            out = toUtf8(std::wstring(t, wcsnlen(t, GlobalSize(h) / sizeof(wchar_t))));
            GlobalUnlock(h);
        }
    CloseClipboard();
    return out;
}

LRESULT CALLBACK manyLinesProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR refData) {
    auto* self = reinterpret_cast<Window*>(refData);
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) {   // done typing: the text stays
        SetFocus(GetParent(h));
        return 0;
    }
    if (msg == WM_KEYDOWN && wp == 'A' && (GetKeyState(VK_CONTROL) & 0x8000) != 0) {
        SendMessageW(h, EM_SETSEL, 0, -1);
        return 0;
    }
    if (msg == WM_KEYDOWN && wp == VK_TAB && self->tabText((GetKeyState(VK_SHIFT) & 0x8000) != 0 ? -1 : 1)) return 0;
    if (msg == WM_CHAR && (wp == 27 || wp == 1 || wp == 9)) return 0;   // no beep
    if (msg == WM_GETDLGCODE) return DLGC_WANTALLKEYS;
    if (msg == WM_KILLFOCUS) self->finishText();
    return DefSubclassProc(h, msg, wp, lp);
}

}  // namespace

std::string Window::modelText(ModelFrom from, const std::string& name) {
    if (from == ModelFrom::Clipboard) return clipboardText(hwnd_);
    if (from == ModelFrom::Own) {
        return ownComponent(ownFolder(), name);
    }
    if (from == ModelFrom::Example) return readModelText(fromUtf8(besideProgram("lib")) / L"New component.txt");
    if (from == ModelFrom::Question) return readModelText(fromUtf8(besideProgram("lib")) / L"AI question.txt");
    if (from == ModelFrom::Words) return readModelText(fromUtf8(besideProgram("lib")) / wide("AI " + name + ".txt"));
    if (from == ModelFrom::Hints) {
        if (name.rfind("own", 0) == 0) return ownHints(ownFolder().parent_path() / (name == "own" ? L"Hints" : L"Blocks"));
        return readModelText(fromUtf8(besideProgram("lib")) / (name == "blocks" ? L"Blocks.txt" : L"Hints.txt"));
    }
    if (from == ModelFrom::Services) return readModelText(fromUtf8(besideProgram("lib")) / L"AI services.txt") + "\n" + readModelText(ownFolder().parent_path() / L"AI services.txt");
    Microsoft::WRL::ComPtr<IFileOpenDialog> dlg;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return {};
    const COMDLG_FILTERSPEC filters[] = {{L"SPICE models (*.lib, *.mod, *.sub, *.cir, *.txt)", L"*.lib;*.mod;*.sub;*.cir;*.ckt;*.sp;*.spi;*.mdl;*.txt"}, {L"All files", L"*.*"}};
    dlg->SetFileTypes(2, filters);
    dlg->SetTitle(L"Open a SPICE model");
    const Modal modal(*this);
    if (FAILED(dlg->Show(modal.owner))) return {};
    Microsoft::WRL::ComPtr<IShellItem> item;
    PWSTR path = nullptr;
    if (FAILED(dlg->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) return {};
    const fs::path file(path);
    CoTaskMemFree(path);
    return readModelText(file);
}

bool Window::copyText(const std::string& text) {
    std::string lines;
    for (const char c : text) lines += c == '\n' ? "\r\n" : std::string(1, c);
    const std::wstring w = wide(lines);
    const HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t));
    if (h == nullptr) return false;
    if (void* p = GlobalLock(h); p != nullptr) {
        std::copy_n(w.c_str(), w.size() + 1, static_cast<wchar_t*>(p));
        GlobalUnlock(h);
    }
    bool ok = false;
    if (OpenClipboard(hwnd_)) {
        ok = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, h) != nullptr;   // Windows owns it now
        CloseClipboard();
    }
    if (!ok) GlobalFree(h);
    return ok;
}

std::string Window::saveComponent(const std::string& name, const std::string& text) {
    const fs::path folder = ownFolder(), file = folder / (wide(name) + L".lib");
    if (const std::string wrong = keepComponent(folder, name, text); !wrong.empty()) return wrong;
    loadLibraries();
    const std::u8string u = file.u8string();
    app_.note(LogEntry::Kind::Info, "File", "The component " + name + " is in " + std::string(u.begin(), u.end()));
    return {};
}

std::string Window::saveTip(const std::string& name, const std::string& text) {
    const fs::path folder = ownFolder().parent_path() / L"Hints", file = folder / (wide(name) + L".txt");
    if (const std::string wrong = keepTip(folder, name, text); !wrong.empty()) return wrong;
    const std::u8string u = file.u8string();
    app_.note(LogEntry::Kind::Info, "File", "The tip " + name + " is in " + std::string(u.begin(), u.end()));
    return {};
}

void Window::showText(const Rc& at, const std::string& text) {
    syncDialogs(true);
    const Surface where = surfaceAt(app_.ui, at.x0, at.y0);
    const HWND parent = surfaceWindow(where);
    const Rc area = parent == hwnd_ ? Rc{} : surfaceRect(app_.ui, where);
    const Rc r = { at.x0 - area.x0, at.y0 - area.y0, at.x1 - area.x0, at.y1 - area.y0 };
    if (text_ != nullptr && GetParent(text_) != parent) SetParent(text_, parent);
    if (text_ == nullptr) {
        text_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_CLIPSIBLINGS | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_WANTRETURN, 0, 0, 0, 0, parent, nullptr, instance_, nullptr);
        if (text_ == nullptr) return;
        SetWindowTheme(text_, L"DarkMode_Explorer", nullptr);
        SendMessageW(text_, EM_SETLIMITTEXT, 1000000, 0);
        SetWindowSubclass(text_, manyLinesProc, 1, reinterpret_cast<DWORD_PTR>(this));
    }
    const float s = static_cast<float>(GetDpiForWindow(parent)) / 96.0f;
    if (textFont_ != nullptr) DeleteObject(textFont_);
    textFont_ = CreateFontW(-static_cast<int>(12 * s + 0.5f), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                            L"Consolas");
    if (textFont_ != nullptr) SendMessageW(text_, WM_SETFONT, reinterpret_cast<WPARAM>(textFont_), TRUE);
    std::string lines;
    for (const char c : text) lines += c == '\n' ? "\r\n" : std::string(1, c);
    textOpen_ = true;
    SetWindowTextW(text_, wide(lines).c_str());
    SetWindowPos(text_, HWND_TOP, static_cast<int>((r.x0 + 8) * s), static_cast<int>((r.y0 + 6) * s), static_cast<int>((r.w() - 11) * s), static_cast<int>((r.h() - 12) * s), SWP_SHOWWINDOW);
    SetFocus(text_);
    SendMessageW(text_, EM_SETSEL, 0, 0);
}

bool Window::tabText(int step) {
    if (app_.ui.editKey.rfind("comp:value:", 0) != 0) return false;
    const std::string key = app_.ui.editKey;
    finishText();
    FrameDesk::formTab(app_, key, step);
    return true;
}

void Window::finishText() {
    if (text_ == nullptr || !textOpen_) return;
    textOpen_ = false;
    std::wstring buf(static_cast<size_t>(GetWindowTextLengthW(text_)) + 1, L'\0');
    const int n = GetWindowTextW(text_, buf.data(), static_cast<int>(buf.size()));
    buf.resize(static_cast<size_t>(n > 0 ? n : 0));
    app_.editDone(toUtf8(buf), false);   // hides the box
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void Window::hideText() {
    if (text_ == nullptr) return;
    textOpen_ = false;
    if (GetFocus() == text_) SetFocus(GetParent(text_));
    ShowWindow(text_, SW_HIDE);
}

Datasheet Window::askDatasheet() {
    Microsoft::WRL::ComPtr<IFileOpenDialog> dlg;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return {};
    const COMDLG_FILTERSPEC filters[] = { { L"Datasheets (*.pdf)", L"*.pdf" } };
    dlg->SetFileTypes(1, filters);
    dlg->SetTitle(L"Choose the datasheet");
    const Modal modal(*this);
    if (FAILED(dlg->Show(modal.owner))) return {};
    Microsoft::WRL::ComPtr<IShellItem> item;
    PWSTR path = nullptr;
    if (FAILED(dlg->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) return {};
    const std::wstring file(path);
    CoTaskMemFree(path);
    return readDatasheet(file);
}

}  // namespace ohm
