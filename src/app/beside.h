// src/app/beside.h - the folders that come with the program, beside Melange.exe: lib, examples, schemes.
#pragma once
#include <string>

namespace ohm {

/// A folder beside the program, as UTF-8; "" when Windows does not say where the program is.
std::string besideProgram(const std::string& name);

/// Is the program installed, below Program Files?  Then nothing is written beside it, also not when it runs as
/// administrator: the settings are each person's own, in %LOCALAPPDATA%\Melange.
bool programInstalled();
/// Is `path` below `folder`?  Whole names, in any case ("C:\Program Files (x86)\M" is not below "C:\Program Files").
bool isBelow(const std::wstring& path, const std::wstring& folder);

/// Reads the parts (standardLibrary) and the examples that come with the program, for a mode without a window.
void readProgramFiles();
void findLtspice();   ///< a part of it: where LTspice's own files are, for what Open imports

}  // namespace ohm
