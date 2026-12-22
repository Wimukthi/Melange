// src/core/sch_kicad_power.cpp - KiCad symbols that are bridges, relays, shunts and resistor networks.  See sch_kicad_parts.h.
#include "sch_kicad_parts.h"

#include <cmath>
#include <cstdlib>
#include <regex>

namespace ohm::kicad {

bool Mapper::bridge(const Symbol& s) {
    const Pin *plus = pinFor(s, "plus"), *minus = pinFor(s, "minus");
    std::vector<const Pin*> ac;
    for (const Pin* p : byNumber(s))
        if (p != plus && p != minus && p->kind != "no_connect") ac.push_back(p);
    if (!plus || !minus || plus == minus || ac.size() != 2) return false;
    for (const Pin* p : ac)   // AC, ~, 1 ... but nothing with a meaning of its own
        for (const std::string& n : called(*p))
            if (n.rfind("ac", 0) != 0 && n.size() > 2) return false;
    const Subcircuit* def = subckt(s.value);
    if (def == nullptr || def->pins != std::vector<std::string>{ "ac1", "ac2", "plus", "minus" }) {
        def = nullptr;
        Rating want = known.rating(s.value);
        if (want.kind != "bridge") want = known.rating(partName(s));
        if (want.kind != "bridge") want = ratingIn(about(s));
        double least = 1e8;
        for (const Subcircuit& b : lib.subckts) {
            if (b.pins != std::vector<std::string>{ "ac1", "ac2", "plus", "minus" }) continue;
            const double c = cost(want, ratingIn(lib.note(b.name)));
            if (c < least) least = c, def = &b;
        }
        if (def == nullptr) return false;
        near.push_back(s.ref + " " + s.value + " as " + upper(def->name));
    }
    return add(s, instance(*def), { ac[0], ac[1], plus, minus });
}

bool Mapper::relay(const Symbol& s) {
    const std::string text = about(s) + " " + upper(partName(s) + " " + s.value);
    if (has(text, "LATCHING") && !has(text, "NON-LATCHING") && !has(text, "NON LATCHING")) return false;   // it stays where it was: no model
    if (has(text, "BISTABLE") || has(text, "SOLID STATE") || has(text, "SOLID-STATE")) return false;
    const auto number = [&](const std::string& n) -> const Pin* {
        for (const Pin& p : s.pins)
            if (p.number == n || p.number == n + "A") return &p;
        return nullptr;
    };
    std::vector<const Pin*> coil;
    struct Contact { const Pin *common = nullptr, *closed = nullptr, *open = nullptr; };
    std::vector<Contact> contacts;
    const std::vector<std::string>* line = known.order(s.value, "relay");
    if (line == nullptr) line = known.order(partName(s), "relay");
    for (const Pin& p : s.pins)
        for (const std::string& n : called(p))
            if (n.rfind("coil", 0) == 0 || (n == "+" || n == "-")) {
                coil.push_back(&p);
                break;
            }
    if (coil.size() == 2) {   // by the names
        const auto contact = [&](const Symbol& c) {
            Contact one{ pinFor(c, "common"), pinFor(c, "nc"), pinFor(c, "no") };
            if (one.common && (one.closed || one.open)) contacts.push_back(one);
        };
        contact(s);
        if (contacts.empty()) {
            views_ = channels(s);
            for (const Symbol& c : views_) contact(c);
        }
    }
    if (contacts.empty() && number("A1") && number("A2")) {   // the standard numbers: 11 12 14, 21 22 24, 13 14
        if (number("B1") || number("B2")) return false;       // a second coil
        coil = { number("A1"), number("A2") };
        for (char pole = '1'; pole <= '4'; ++pole) {
            const auto of = [&](char k) { return number(std::string{ pole, k }); };
            Contact one{ of('1'), of('2'), of('4') };
            if (one.common == nullptr && of('3')) one = { of('3'), nullptr, of('4') };
            if (one.common && (one.closed || one.open)) contacts.push_back(one);
        }
    }
    if (contacts.empty() && line != nullptr && line->size() >= 5) {   // Import known.txt
        coil = { number((*line)[0]), number((*line)[1]) };
        for (size_t k = 2; k + 2 < line->size(); k += 3) {
            const Contact one{ number((*line)[k]), number((*line)[k + 1]), number((*line)[k + 2]) };
            if (one.common && (one.closed || one.open)) contacts.push_back(one);
        }
    }
    if (contacts.empty() || contacts.size() > 4 || coil.size() != 2 || !coil[0] || !coil[1]) return false;
    const size_t poles = contacts.size() == 1 ? 1 : contacts.size() == 2 ? 2 : 4;
    const Subcircuit* def = lib.subckt(poles == 1 ? "RELAY" : poles == 2 ? "RELAY-2P" : "RELAY-4P");
    if (def == nullptr) return false;
    double volts = 0;
    for (const std::string& v : { upper(s.value), upper(partName(s)), about(s) }) {
        std::smatch m;
        if (std::regex_search(v, m, std::regex("(?:^|[^0-9.])(\\d+(?:\\.\\d+)?) ?V")) || std::regex_search(v, m, std::regex("(?:DC|VDC|[-_ ])0*(\\d+(?:\\.\\d+)?)(?:$|[^0-9.])")))
            for (const double usual : { 1.5, 3.0, 4.5, 5.0, 6.0, 9.0, 12.0, 18.0, 24.0, 36.0, 48.0, 60.0, 110.0 })
                if (std::fabs(std::atof(m[1].str().c_str()) - usual) < 1e-9) volts = usual;
        if (volts > 0) break;
    }
    relays.push_back(s.ref + (volts > 0 ? " " + formatValue(volts) + " V" : " 12 V, a guess"));
    if (volts <= 0) volts = 12;
    std::vector<Placed::Use> uses{ use(coil[0]), use(coil[1]) };
    for (size_t k = 0; k < poles; ++k) {
        const Contact c = k < contacts.size() ? contacts[k] : Contact{};
        uses.push_back(use(c.common));
        uses.push_back(use(c.open));
        uses.push_back(use(c.closed));
    }
    Component c = instance(*def);
    c.set("v", volts).set("r", std::round(volts * volts / 0.36));   // the usual coil takes 0.36 W
    return addUses(s, std::move(c), std::move(uses));
}

/// A resistor with two more pins to sense its voltage at.
bool Mapper::shunt(const Symbol& s) {
    const std::vector<const Pin*> pins = byNumber(s);
    if (pins.size() != 4) return false;
    std::vector<const Pin*> force, sense;
    for (const Pin* p : pins) {
        const std::vector<std::string> n = called(*p);
        if (n.empty()) continue;
        const char c = n[0][0];
        (c == 'i' || c == 'f' || c == 'c' ? force : c == 's' || c == 'v' || c == 'u' || c == 'k' ? sense : force).push_back(p);
    }
    if (force.empty() && sense.empty()) force = { pins[0], pins[3] }, sense = { pins[1], pins[2] };   // KiCad's R_Shunt
    if (force.size() != 2 || sense.size() != 2) return false;
    const auto minus = [&](const Pin* p) { const std::vector<std::string> n = called(*p); return !n.empty() && (n[0].back() == '-' || n[0].back() == '2' || n[0].back() == 'n'); };
    if (minus(force[0]) && !minus(force[1])) std::swap(force[0], force[1]);
    if (minus(sense[0]) && !minus(sense[1])) std::swap(sense[0], sense[1]);
    Component r, lead;
    double v = 0;
    if (!value(s, s.value, v) || v < 0) {
        v = 0.01;
        out.notes.push_back(s.ref + ": the value \"" + s.value + "\" is not a number; 10m stands for it");
    }
    r.type = lead.type = "R";
    r.set("value", v > 0 ? v : 1e-3);
    lead.set("value", 1e-3);
    return add(s, r, force) && add(s, lead, { force[0], sense[0] }, "s1") && add(s, lead, { force[1], sense[1] }, "s2");
}

/// Resistors or capacitors in one package: R1.1 R1.2 R2.1 ..., or a common pin and one for each.
bool Mapper::network(const Symbol& s, const char* type) {
    Component c;
    c.type = type;
    std::map<std::string, std::vector<const Pin*>> pairs;
    const Pin* common = nullptr;
    for (const Pin* p : byNumber(s)) {
        const std::vector<std::string> n = called(*p);
        if (n.empty()) return false;
        if (n[0] == "common" || n[0] == "com") common = p;
        else pairs[n[0].substr(0, n[0].find('.'))].push_back(p);
    }
    for (auto& [name, two] : pairs) {
        if (common && two.size() == 1) two.push_back(common);
        if (two.size() != 2) return false;
    }
    double v = 0;
    if (value(s, s.value, v) && v > 0) c.set("value", v);
    else out.notes.push_back(s.ref + ": the value \"" + s.value + "\" is not a number; " + formatValue(c.get("value")) + " stands for it");
    int k = 0;
    for (const auto& [name, two] : pairs) add(s, c, two, "_" + std::to_string(++k));
    return k > 0;
}

}  // namespace ohm::kicad
