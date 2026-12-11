// src/core/sch_kicad_sim.cpp - a KiCad symbol's simulation model: its Sim.* fields (KiCad 7 and later) and the Spice_*
// fields of KiCad 6.  See sch_kicad_parts.h.
#include "sch_kicad_parts.h"
#include "spice.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace ohm::kicad {

namespace {

std::filesystem::path pathOf(const std::string& utf8) { return std::filesystem::path(std::u8string(utf8.begin(), utf8.end())); }

/// The pin names of a model, in Melange's order, with the numbers SPICE gives them.
std::vector<std::vector<std::string>> modelPins(const std::string& type) {
    if (type == "D") return { { "A", "1" }, { "K", "2" } };
    if (type == "NPN" || type == "PNP") return { { "C", "1" }, { "B", "2" }, { "E", "3" } };
    if (type == "NMOS" || type == "PMOS" || type == "NVDMOS" || type == "PVDMOS" || type == "NJFET" || type == "PJFET") return { { "D", "1" }, { "G", "2" }, { "S", "3" } };
    return { { "+", "1" }, { "-", "2" } };
}

}  // namespace

const Library* Mapper::fileLibrary(const std::string& name) {
    if (name.empty()) return nullptr;
    const auto it = files_.find(name);
    if (it != files_.end()) return &it->second;
    std::string n = name;
    for (const char* home : { "${KIPRJMOD}/", "${KIPRJMOD}\\" })
        if (n.rfind(home, 0) == 0) n = n.substr(std::string(home).size());
    const std::filesystem::path folder = pathOf(dir);
    for (const std::filesystem::path& p : { folder / pathOf(n), folder / pathOf(n).filename() }) {
        std::ifstream in(p, std::ios::binary);
        if (!in) continue;
        std::ostringstream ss;
        ss << in.rdbuf();
        const std::u8string from = p.parent_path().u8string();
        return &(files_[name] = readLibrary(ss.str(), std::string(from.begin(), from.end())));
    }
    out.notes.push_back("The model file " + name + " is not beside the schematic");
    return &(files_[name] = Library());
}

/// The symbol's pin of each of the model's pins, by Sim.Pins ("1=K 2=A": the symbol's pin 1 is the model's K), by the
/// pin names, or in the order of the numbers.  Empty when a pin is missing.
std::vector<const Pin*> Mapper::simPins(const Symbol& s, const std::vector<std::vector<std::string>>& names) {
    std::vector<const Pin*> pins(names.size(), nullptr);
    const auto index = [&](const std::string& name) {
        for (size_t k = 0; k < names.size(); ++k)
            for (const std::string& n : names[k])
                if (upper(n) == upper(name)) return static_cast<int>(k);
        return -1;
    };
    const auto numbered = [&](const std::string& number) {
        for (const Pin& p : s.pins)
            if (p.number == number) return &p;
        return static_cast<const Pin*>(nullptr);
    };
    for (const auto& [number, name] : pairsOf(s.prop("Sim.Pins"))) {
        const int k = index(name);
        if (k >= 0 && pins[static_cast<size_t>(k)] == nullptr) pins[static_cast<size_t>(k)] = numbered(number);
    }
    const auto complete = [&] { return std::find(pins.begin(), pins.end(), nullptr) == pins.end(); };
    if (complete()) return pins;
    if (!s.prop("Spice_Node_Sequence").empty()) {
        std::istringstream in(s.prop("Spice_Node_Sequence"));
        std::string number;
        for (const Pin*& p : pins)
            if (in >> number) p = numbered(number.back() == ',' ? number.substr(0, number.size() - 1) : number);
        if (complete()) return pins;
    }
    std::fill(pins.begin(), pins.end(), nullptr);
    for (const Pin& p : s.pins) {
        const int k = index(p.name);
        if (k >= 0 && pins[static_cast<size_t>(k)] == nullptr) pins[static_cast<size_t>(k)] = &p;
    }
    if (complete()) return pins;
    const std::vector<const Pin*> sorted = byNumber(s);
    if (sorted.size() != names.size()) return {};
    return sorted;
}

