// src/app/beside.cpp - see beside.h.
#include "beside.h"

#include "../core/sch_code.h"
#include "../core/kind.h"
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

bool isBelow(const std::wstring& path, const std::wstring& folder) {
    size_t n = folder.size();
    while (n > 0 && folder[n - 1] == L'\\') --n;
    return n > 0 && path.size() > n + 1 && path[n] == L'\\' &&
           CompareStringOrdinal(path.c_str(), static_cast<int>(n), folder.c_str(), static_cast<int>(n), TRUE) == CSTR_EQUAL;
}

bool programInstalled() {
    static const bool installed = [] {
        std::wstring exe(32768, L'\0');
        exe.resize(GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size())));
        PWSTR at = nullptr;
        const bool below = SUCCEEDED(SHGetKnownFolderPath(FOLDERID_ProgramFiles, KF_FLAG_DONT_VERIFY, nullptr, &at)) && isBelow(exe, at);
        CoTaskMemFree(at);
        return below;
    }();
    return installed;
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
    setComponentKinds(readKindFolders({ besideProgram("kinds") }, warnings));
    readCodeSamples({ besideProgram("lib/Code") }, warnings);
}

}  // namespace ohm
