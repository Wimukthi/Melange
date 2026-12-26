// src/app/window_settings.cpp - Melange.ini beside the program: the settings, and how the window was left ([window]).
// Installed in Program Files, or where its folder cannot be written, the file is in %LOCALAPPDATA%\Melange.  Also the window's own parts of
// the colours: the title bar and the menus.
#include "window.h"

#include "beside.h"
#include "render_internal.h"  // wide()

#include <shlobj.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace ohm {

namespace {

namespace fs = std::filesystem;

std::string utf8(const fs::path& p) {
    const std::u8string u = p.u8string();
    return std::string(u.begin(), u.end());
}

fs::path exeFolder() {
    wchar_t exe[2048] = {};
    return GetModuleFileNameW(nullptr, exe, 2048) > 0 ? fs::path(exe).parent_path() : fs::path();
}

/// %LOCALAPPDATA%\Melange, or a folder below it.
fs::path localFolder(const wchar_t* name = L"Melange") {
    PWSTR base = nullptr;
    fs::path p;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &base))) p = fs::path(base) / name;
    CoTaskMemFree(base);
    return p;
}

std::string readAll(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream text;
    if (in) text << in.rdbuf();
    return text.str();
}

/// Through a temporary file, so that a crash never leaves half a file.
bool writeAll(const fs::path& file, const std::string& text) {
    fs::path tmp = file;
    tmp += L".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << text;
        out.close();
        if (!out) return false;
    }
    std::error_code ec;
    fs::rename(tmp, file, ec);
    return !ec;
}

/// Where the settings and the person's schemes are written: the first that can be.
std::vector<fs::path> ownFolders() {
    if (programInstalled()) return { localFolder() };
    return { exeFolder(), localFolder() };
}

}  // namespace

void darkTitle(HWND w) {
    if (w == nullptr) return;
    const BOOL dark = theme::dark() ? TRUE : FALSE;   // attribute 19 is the same setting on older Windows
    if (FAILED(DwmSetWindowAttribute(w, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark))))
        DwmSetWindowAttribute(w, static_cast<DWMWINDOWATTRIBUTE>(19), &dark, sizeof(dark));
}

/// Before the main window exists.
void Window::loadSettings() {
    std::vector<std::string> warnings;
    readSchemes(utf8(exeFolder() / L"schemes"), warnings);
    readSchemes(utf8(localFolder() / L"schemes"), warnings);
    if (keepLayout_) {
        std::vector<fs::path> places = ownFolders();
        if (programInstalled()) places.push_back(localFolder(L"Programs\\Melange"));   // where 0.9.0 and before were installed
        std::string text;
        for (const fs::path& p : places)
            if (text.empty()) text = readAll(p / L"Melange.ini");
        const Ini ini = parseIni(text);
        readSettings(ini, app_.ui.prefs);
        std::string layout = "Melange layout 1\n";
        if (const auto it = ini.find("window"); it != ini.end())
            for (const auto& [key, value] : it->second) layout += key + " " + value + "\n";
        if (ini.empty()) layout = readAll(localFolder() / L"layout.txt");   // as it was kept before there was an .ini
        takeLayout(layout);
    }
    applyTheme(app_.ui.prefs);
    seenSettings_ = app_.ui.prefs;
    for (const std::string& w : warnings) app_.note(LogEntry::Kind::Warning, "File", w);
}

void Window::saveSettings() {
    if (!keepLayout_) return;
    app_.ui.prefs.lastFile = app_.path();
    Ini ini = settingsIni(app_.ui.prefs);
    std::istringstream layout(formatLayout(layoutNow()));
    std::string line;
    std::getline(layout, line);   // its heading
    while (std::getline(layout, line))
        if (const size_t sp = line.find(' '); sp != std::string::npos) ini["window"][line.substr(0, sp)] = line.substr(sp + 1);
    const std::string text = "; Melange's settings.  The program writes this file when it closes and whenever a setting changes.\n\n" + formatIni(ini);
    for (const fs::path& folder : ownFolders()) {
        std::error_code ec;
        fs::create_directories(folder, ec);
        if (writeAll(folder / L"Melange.ini", text)) return;
    }
}

bool Window::saveScheme(const std::string& name, const std::string& text) { return writeOwn(L"schemes", name, text); }

void Window::loadLayouts() {
    layouts_.clear();
    std::vector<std::string> warnings;
    readLayouts(utf8(exeFolder() / L"layouts"), layouts_, warnings);
    readLayouts(utf8(localFolder() / L"layouts"), layouts_, warnings);
    for (const std::string& w : warnings) app_.note(LogEntry::Kind::Warning, "File", w);
}

/// A file NAME.ini of the person's in that folder: beside the program, or where it cannot be, in %LOCALAPPDATA%\Melange.
bool Window::writeOwn(const wchar_t* into, const std::string& name, const std::string& text) {
    const fs::path file = wide(name) + L".ini";
    for (const fs::path& folder : ownFolders()) {
        std::error_code ec;
        fs::create_directories(folder / into, ec);
        if (writeAll(folder / into / file, text)) return true;
    }
    return false;
}

void Window::settingsChanged() {
    const Settings& now = app_.ui.prefs;
    const bool colours = now.scheme != seenSettings_.scheme || now.colours != seenSettings_.colours;
    const bool libraries = now.libraries != seenSettings_.libraries;
    seenSettings_ = now;
    if (colours) themeChanged();
    if (libraries) loadLibraries();
    saveSettings();
}

/// The title bars and menus in the colours of now.
void Window::themeChanged() {
    if (editBrush_ != nullptr) DeleteObject(editBrush_);
    editBrush_ = nullptr;
    if (hwnd_ == nullptr) return;
    rebuildMenu();
    std::vector<HWND> all = { hwnd_ };
    for (const Float& f : floats_) all.push_back(f.hwnd);
    for (const Float& f : dialogs_) all.push_back(f.hwnd);
    for (const HWND w : all) {
        darkTitle(w);
        if (w != nullptr) SetWindowPos(w, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
}

void Window::rebuildMenu() {
    if (hwnd_ == nullptr) return;
    const HMENU old = GetMenu(hwnd_);
    const HBRUSH oldBrush = menuBrush_;
    buildMenu();
    menuBrush_ = nullptr;
    darkenMenus();
    if (old != nullptr) DestroyMenu(old);
    if (oldBrush != nullptr) DeleteObject(oldBrush);
    DrawMenuBar(hwnd_);
}

}  // namespace ohm
