// src/core/sim_c_lex.h - the tokens of a C program, after its preprocessor lines.  See sim_c.h.
#pragma once
#include <cstdint>
#include <set>
#include <string>
#include <vector>
#include "sim_c.h"

namespace ohm::sim {

/// Thrown by the parts of the compiler at the first thing that cannot be read.
struct CStop {
    CProblem problem;
};

struct CToken {
    enum class Kind { End, Name, Int, Float, Char, Text, Sign } kind = Kind::End;
    std::string text;                ///< a text's characters, without quotes and with its escapes done
    std::int64_t value = 0;
    double real = 0;
    bool isUnsigned = false, isLong = false, isSingle = false, spaced = false;   ///< spaced: a blank before it
    int line = 1, column = 1;
    std::set<std::string> hidden;    ///< macros it came out of, which it does not name again
};

[[noreturn]] void cStop(const CToken& t, const std::string& text);
/// The tokens of a text as they stand, an End last; `lines`: with a Sign "\n" at the end of every line.  Throws CStop.
std::vector<CToken> cRead(const std::string& text, int line, bool lines);
/// The program's tokens with macros replaced and #if done, an End last.  Throws CStop.
std::vector<CToken> cTokens(const std::string& text, const CChip& chip, std::vector<CProblem>& problems);

/// What every program begins with: the names a compiler's own headers have.
extern const char* const kCHeader;

}  // namespace ohm::sim
