// src/app/beside.cpp - see beside.h.
#include "beside.h"

#include "../core/library.h"
#include "../core/schematic.h"

#include <windows.h>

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

void readProgramFiles() {
    std::vector<std::string> warnings;
    addExamples(readExampleFolder(besideProgram("examples"), "", warnings));
    setStandardLibrary(readLibraryFolders({ besideProgram("lib") }));
}

}  // namespace ohm
