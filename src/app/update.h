// src/app/update.h - updates: what a GitHub release says, and whether a download is what it says.  Adapted from
// AxiomCompress's updater (src/gui/update_checker.cpp).  window_update.cpp does the asking and the installing.
#pragma once
#include <string>

namespace ohm {

struct Release {
    std::string version;        ///< "0.9.0"
    std::string url;            ///< the installer's
    std::string digest;         ///< "sha256:..." of the installer, as the release says
    std::string file;           ///< the installer's name
};

/// -1, 0 or 1: an older, equal or newer version ("v0.8.0", "0.8.0.1"); 0 also when one does not read.
int compareVersions(const std::string& a, const std::string& b);
/// "owner/name" of plain letters, digits, - _ and .
bool validRepository(const std::string& repository);
/// The newest release in the answer of GitHub's releases/latest.  True: newer than `current` and with an installer that
/// can be checked; else `message` says why not ("" when there is simply nothing newer).
bool readRelease(const std::string& json, const std::string& repository, const std::string& current, Release& out, std::string& message);
/// The SHA-256 of bytes in hex, "" when it cannot be made.
std::string sha256(const std::string& bytes);
/// True when the bytes are what the release's digest says.  No digest: false.
bool digestFits(const std::string& bytes, const std::string& digest);

}  // namespace ohm
