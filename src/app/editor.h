// src/app/editor.h - the document and everything that edits it.  No Windows headers.  FIXED CONTRACT: do not edit.
#pragma once
#include <memory>
#include <string>
#include <vector>
#include "../core/library.h"
#include "../core/schematic.h"

namespace ohm {

/// A position in grid units, not rounded: what the mouse points at.
struct Vec { double x = 0, y = 0; };

struct Hit {
    enum class Type { None, Part, Pin, Wire } type = Type::None;
    int index = -1;                 ///< into parts or wires
    int pin = -1;                   ///< Type::Pin only
};

/// One editable value of a part, for the properties panel.
struct Field {
    std::string key, label;         ///< "id" "Name", then the ParamDef name and label: "value" "Resistance", "wave" "Waveform", "closed" "State"
    std::string unit;               ///< "Ohm", "V", "Hz", "%" ...
    std::string text;               ///< formatted for display, e.g. "4.7k", "Sine", "Closed"
    bool choice = false;            ///< a list of options (Editor::fieldOptions) instead of typing
};

class Editor {
public:
    Editor();
    ~Editor();

    /// The drawing shown: the document, with the parts and wires of the sheet shown in place of the main drawing's.
    const Schematic& doc() const;
    /// The document itself, for the file and the simulator: the main drawing in parts and wires, every sheet in sheets.
    Schematic whole() const;

    // Sheets (editor_sheets.cpp).  Every edit acts on the sheet shown; undo and redo show the sheet they change.
    const std::string& sheet() const;                           ///< the name of the sheet shown, "" for the main drawing
    std::vector<std::string> path() const;                      ///< the ids of the blocks it was entered through
    std::vector<std::string> pathSheets() const;                ///< and their sheets
    std::string prefix() const;                                 ///< what the ids of its parts have before them in the simulator: "X1.X2."
    std::vector<std::string> instances() const;                 ///< the prefixes of every block that holds the sheet shown
    std::vector<std::string> probeIds() const;                  ///< every probe of the document, as Netlist::probeIds
    bool show(const std::vector<std::string>& ids);             ///< goes down these blocks from the main drawing; false: stops where one is missing
    bool locate(const std::vector<std::string>& ids) const;     ///< these blocks and then a part
    std::vector<std::string> sheetNames() const;
    /// The selected parts, and the wires only they use, become a sheet; its block takes their place.  What they were
    /// connected to becomes ports, joined by net labels.  One undo step; false with a reason.
    bool makeSheet(std::string& error);
    bool renameSheet(const std::string& from, const std::string& to, std::string& error);   ///< every block of it follows
    Part blockGhost(const std::string& sheet) const;            ///< a block of that sheet, at 0, 0
    void load(Schematic s);                                     ///< new document: clears selection, undo history and the dirty flag
    void adopt(Schematic s);                                    ///< this document in place of the one there, as one undo step; the same sheet stays shown when it is there
    bool dirty() const;                                         ///< differs from the last load() or markSaved(), also correct after undo and redo
    void markSaved();
    int structureRevision() const;                              ///< grows when parts, positions or wires change (the simulation must restart)
    int valueRevision() const;                                  ///< grows when only a value of a part changed (Simulator::update is enough)

    // Selection.  Indices stay valid until the document changes.
    const std::vector<int>& selectedParts() const;              ///< sorted
    const std::vector<int>& selectedWires() const;              ///< sorted
    void clearSelection();
    void selectAll();
    void selectThese(std::vector<int> parts, std::vector<int> wires);
    void selectPart(int index);                                 ///< that part alone (editor_annotate.cpp)
    void click(Vec at, bool toggle);                            ///< selects what hit() finds; nothing there: clears unless toggle
    void selectBox(Vec a, Vec b, bool add);                     ///< parts whose centre and wires whose two ends lie inside
    /// What is at a position.  Pins within 0.45 first, then part symbols (their bounding box), then wires within 0.35.
    Hit hit(Vec at) const;

