// src/core/library.h - part libraries: SPICE text whose .model lines become models a part can take and whose .subckt
// blocks become subcircuit definitions.  None is compiled in: the parts that come with Melange are the files of the
// lib folder, read the same way as the person's.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "circuit.h"
#include "led.h"
#include "real.h"

namespace ohm {

struct LibraryModel {
    std::string name;                       ///< as the library writes it: "1N4148"
    std::string type;                       ///< the part type it fits: D NPN PNP NMOS PMOS NVDMOS PVDMOS NJFET PJFET
    std::map<std::string, double> params;   ///< that part's parameters, as the SPICE reader makes them from the .model line
};

/// Where a part of a library stands, which is how the parts explorer sorts it.
struct PartPlace {
    std::string group;                      ///< the heading "* === GROUP" before it, else its file's name without the extension
    std::string section;                    ///< the heading "* --- SECTION" before it, up to a ':' ; "": none
    bool own = false;                       ///< from a folder of the person's, not the first of readLibraryFolders
};

struct Library {
    std::vector<LibraryModel> models;
    std::vector<Subcircuit> subckts;
    std::map<std::string, std::string> notes;   ///< lower-case name -> what the part is: the * line before its .model or .subckt
    std::map<std::string, PartPlace> places;    ///< lower-case name -> where it stands
    std::vector<RealKind> realKinds;        ///< the real parts of the .ini files (real.h), in file order
    std::vector<std::string> importNames;   ///< the lines of the "Import names.txt" files, the last folder's first (sch_kicad_names.cpp)
    LedColours leds;                        ///< the lines of the "LED light.txt" files, the last folder's first (led.h)
    std::vector<std::string> warnings;      ///< what could not be read, one sentence each; everything else is kept

    const LibraryModel* model(const std::string& name) const;   ///< by name, whatever its case; null when there is none
    const Subcircuit* subckt(const std::string& name) const;
    const std::string& note(const std::string& name) const;     ///< "" when there is none
    const PartPlace& place(const std::string& name) const;      ///< an empty one when it is not known
    /// The models and definitions of another library; one of the same name replaces the one here.
    void add(const Library& other);
};

/// Reads a library: every .model of a type a part has and every .subckt that the simulator can run.  `dir` is the folder
/// of its .include and .lib lines.  A definition that uses another one of the library, of `others` or of the standard library gets a copy of it
/// inside, so that it stands alone in a drawing.  Never throws: what cannot be read is a warning.
Library readLibrary(const std::string& text, const std::string& dir = std::string(), const Library* others = nullptr);

/// Every .lib .mod and .sub file (and .ini file of real parts) in these folders (not their subfolders), in name order; a folder that does not exist
/// is skipped.  Each warning names its file.
Library readLibraryFolders(const std::vector<std::string>& folders);

/// The library a new editor starts with; the program reads it from its lib folder once, at the start.
const Library& standardLibrary();
void setStandardLibrary(Library lib);

/// The name of a definition as its .subckt line writes it ("TL072"; Subcircuit::name is lower case).
std::string subcktTitle(const Subcircuit& s);

/// Binds a part to a model: its parameters become the model's (every other one back to its default) and
/// Component::model its name.  The part's type must be the model's.
void applyModel(Component& c, const LibraryModel& m);

}  // namespace ohm
