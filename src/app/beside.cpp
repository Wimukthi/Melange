// src/app/beside.cpp - see beside.h.
#include "beside.h"

#include "../core/library.h"
#include "../core/sch_deck.h"

#include <windows.h>
#include <shlobj.h>

#include <filesystem>
#include <vector>

namespace ohm {

std::string besideProgram(const std::string& name) {
    std::wstring exe(32768, L'\0');
    const DWORD n = GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size()));
    if (n == 0 || n >= exe.size()) return {};
    exe.resize(n);
    const std::u8string u = (std::filesystem::path(exe).parent_path() / name).u8string();
    return std::string(u.begin(), u.end());
}

namespace {

/// The folders where LTspice, the new one and the old one, keeps its symbols and models on this computer.
std::vector<std::string> ltspiceFolders() {
    std::vector<std::string> out;
    const auto add = [&](REFKNOWNFOLDERID id, const char* below) {
        PWSTR at = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_DONT_VERIFY, nullptr, &at))) {
            const std::filesystem::path dir = std::filesystem::path(at) / below;
            std::error_code ec;
            if (std::filesystem::is_directory(dir, ec)) {
                const std::u8string u = dir.u8string();
                out.emplace_back(u.begin(), u.end());
            }
        }
        CoTaskMemFree(at);
    };
    add(FOLDERID_LocalAppData, "LTspice/lib");
    add(FOLDERID_Documents, "LTspice/lib");
    add(FOLDERID_Documents, "LTspiceXVII/lib");
    add(FOLDERID_ProgramFiles, "LTC/LTspiceXVII/lib");
    return out;
}

}  // namespace

void findLtspice() { setLtspiceFiles({ ltspiceFolders(), besideProgram("lib/ltspice-symbols.txt") }); }

void readProgramFiles() {
    findLtspice();
    std::vector<std::string> warnings;
    addExamples(readExampleFolder(besideProgram("examples"), "", warnings));
    setStandardLibrary(readLibraryFolders({ besideProgram("lib") }));
}

}  // namespace ohm