    // Editing.  Every call that changes something is one undo step.  Nothing changed: no undo step.
    /// `type` is a TypeInfo name (ignored for Ground and Probe).  Writes every parameter of the type into params, with
    /// sensible values for placing (a V or I is a 1 V sine); the next free id from TypeInfo::idPrefix (GND, P for the
    /// markers); returns the index and selects it.
    /// `model`: the library model (or the X's subcircuit) it takes; "" or one the library does not have: none (the first).
    /// An X with model "sheet:" is the block of a new sheet, with "sheet:NAME" of that one (-1 when it would hold
    /// itself).  A Label with model "port" is a port.
    /// `model`: a library model; for a probe the part whose current it measures ("" for its net's voltage).
    int place(Part::Type what, const std::string& type, Pt at, int rot, const std::string& model = std::string());
    void addWire(Pt a, Pt b, bool horizontalFirst, bool bus = false);             ///< straight, or two wires with one corner; a == b: nothing
    void deleteSelection();
    void rotateSelection();                                     ///< one part: about its own centre; several: the group about its centre (rounded to the grid), wires included
    void mirrorSelection();                                     ///< left to right: one part about its own centre, several about the group's
    /// Moving: beginMove, any number of moveBy with the TOTAL offset since beginMove, then endMove.  All of it is one undo step; cancelMove restores the start.
    /// Wire ends that touch a pin of a moved part follow it.  A wire that would become diagonal is split into two with a corner; nothing is ever diagonal.
    void beginMove();
    void moveBy(int dx, int dy);
    void endMove();
    void cancelMove();
    void copy();                                                ///< to an internal clipboard
    void paste(Pt offset);                                      ///< new ids, the copies become the selection
    void insert(const Schematic& block, Pt offset);             ///< as paste, with these parts; what was copied stays
    void duplicate() { copy(); paste({2, 2}); }
    bool canPaste() const;                                      ///< something was copied
    bool canUndo() const;
    bool canRedo() const;
    void undo();
    void redo();

    // Values.
    void setLibrary(Library lib);                               ///< the models and subcircuits parts can take (built-in by default)
    const Library& library() const;
    /// The library has a component of this name anew: the drawing's parts of it take it, when its pins are still the same.
    /// One undo step; returns how many parts.
    int renewComponent(const std::string& name);
    std::vector<Field> fields(int part) const;                  ///< id first ("id" "Name"), then the type's ParamDefs in order, those whose onlyIf condition holds
    /// Text typed by the user ("4k7", "10 uF", a new name).  Choice fields: "" steps to the next option.  False with a short reason for bad input; then nothing changes.
    /// Numbers are typed in display units (ParamDef::display); choices and flags also accept an option name or "0"/"1".
    /// The result must pass checkComponent.
    bool setField(int part, const std::string& key, const std::string& text, std::string& error);
    /// The C program of a microcontroller, right or wrong: the simulation says what is wrong with it.
    /// programOf: what its field shows ("42 lines", "none yet"); "" for any other part.
    std::string programOf(int part) const;
    bool setProgram(int part, const std::string& text, std::string& error);
    /// What a choice field's list offers, as setField and setAnalysisField take it, and the one of a part's now (editor_options.cpp).
    std::vector<std::string> fieldOptions(int part, const std::string& key) const;
    std::string fieldOption(int part, const std::string& key) const;
    std::vector<std::string> analysisOptions(int i, const std::string& key) const;
    void stepField(int part, const std::string& key, int steps);///< mouse wheel, by the ParamDef's Wheel rule
    void setReal(bool on);                                      ///< Real mode on or off (Schematic::real); one undo step
    bool real() const;
    void setGhosts(bool on);                                    ///< tolerance ghosts on or off (Schematic::ghosts); one undo step
    void toggleSwitch(int part);                                ///< flips "closed" of a Switch; one undo step
    /// Annotation: every part whose id is its prefix and a number gets the next number of its prefix in reading order
    /// (by rows top to bottom, then left to right); other names stay, and no new id takes one of them.  The parts and
    /// analyses that name a part (refs, source, output, the part of a DC sweep, node names "R1.1") follow.  One undo
    /// step; returns how many ids changed.
    int renumber();

    // Analyses (Schematic::analyses, sch_analysis.h).  Each change is one undo step and changes neither revision.
    int addAnalysis(const Analysis& a);                         ///< at the end; returns its index
    void removeAnalysis(int i);
    std::vector<Field> analysisFields(int i) const;             ///< its settings (analysisParams), numbers formatted, choices by name
    /// Typed text; a choice "" steps to the next option.  The result must pass checkAnalysis; false with a reason.
    bool setAnalysisField(int i, const std::string& key, const std::string& text, std::string& error);
    void stepAnalysisField(int i, const std::string& key, int steps);   ///< the wheel: numbers by 25 % a step, choices to the next
private:
    struct Impl;
    std::unique_ptr<Impl> p;
};

/// Bounding box of a part's symbol including its pins, in grid units, rotation applied.
struct Box { double x0 = 0, y0 = 0, x1 = 0, y1 = 0; };
Box partBox(const Part& p);
/// The length in grid units of a Label's tag or a Note's text: 0.36 a character (a label's text is drawn 0.6 grid
/// units high, a note's 0.7, and shrinks to fit), plus the tag's point for a label.
double annotationWidth(const Part& p);

}  // namespace ohm
