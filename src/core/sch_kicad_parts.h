// src/core/sch_kicad_parts.h - the mapping of KiCad symbols to parts (sch_kicad_parts.cpp, sch_kicad_sim.cpp).  Internal.
#pragma once
#include <initializer_list>
#include <set>
#include "sch_kicad.h"
#include "sch_kicad_names.h"

namespace ohm::kicad {

std::string upper(const std::string& s);
bool has(const std::string& s, const char* part);
std::string partName(const Symbol& s);   ///< its name in KiCad's library: "LTV-817"
std::string about(const Symbol& s);      ///< its description and keywords, in capitals
/// A pin name without the case and the marks: "~{RESET}" is "reset".
std::string plain(const std::string& name);
/// "a=1 b=\"x y\"" as pairs.
std::vector<std::pair<std::string, std::string>> pairsOf(const std::string& text);

class Mapper {
public:
    Mapper(const Design& design, const std::string& folder, const Library& library) : d(design), dir(folder), lib(library), known(library.importNames) {}

    /// Each adds the Melange parts of a symbol to `out`; false, and nothing added, when it is not one.
    bool simPart(const Symbol& s);      ///< by its Sim fields (sch_kicad_sim.cpp)
    bool addUses(const Symbol& s, Component c, std::vector<Placed::Use> uses, const std::string& idEnd = std::string());
    Component instance(const Subcircuit& def);   ///< an X part of it
    bool plainPart(const Symbol& s);    ///< by its reference, library name, value and pins

    const Design& d;
    const std::string dir;
    const Library& lib;
    const Names known;
    Parts out;
    std::map<std::string, std::string> lefts;   ///< reference -> value of what was not taken
    std::vector<std::string> generic, alike, near, ideal, pots, relays, outputs, byOrder, converters;   ///< for the notes
    std::string ignoredPins(const std::string& ref) const;   ///< "U5 CAP+ CAP-": what the model of a part leaves out; ""

private:
    static std::vector<const Pin*> byNumber(const Symbol& s);
    static const Pin* named(const Symbol& s, std::initializer_list<const char*> names);
    static Placed::Use use(const Pin* p);
    static std::vector<std::string> called(const Pin& p);   ///< the names of a pin, plain; one with a bar ends in n; none when it only has a number
    int fits(const Pin& p, const std::string& ours, const std::string& part) const;   ///< Names::rank of the best of them
    const Pin* pinFor(const Symbol& s, const char* ours) const;
    bool add(const Symbol& s, Component c, const std::vector<const Pin*>& pins, const std::string& idEnd = std::string());
    bool value(const Symbol& s, std::string text, double& v);
    const LibraryModel* model(const std::string& name, const std::vector<std::string>& types);
    const Subcircuit* subckt(const std::string& name);
    bool libraryPart(const Symbol& s, const Subcircuit& def);
    bool semiconductor(const Symbol& s, const std::string& kind, const std::string& idEnd = std::string());
    bool diode(const Symbol& s, const Pin* a, const Pin* k, const std::string& idEnd);
    bool opAmp(const Symbol& s);
    bool logic(const Symbol& s);

    // sch_kicad_chips.cpp
    static std::vector<Symbol> channels(const Symbol& s);
    bool manyInOne(const Symbol& s);
    bool chip(const Symbol& s);
    bool regulator(const Symbol& s);
    bool manyDiodes(const Symbol& s);
    const LibraryModel* nearest(const Symbol& s, const std::vector<std::string>& types);
    // sch_kicad_convert.cpp
    bool converter(const Symbol& s);
    bool module(const Symbol& s);
    // sch_kicad_power.cpp
    bool bridge(const Symbol& s);
    bool relay(const Symbol& s);
    bool shunt(const Symbol& s);
    bool network(const Symbol& s, const char* type);

    // sch_kicad_sim.cpp
    const Library* fileLibrary(const std::string& name);
    std::vector<const Pin*> simPins(const Symbol& s, const std::vector<std::vector<std::string>>& names);
    bool source(const Symbol& s, const std::string& device, const std::string& type, const std::map<std::string, std::string>& params);
    bool card(const Symbol& s, const std::string& primitive, const std::string& text, const std::string& libFile);

    std::set<std::string> ids_;
    std::string end_;                ///< the channel of a chip that is being added: "A"
    std::vector<Symbol> views_;      ///< the channels a relay's contacts were found in
    std::set<std::pair<std::string, std::string>> taken_;   ///< the reference and number of each pin a part has
    std::vector<const Pin*> pair_;   ///< the anode and cathode diode() gives
    std::map<std::string, Library> files_;
};

}  // namespace ohm::kicad
