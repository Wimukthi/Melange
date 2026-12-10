// src/core/sch_examples.h - internal: the example files built into the program.  CMakeLists.txt writes
// examples_embedded.cpp in the build folder from examples/**/*.ohm; sch_examples.cpp reads them.
#pragma once
#include <cstddef>

namespace ohm::detail {

struct EmbeddedFile {
    const char* path;              ///< relative to examples/, with '/': "01-Basic/01-rc-charge.ohm"
    const unsigned char* data;
    std::size_t size;
};
extern const EmbeddedFile kExampleFiles[];
extern const std::size_t kExampleFileCount;

}  // namespace ohm::detail
