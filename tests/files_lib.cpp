// tests/files_lib.cpp - the files of the project folder that the tests need, read once before the first test.
#include "../src/core/library.h"

static const bool kRead = [] {
    ohm::setStandardLibrary(ohm::readLibraryFolders({ std::string(MELANGE_SOURCE) + "/lib" }));
    return true;
}();
