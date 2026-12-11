// src/core/sim_spice_expand.h - what the expansion of a deck (sim_spice_subckt.cpp) uses to put parameters into
// expressions and to rename the names of a subcircuit instance (sim_spice_expand.cpp).  Internal to the SPICE reader.
#pragma once
#include <cctype>
#include <map>
#include <string>
#include "sim_spice.h"

namespace ohm::spicex {

using Scope = std::map<std::string, double>;

inline bool identStart(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
inline bool identChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

/// How the names of one subcircuit instance are renamed; the identity at the top level.
struct Names {
    std::string path;                          ///< "x1", "x1.x2"; "" at the top level
    std::map<std::string, std::string> pins;   ///< the definition's pins -> the caller's nodes
    std::map<std::string, std::string> models; ///< the definition's own models -> their instance names
    std::string node(const std::string& n) const {
        if (path.empty() || n == "0") return n;
        const auto it = pins.find(n);
        return it != pins.end() ? it->second : path + "." + n;
    }
    std::string part(const std::string& id) const { return path.empty() || id.empty() ? id : id.substr(0, 1) + "." + path + "." + id; }
    std::string model(const std::string& m) const {
        const auto it = models.find(m);
        return it != models.end() ? it->second : m;
    }
};

/// An expression with every parameter of the scope put in as its value and the names inside v() and i() renamed;
/// names that are not parameters stay as they are.
std::string rewriteExpr(const std::string& e, const Scope& scope, const Names& names);
/// Whether an expression reads the circuit (v() i() time): then it stays an expression, for a B source.
bool dynamic(const std::string& e);
/// The value of an expression of constants and parameters; fails with the line number.
double evalConst(const std::string& text, const Scope& scope, int line);
/// A .param line (lower case) as name=value words without blanks: its values may have blanks, {} and '' in them.
std::vector<std::string> spiceParamWords(const std::string& low);
/// {expr} and 'expr' in a line: a constant becomes its number, an expression of the circuit stays (without spaces).
std::string braces(const std::string& text, const Scope& scope, int line);

}  // namespace ohm::spicex
