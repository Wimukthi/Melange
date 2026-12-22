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
    std::string inside;                        ///< which definition it is: "buck/", "buck/switcher/"; "" at the top level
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

/// A U line (U name nodes... logic outputs=N code=NAME [high= delay= ...]), a logic block whose program is the definition's
/// .code NAME, its first N nodes outputs, the rest inputs, each by the name the line gives it: the line with program=#k
/// for the program, which the builder keeps.
std::string logicBlock(SpiceDeckBuilder& b, const std::map<std::string, std::string>& codes, const std::string& low, int number);
/// An E, G or B line (lower case) with LTspice's Laplace= or PSpice's LAPLACE {} = {}: E or G out+ out- in+ in- laplace=H(s),
/// with a B source for an input that is an expression.  Nothing for any other line.
std::vector<std::vector<std::string>> laplaceLines(const std::string& low, const Scope& scope, int line);

}  // namespace ohm::spicex
