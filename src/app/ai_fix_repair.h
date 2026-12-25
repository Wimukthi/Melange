// src/app/ai_fix_repair.h - a repair's lines being done on a copy of the circuit (fixApply of ai_fix_lines.h).  Each net
// is kept as the set of its pins, so that a net told to the AI stays the same net while the drawing around it changes.
// ai_fix_refs.cpp: what the names in a line stand for; ai_fix_apply.cpp: what each line does.  Internal to these.
#pragma once
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "ai_fix_lines.h"
#include "ai_fix_paper.h"

namespace ohm::fix {

struct Net {
    FixPins pins;
    std::string label;                          ///< what a net label calls it
    bool ground = false;
    int same = -1;                              ///< joined to that net, which has its pins now
};

/// One sheet being repaired.  Its net 0 is ground.
struct Desk {
    std::string prefix;
    std::vector<Part>* parts = nullptr;
    std::vector<Wire>* wires = nullptr;
    std::vector<Net> nets;
};

/// Why a line cannot be done: what a line's function throws.
struct Refuse { std::string why; };

/// What a pin's or a net's name stands for.
struct Ref {
    Desk* desk = nullptr;
    size_t net = 0;
    FixPin pin;                                 ///< when it is a pin
    bool isPin = false;
};

std::string lower(std::string s);
size_t follow(const Desk& d, size_t net);       ///< the net it is now, after joining
const Part* partOf(const Desk& d, const std::string& id);   ///< whatever the case, null for none
size_t netOf(const Desk& d, const FixPin& pin);
std::string says(const Ref& r);                 ///< for people: "R1 pin 1", "OUT", "ground"

class Repair {
public:
    Repair(const Schematic& whole, const Library& lib, const FixNames& names);
    void line(FixLine& l);                      ///< does it, or throws Refuse
    Schematic& schematic() { return s_; }
    std::vector<std::string> fresh;             ///< new parts on the main drawing

private:
    Desk& desk(std::vector<std::string>& way);  ///< the sheet the blocks at the front of a name lead to; takes them off it
    Ref ref(const std::string& written, bool pinOnly = false);
    std::pair<Desk*, const Part*> part(const std::string& written);

    void ground(FixLine& l);
    void connect(FixLine& l);
    void disconnect(FixLine& l);
    void add(FixLine& l);
    void insert(FixLine& l);
    void remove(FixLine& l);
    void swap(FixLine& l);
    void probe(FixLine& l);

    void merge(Desk& d, size_t into, size_t from);
    void takeOff(const Ref& r);                 ///< the pin's own net is then the desk's last
    Part made(FixLine& l, const Desk& d);       ///< the new part of an ADD or INSERT, without a place

    Schematic s_;
    const Library& lib_;
    const FixNames& names_;
    std::vector<std::unique_ptr<Desk>> desks_;
    std::map<std::string, std::pair<Desk*, size_t>> first_;   ///< a node's name at the start -> its net
    Desk* last_ = nullptr;                      ///< the sheet the line before spoke of
};

}  // namespace ohm::fix
