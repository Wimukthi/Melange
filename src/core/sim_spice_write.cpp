// src/core/sim_spice_write.cpp - writeSpice (spice.h): a circuit and its analyses as a SPICE deck that ngspice runs and
// readSpice reads back.  sim_spice_write_parts.cpp writes the parts.  Names become SPICE names: letters, digits, '_' and '.', starting with the element's letter,
// unique whatever their case.  Every semiconductor gets a .model line with all of its parameters.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <set>
#include "library.h"
#include "sim_spice.h"

namespace ohm {
std::string writeSpice(const Circuit& c, const std::vector<Analysis>& analyses, const std::string& title) {
    std::string acSource;
    for (const Analysis& a : analyses)
        if (a.type == Analysis::Type::AC || a.type == Analysis::Type::Noise || (a.type == Analysis::Type::Sens && a.sensAc)) acSource = a.source;

    std::string out = (title.empty() ? std::string("Melange circuit") : title) + "\n";
    std::set<std::string> defs;
    for (const Subcircuit& s : c.subckts)
        if (defs.insert(s.text).second) out += s.text + (s.text.empty() || s.text.back() == '\n' ? "" : "\n");
    std::map<std::string, std::string> parts, nodes;
    out += writeSpiceParts(c, acSource, false, parts, nodes);
    if (c.temp != 27) out += ".temp " + spiceFmt(c.temp) + "\n";
    bool gear = false;
    for (const Analysis& a : analyses) {
        if (a.type == Analysis::Type::OP) out += ".op\n";
        if (a.type == Analysis::Type::DC) {
            if (parts.count(a.part) == 0 || a.param != "offset" || a.sweep.scale != Sweep::Scale::Linear)
                throw CircuitError("Only a linear sweep of a source's value can be written as .dc");
            const double step = a.sweep.points > 1 ? (a.sweep.stop - a.sweep.start) / (a.sweep.points - 1) : 1;
            out += ".dc " + parts[a.part] + " " + spiceFmt(a.sweep.start) + " " + spiceFmt(a.sweep.stop) + " " + spiceFmt(step) + "\n";
        }
        if (a.type == Analysis::Type::Sens)
            out += ".sens " + (a.outputCurrent ? "i(" + parts[a.output] + ")" : "v(" + nodes[a.output] + (a.outputRef.empty() ? "" : "," + nodes[a.outputRef]) + ")") +
                   (a.sensAc ? std::string(" ac ") + (a.sweep.scale == Sweep::Scale::Decade ? "dec" : a.sweep.scale == Sweep::Scale::Octave ? "oct" : "lin") + " " +
                                   std::to_string(a.sweep.points) + " " + spiceFmt(a.sweep.start) + " " + spiceFmt(a.sweep.stop)
                             : std::string()) + "\n";
        if (a.type == Analysis::Type::TF)
            out += ".tf " + (a.outputCurrent ? "i(" + parts[a.output] + ")" : "v(" + nodes[a.output] + (a.outputRef.empty() ? "" : "," + nodes[a.outputRef]) + ")") + " " +
                   parts[a.source] + "\n";
        if (a.type == Analysis::Type::Noise)
            out += ".noise v(" + nodes[a.output] + (a.outputRef.empty() ? "" : "," + nodes[a.outputRef]) + ") " + parts[a.source] + " " +
                   (a.sweep.scale == Sweep::Scale::Decade ? "dec" : a.sweep.scale == Sweep::Scale::Octave ? "oct" : "lin") + " " +
                   std::to_string(a.sweep.points) + " " + spiceFmt(a.sweep.start) + " " + spiceFmt(a.sweep.stop) + "\n";
        if (a.type == Analysis::Type::AC)
            out += std::string(".ac ") + (a.sweep.scale == Sweep::Scale::Decade ? "dec" : a.sweep.scale == Sweep::Scale::Octave ? "oct" : "lin") + " " +
                   std::to_string(a.sweep.points) + " " + spiceFmt(a.sweep.start) + " " + spiceFmt(a.sweep.stop) + "\n";
        if (a.type == Analysis::Type::Tran) {
            out += ".tran " + spiceFmt(a.tstep) + " " + spiceFmt(a.tstop) + " 0 " + spiceFmt(a.tmax > 0 ? a.tmax : a.tstep) + (a.uic ? " uic" : "") + "\n";
            gear = gear || a.gear;
        }
    }
    if (gear) out += ".options method=gear\n";
    return out + ".end\n";
}

std::string writeSpiceSubckt(const Circuit& c, const std::string& name, const std::vector<std::pair<std::string, std::string>>& pins, const std::string& more) {
    std::string out;
    std::set<std::string> defs;
    for (const Subcircuit& s : c.subckts)
        if (defs.insert(s.text).second) out += s.text + (s.text.empty() || s.text.back() == '\n' ? "" : "\n");
    std::map<std::string, std::string> parts, nodes;
    out += ".subckt " + name;
    for (const auto& [node, pin] : pins) {
        nodes[node] = pin;
        out += " " + pin;
    }
    return out + "\n" + more + writeSpiceParts(c, "", true, parts, nodes) + ".ends " + name + "\n";
}

}  // namespace ohm
