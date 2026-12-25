// tests/files_all.cpp - the files of the project folder that the tests need, read once before the first test.
#include "../src/core/kind.h"
#include "../src/core/library.h"
#include "../src/core/sch_code.h"
#include "../src/core/schematic.h"

#include <cstdio>

static const bool kRead = [] {
    ohm::setStandardLibrary(ohm::readLibraryFolders({ std::string(MELANGE_SOURCE) + "/lib" }));
    std::vector<std::string> warnings;
    ohm::setComponentKinds(ohm::readKindFolders({ std::string(MELANGE_SOURCE) + "/kinds" }, warnings));
    ohm::readCodeSamples({ std::string(MELANGE_SOURCE) + "/lib/Code" }, warnings);
    for (const std::string& w : warnings) std::printf("%s\n", w.c_str());
    ohm::addExamples(ohm::readExampleFolder(std::string(MELANGE_SOURCE) + "/examples", "", warnings));
    return true;
}();
