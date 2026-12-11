// src/core/sch_kicad_parts.h - the mapping of KiCad symbols to parts (sch_kicad_parts.cpp, sch_kicad_sim.cpp).  Internal.
#pragma once
#include <initializer_list>
#include <set>
#include "sch_kicad.h"

namespace ohm::kicad {

std::string upper(const std::string& s);
bool has(const std::string& s, const char* part);
/// A pin name without the case and the marks: "~{RESET}" is "reset".
std::string plain(const std::string& name);
/// "a=1 b=\"x y\"" as pairs.
std::vector<std::pair<std::string, std::string>> pairsOf(const std::string& text);

class Mapper {
public:
    Mapper(const Design& design, const std::string& folder, const Library& library) : d(design), dir(folder), lib(library) {}

    /// Each adds the Melange parts of a symbol to `out`; false, and nothing added, when it is not one.
    bool simPart(const Symbol& s);      ///< by its Sim fields (sch_kicad_sim.cpp)
    bool addUses(const Symbol& s, Component c, std::vector<Placed::Use> uses, const std::string& idEnd = std::string());
    Component instance(const Subcircuit& def);   ///< an X part of it
    bool plainPart(const Symbol& s);    ///< by its reference, library name, value and pins

    const Design& d;
    const std::string dir;
    const Library& lib;
    Parts out;
    std::map<std::string, std::string> lefts;   ///< reference -> value of what was not taken
    std::vector<std::string> generic, alike, ideal, pots;   ///< for the notes

private:
    static std::vector<const Pin*> byNumber(const Symbol& s);
    static const Pin* named(const Symbol& s, std::initializer_list<const char*> names);
    static Placed::Use use(const Pin* p);
    bool add(const Symbol& s, Component c, const std::vector<const Pin*>& pins, const std::string& idEnd = std::string());
    bool value(const Symbol& s, std::string text, double& v);
    const LibraryModel* model(const std::string& name, const std::vector<std::string>& types);
    const Subcircuit* subckt(const std::string& name);
    bool libraryPart(const Symbol& s, const Subcircuit& def);
    bool semiconductor(const Symbol& s, const std::string& kind, const std::string& idEnd = std::string());
    bool diode(const Symbol& s, const Pin* a, const Pin* k, const std::string& idEnd);
    bool opAmp(const Symbol& s);
    bool logic(const Symbol& s);

    // sch_kicad_sim.cpp
    const Library* fileLibrary(const std::string& name);
    std::vector<const Pin*> simPins(const Symbol& s, const std::vector<std::vector<std::string>>& names);
    bool source(const Symbol& s, const std::string& device, const std::string& type, const std::map<std::string, std::string>& params);
    bool card(const Symbol& s, const std::string& primitive, const std::string& text, const std::string& libFile);

    std::set<std::string> ids_;
    std::vector<const Pin*> pair_;   ///< the anode and cathode diode() gives
    std::map<std::string, Library> files_;
};

}  // namespace ohm::kicad