bool Mapper::source(const Symbol& s, const std::string& device, const std::string& type, const std::map<std::string, std::string>& params) {
    const std::vector<const Pin*> pins = simPins(s, modelPins(device));
    if (pins.size() != 2) return false;
    Component c;
    c.type = device;
    const auto take = [&](const char* key, const char* to) {
        const auto it = params.find(key);
        double v = 0;
        if (it != params.end() && parseValue(it->second, v)) c.set(to, v);
        return it != params.end();
    };
    if (type.empty() || type == "DC" || type == "=") {
        double v = 0;
        if (!take("dc", "offset") && params.count("ac") == 0 && value(s, s.value, v)) c.set("offset", v);
    } else if (type == "SIN") {
        c.set("wave", 1);
        take("dc", "offset"), take("ampl", "amplitude"), take("f", "freq"), take("td", "td"), take("theta", "theta"), take("phase", "phase");
    } else if (type == "PULSE") {
        c.set("wave", 4);
        c.set("per", 0);
        take("y1", "v1"), take("y2", "v2"), take("td", "td"), take("tr", "tr"), take("tf", "tf"), take("tw", "pw"), take("per", "per");
    } else if (type == "PWL" && params.count("pwl") != 0) {
        c.set("wave", 5);
        c.expr = params.at("pwl");
        try {
            (void) parsePwl(c.expr);
        } catch (const CircuitError&) {
            c.set("wave", 0);
            c.expr.clear();
            out.notes.push_back(s.ref + ": its PWL points could not be read");
        }
    } else {
        take("dc", "offset"), take("y1", "offset");
        out.notes.push_back(s.ref + ": Melange has no " + type + " source; it is a DC source now");
    }
    return add(s, c, pins);
}

/// A SPICE card's element letter and what follows its nodes: "V", "dc 10".
bool Mapper::card(const Symbol& s, const std::string& primitive, const std::string& text, const std::string& libFile) {
    if (primitive.size() != 1) return false;
    const std::string first = text.substr(0, text.find(' '));
    const Library* file = fileLibrary(libFile);
    if (primitive == "X" || primitive == "D" || primitive == "Q" || primitive == "M" || primitive == "J") {
        const Subcircuit* def = file ? file->subckt(first) : nullptr;
        if (def == nullptr) def = lib.subckt(first);
        const LibraryModel* m = file ? file->model(first) : nullptr;
        if (m == nullptr) m = lib.model(first);
        if (primitive == "X" && def) {
            std::vector<std::vector<std::string>> names;
            for (size_t k = 0; k < def->pins.size(); ++k) names.push_back({ def->pins[k], std::to_string(k + 1) });
            bool byName = true;   // the pins of a definition may be called by numbers of their own
            for (const std::string& p : def->pins) byName = byName && !std::isdigit(static_cast<unsigned char>(p[0]));
            if (!byName)
                for (auto& n : names) n.resize(1);
            const std::vector<const Pin*> pins = simPins(s, names);
            return !pins.empty() && add(s, instance(*def), pins);
        }
        if (primitive != "X" && m) {
            const std::vector<const Pin*> pins = simPins(s, modelPins(m->type));
            if (pins.size() != modelPins(m->type).size()) return false;
            Component c;
            c.type = m->type;
            applyModel(c, *m);
            return add(s, c, pins);
        }
        return false;
    }
    std::vector<const Pin*> pins = simPins(s, { { "+", "1" }, { "-", "2" } });
    if (pins.size() != 2) pins = byNumber(s);
    if (pins.size() != 2) return false;
    try {
        const SpiceDeck deck = readSpice("card\n" + primitive + "1 1 0 " + text + "\n.end\n");
        if (deck.circuit.components.size() != 1) return false;
        Component c = deck.circuit.components[0];
        if (findType(c.type) == nullptr || findType(c.type)->pins.size() != 2 || !c.refs.empty() || (c.type == "B")) return false;
        return add(s, c, pins);
    } catch (const CircuitError&) {
        return false;
    }
}

