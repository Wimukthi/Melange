// src/app/beside.h - the folders that come with the program, beside Melange.exe: lib, examples, schemes.
#pragma once
#include <string>

namespace ohm {

/// A folder beside the program, as UTF-8; "" when Windows does not say where the program is.
std::string besideProgram(const std::string& name);

/// Reads the parts (standardLibrary) and the examples that come with the program, for a mode without a window.
void readProgramFiles();
void findLtspice();   ///< a part of it: where LTspice's own files are, for what Open imports

}  // namespace ohm
