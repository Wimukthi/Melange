// src/app/window_examples.cpp - the examples as files: the examples folder beside the program (the build copies the
// source's examples there) and the person's own, Documents\Melange\Examples, read at the start; a file there takes
// the place of the program's example with its key.  The Examples menu opens the
// examples browser (gallery.h), at one of its areas too.
#include "window.h"

#include "beside.h"
#include "gallery.h"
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
    addExamples(readExampleFolder(besideProgram("examples"), "", warnings));
    PWSTR docs = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs)))
        addExamples(readExampleFolder(utf8(std::filesystem::path(docs) / L"Melange" / L"Examples"), "My examples", warnings));
    CoTaskMemFree(docs);
    for (const std::string& w : warnings) app_.note(LogEntry::Kind::Warning, "File", w);
}

HMENU Window::examplesMenu() const {
    const HMENU ex = CreatePopupMenu();
    AppendMenuW(ex, MF_STRING, kCmdExamples, L"Browse the examples...\tCtrl+E");
    AppendMenuW(ex, MF_SEPARATOR, 0, nullptr);
    const std::vector<GalleryArea> areas = galleryAreas("");
    const size_t most = std::min<size_t>(areas.size(), kCmdAreaEnd - kCmdArea0);
    for (size_t i = 1; i < most; ++i) AppendMenuW(ex, MF_STRING, kCmdArea0 + static_cast<int>(i), (wide(areas[i].name) + L"\t" + std::to_wstring(areas[i].count)).c_str());
    return ex;
}

}  // namespace ohm
