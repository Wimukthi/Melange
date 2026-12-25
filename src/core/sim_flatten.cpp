// src/core/sim_flatten.cpp - subcircuit definitions (makeSubcircuit, circuit.h) and the flattening of X parts
// (flatten, sim_system.h).  Every X part becomes one X line of a SPICE deck that also holds every definition; the
// SPICE reader expands it (sim_spice_subckt.cpp) and its parts come back renamed after the X part.
#include "sim_system.h"

#include <cctype>
#include <set>
#include "sim_expr.h"
#include "sim_micro.h"
#include "sim_spice.h"

namespace ohm {

Subcircuit makeSubcircuit(const std::string& text) {
    for (const SpiceLogical& l : spiceLogicalLines(text, nullptr)) {
        const std::vector<std::string> t = spiceTokens(spiceTightEquals(spiceLower(l.text)));
        if (t.empty() || t[0] != ".subckt") continue;
        if (t.size() < 3) throw CircuitError("line " + std::to_string(l.number) + ": .subckt needs a name and pins");
        Subcircuit s;
        s.name = t[1];
        s.text = text;
        for (size_t k = 2; k < t.size(); ++k) {
            if (t[k] == "params:") continue;
            const size_t eq = t[k].find('=');
            if (eq == std::string::npos) {
                s.pins.push_back(t[k]);
                continue;
            }
            std::string v = t[k].substr(eq + 1);
            if (v.size() >= 2 && (v.front() == '{' || v.front() == '\'')) v = v.substr(1, v.size() - 2);
            double value = 0;
            if (!spiceNumber(v, value)) {
                try {
                    value = sim::Expression(v).eval(nullptr, 0.0, nullptr);
                } catch (const CircuitError&) {
                    throw CircuitError(s.name + ": the default of " + t[k].substr(0, eq) + " is not a number");
                }
            }
            s.params[t[k].substr(0, eq)] = value;
        }
        if (s.pins.empty()) throw CircuitError(s.name + ": a subcircuit needs pins");
        return s;
    }
    throw CircuitError("The text has no .subckt line");
}

namespace sim {
namespace {

const char kInst[] = "xmelange", kPin[] = "melangepin";

/// The names of the reader's result back in the circuit's terms: "xmelangeI." (and a part letter before it, "r.")
/// becomes the X part's id and a dot; "melangepinI_K" the node of its pin K.
std::string rename(const std::string& s, const std::vector<const Component*>& xs) {
    std::string out;
    for (size_t p = 0; p < s.size();) {
        const bool inst = s.compare(p, sizeof kInst - 1, kInst) == 0, pin = s.compare(p, sizeof kPin - 1, kPin) == 0;
        if (!inst && !pin) {
            out += s[p++];
            continue;
        }
        size_t q = p + (inst ? sizeof kInst : sizeof kPin) - 1;
        size_t i = 0, k = 0;
        const size_t d0 = q;
        while (q < s.size() && std::isdigit(static_cast<unsigned char>(s[q]))) i = i * 10 + static_cast<size_t>(s[q++] - '0');
        bool ok = q > d0 && i < xs.size();
        if (ok && inst) ok = q < s.size() && s[q] == '.';
        if (ok && pin) {
            ok = q < s.size() && s[q] == '_';
            const size_t d1 = ++q;
            while (q < s.size() && std::isdigit(static_cast<unsigned char>(s[q]))) k = k * 10 + static_cast<size_t>(s[q++] - '0');
            ok = ok && q > d1 && k < xs[i]->nodes.size();
        }
        if (!ok) {
            out += s[p++];
            continue;
        }
        if (inst) {   // a part's "r." before the instance goes: X1.r1
            if (out.size() >= 2 && out.back() == '.' && std::isalpha(static_cast<unsigned char>(out[out.size() - 2])) &&
                (out.size() == 2 || !std::isalnum(static_cast<unsigned char>(out[out.size() - 3]))))
                out.resize(out.size() - 2);
            out += xs[i]->id + ".";
            p = q + 1;
        } else {
            out += xs[i]->nodes[k];
            p = q;
        }
    }
    return out;
}

}  // namespace

Circuit flatten(const Circuit& c) {
    std::string deck = "melange flatten\n";
    std::set<std::string> seen;
    for (const Subcircuit& s : c.subckts)
        if (seen.insert(s.text).second) deck += s.text + "\n";
    std::vector<const Component*> xs;
    Circuit out;
    out.temp = c.temp;
    for (const Component& comp : c.components) {
        if (comp.type != "X") {
            out.components.push_back(comp);
            continue;
        }
        const std::string name = spiceLower(comp.subckt);
        const Subcircuit* def = nullptr;
        for (const Subcircuit& s : c.subckts)
            if (s.name == name) def = &s;
        if (def == nullptr) throw CircuitError(comp.id + ": there is no subcircuit " + comp.subckt);
        if (comp.nodes.size() != def->pins.size())
            throw CircuitError(comp.id + ": the subcircuit " + def->name + " has " + std::to_string(def->pins.size()) + " pins, the part " +
                               std::to_string(comp.nodes.size()));
        const size_t i = xs.size();
        xs.push_back(&comp);
        std::string line = kInst + std::to_string(i);
        for (size_t k = 0; k < comp.nodes.size(); ++k)
            line += " " + (comp.nodes[k] == "0" ? std::string("0") : kPin + std::to_string(i) + "_" + std::to_string(k));
        line += " " + def->name;
        for (const auto& [param, value] : comp.params) {
            if (def->params.count(param) == 0) throw CircuitError(comp.id + ": the subcircuit " + def->name + " has no parameter " + param);
            line += " " + param + "=" + spiceFmt(value);
        }
        deck += line + "\n";
    }
    deck += ".end\n";
    SpiceDeck d;
    try {
        d = readSpice(deck);
    } catch (const CircuitError& e) {
        throw CircuitError(std::string("A subcircuit cannot be read: ") + e.what());
    }
    std::vector<char> programmed(xs.size(), 0);
    for (Component comp : d.circuit.components) {
        if (comp.type == "Micro") {   // the program is the outermost X part's
            const size_t at = comp.id.find(kInst);
            const size_t i = at == std::string::npos ? xs.size() : static_cast<size_t>(std::atoi(comp.id.c_str() + at + sizeof kInst - 1));
            if (i < xs.size() && !xs[i]->expr.empty()) comp.expr = comp.expr.substr(0, comp.expr.find(kMicroCut)) + kMicroCut + xs[i]->expr;
            if (i < xs.size()) programmed[i] = 1;
        }
        comp.id = rename(comp.id, xs);
        for (std::string& n : comp.nodes) n = rename(n, xs);
        for (std::string& r : comp.refs) r = rename(r, xs);
        if (comp.type != "Micro") comp.expr = rename(comp.expr, xs);
        out.components.push_back(std::move(comp));
    }
    for (size_t i = 0; i < xs.size(); ++i)
        if (!xs[i]->expr.empty() && programmed[i] == 0) throw CircuitError(xs[i]->id + ": it has a program, but " + xs[i]->subckt + " has no microcontroller in it");
    // A pin that nothing else is connected to, and that only an expression reads, is a node all the same.
    std::set<std::string> nodes{ "0" };
    for (const Component& comp : out.components) nodes.insert(comp.nodes.begin(), comp.nodes.end());
    for (const Component* x : xs)
        for (size_t k = 0; k < x->nodes.size(); ++k) {
            if (!nodes.insert(x->nodes[k]).second) continue;
            Component r;
            r.id = x->id + ".open" + std::to_string(k);
            r.nodes = { x->nodes[k], "0" };
            r.set("value", 1e12);
            out.components.push_back(std::move(r));
        }
    return out;
}

}  // namespace sim
}  // namespace ohm
