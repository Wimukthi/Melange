// tests/files_all.cpp - the files of the project folder that the tests need, read once before the first test.
#include "../src/core/library.h"
#include "../src/core/schematic.h"

static const bool kRead = [] {
    ohm::setStandardLibrary(ohm::readLibraryFolders({ std::string(MELANGE_SOURCE) + "/lib" }));
    std::vector<std::string> warnings;
    ohm::addExamples(ohm::readExampleFolder(std::string(MELANGE_SOURCE) + "/examples", "", warnings));
    return true;
}();
