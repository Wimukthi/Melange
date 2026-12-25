// src/core/sch_hints_circuit.h - a drawing as the assistant's rules look at it (sch_hints_find.cpp): the parts of the
// sheet with their nets, how many pins a net has, which nets a battery holds at a voltage.  Internal to these.
#pragma once
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "library.h"
#include "schematic.h"

namespace ohm::hints {

struct Placed {
    const Part* part = nullptr;
    std::vector<std::string> nodes;
    std::string note;                           ///< what the library says about its model
};

struct Circuit {
    Circuit(const Library& lib, const Schematic& whole, const std::string& prefix);   ///< throws CircuitError when it cannot be read
    Circuit(const Circuit&) = delete;
    Circuit& operator=(const Circuit&) = delete;
    std::string nodeOf(const std::string& part, int pin) const;   ///< "" for none

    Schematic s;                                ///< as drawn: not in Real mode, and with a ground
    std::vector<Placed> placed;                 ///< they point into s
    std::unordered_map<std::string, std::vector<int>> onNet;
    std::unordered_map<std::string, int> pins;
    std::unordered_map<std::string, double> volts;   ///< steady ones
    std::set<std::string> signals;              ///< nets that a source moves
    int grounds = 0;
    double supply = 0;                          ///< the highest battery voltage

private:
    void voltages(const std::vector<Component>& parts);
};

/// A setting of a part, or what follows from it: a source's dc, high and low, a diode's vf.  NaN when it has none.
double ownValue(const Component& c, const std::string& name);

}  // namespace ohm::hints