bool Mapper::simPart(const Symbol& s) {
    const std::string device = s.prop("Sim.Device"), name = s.prop("Sim.Name"), type = upper(s.prop("Sim.Type"));
    std::map<std::string, std::string> params;
    std::string model;   // as a .model line writes them
    for (const auto& [k, v] : pairsOf(s.prop("Sim.Params"))) {
        std::string key;
        for (char c : k) key += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        params[key] = v;
        double number = 0;
        if (parseValue(v, number) && key != "ac") model += " " + key + "=" + formatValue(number);
    }
    const std::string libFile = s.prop("Sim.Library");
    if (!s.prop("Spice_Primitive").empty() && device.empty())
        return card(s, upper(s.prop("Spice_Primitive")), s.prop("Spice_Model"), s.prop("Spice_Lib_File"));
    if (device == "SPICE") return card(s, upper(params["type"]), params["model"], params["lib"]);
    if (device == "V" || device == "I") return source(s, device, type, params);
    if (device == "R" || device == "C" || device == "L") {
        if (!type.empty() && type != "=") return false;
        const std::vector<const Pin*> pins = simPins(s, modelPins(device));
        Component c;
        c.type = device;
        std::string key(1, static_cast<char>(std::tolower(device[0])));
        double v = 0;
        if (pins.size() != 2) return false;
        if (parseValue(params.count(key) ? params[key] : s.value, v)) c.set("value", v);
        else out.notes.push_back(s.ref + ": its value \"" + (params.count(key) ? params[key] : s.value) + "\" is not a number; " + formatValue(c.get("value")) + " stands for it");
        return add(s, c, pins);
    }
    if (device == "SUBCKT" || (device.empty() && !name.empty() && !libFile.empty())) {
        const Library* file = fileLibrary(libFile);
        if (file && file->model(name) && !file->subckt(name)) return card(s, std::string(1, file->model(name)->type == "D" ? 'D' : 'Q'), name, libFile);
        return card(s, "X", name, libFile);
    }
    static const std::vector<std::string> kModels = { "D", "NPN", "PNP", "NMOS", "PMOS", "NJFET", "PJFET" };
    if (std::find(kModels.begin(), kModels.end(), device) == kModels.end()) return false;
    const std::vector<const Pin*> pins = simPins(s, modelPins(device));
    if (pins.size() != modelPins(device).size()) return false;
    Component c;
    c.type = device;
    const Library* file = fileLibrary(libFile);
    const LibraryModel* m = file && !name.empty() ? file->model(name) : nullptr;
    if (m == nullptr && !name.empty()) m = lib.model(name);
    Library made;
    if (m == nullptr && !model.empty()) {
        std::string spice = device == "NJFET" ? "NJF" : device == "PJFET" ? "PJF" : device;
        if (type == "VDMOS" && (device == "NMOS" || device == "PMOS")) spice = "VDMOS";
        if (spice == "VDMOS") model += device == "PMOS" ? " pchan" : " nchan";
        made = readLibrary(".model part " + spice + "(" + model + ")\n");
        m = made.model("part");
    }
    if (m != nullptr && (m->type == device || m->type == std::string(1, device[0]) + "VDMOS") && modelPins(m->type) == modelPins(device)) {
        c.type = m->type;
        applyModel(c, *m);
        if (m->name == "part") c.model.clear();
    } else if (!name.empty() || !model.empty()) {
        out.notes.push_back(s.ref + ": its model" + (name.empty() ? std::string() : " " + name) + " could not be taken over; a generic " + findType(device)->title + " stands for it");
    } else if (const LibraryModel* known = this->model(s.value, device == "NMOS" ? std::vector<std::string>{ "NMOS", "NVDMOS" } : device == "PMOS" ? std::vector<std::string>{ "PMOS", "PVDMOS" } : std::vector<std::string>{ device })) {
        c.type = known->type;
        applyModel(c, *known);
    }
    return add(s, c, pins);
}

}  // namespace ohm::kicad
