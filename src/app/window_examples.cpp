// src/app/window_examples.cpp - the examples as files: the examples folder beside the program (the build copies the
// source's examples there) and the person's own, Documents\Melange\Examples, read at the start; a file there takes
// the place of the built-in example with its key.  The Examples menu has a submenu for each folder.
#include "window.h"

#include "render_internal.h"  // wide()

#include <shlobj.h>

#include <algorithm>
#include <filesystem>

namespace ohm {

void Window::loadExamples() {
    auto utf8 = [](const std::filesystem::path& p) {
        const std::u8string u = p.u8string();
        return std::string(u.begin(), u.end());
    };
    std::vector<std::string> warnings;
    wchar_t exe[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, exe, MAX_PATH) > 0)
        addExamples(readExampleFolder(utf8(std::filesystem::path(exe).parent_path() / L"examples"), "", warnings));
    PWSTR docs = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs)))
        addExamples(readExampleFolder(utf8(std::filesystem::path(docs) / L"Melange" / L"Examples"), "My examples", warnings));
    CoTaskMemFree(docs);
    for (const std::string& w : warnings) app_.note(LogEntry::Kind::Warning, "File", w);
}

HMENU Window::examplesMenu() const {
    const HMENU ex = CreatePopupMenu();
    const std::vector<Example>& list = examples();
    std::vector<std::pair<std::string, HMENU>> groups;   // in the order they first come
    const size_t most = std::min<size_t>(list.size(), kCmdSim0 - kCmdExample0);
    for (size_t i = 0; i < most; ++i) {
        const Example& e = list[i];
        HMENU into = ex;
        if (!e.group.empty()) {
            auto it = std::find_if(groups.begin(), groups.end(), [&](const auto& g) { return g.first == e.group; });
            if (it == groups.end()) {
                groups.emplace_back(e.group, CreatePopupMenu());
                it = groups.end() - 1;
            }
            into = it->second;
        }
        AppendMenuW(into, MF_STRING, kCmdExample0 + static_cast<int>(i), wide(e.name).c_str());
    }
    for (const auto& [name, menu] : groups) AppendMenuW(ex, MF_POPUP, reinterpret_cast<UINT_PTR>(menu), wide(name).c_str());
    return ex;
}

}  // namespace ohm
