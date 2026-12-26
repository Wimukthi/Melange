// src/core/sch_sketch.h - an Arduino sketch from its folder as one program: its tabs (.ino), its own headers in the place
// of their #include, and its .cpp and .c files.
#pragma once
#include <string>
#include <vector>

namespace ohm {

struct Sketch {
    std::string name;                 ///< "Blink"
    std::string text;
    std::vector<std::string> files;   ///< whose text it has, the main one first
    std::string error;                ///< why there is none, "" when there is
};
/// Whether the path is of a sketch (.ino, .pde) or of a C program (.c, .cpp).
bool isSketch(const std::string& path);
/// Reads the sketch this file is of (UTF-8).  The other files of its folder belong to it when a tab there has the name
/// of the folder, as Arduino wants it; a header it includes comes from the folder in any case.
Sketch readSketch(const std::string& path);

}  // namespace ohm
