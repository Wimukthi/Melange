// src/core/sch_kicad_guess.cpp - the parts a KiCad symbol without Sim fields may be: op-amps, gates and the plain ones.
// See sch_kicad_parts.h.
#include "sch_kicad_parts.h"

#include <algorithm>
#include <cctype>

namespace ohm::kicad {

bool Mapper::opAmp(const Symbol& s) {
    const Pin *in = nullptr, *inv = nullptr, *o = nullptr;
    for (const Pin& p : s.pins) {
        if (p.name == "+" || plain(p.name) == "in+") in = &p;
        else if (p.name == "-" || plain(p.name) == "in-") inv = &p;
        else if (p.kind == "output" || p.kind == "open_collector" || plain(p.name) == "out") o = o ? o : &p;
    }
    if (!in || !inv || !o) return false;
    const Pin *high = nullptr, *low = nullptr;   // the supply, on this unit or another of the part
    int units = 0;
    for (const Symbol& u : d.symbols) {
        if (u.ref != s.ref || u.power) continue;
        if (u.pins.size() >= 3) ++units;
        for (const Pin& p : u.pins) {
            const std::string n = plain(p.name);
            if (n == "v+" || n == "vcc" || n == "vdd" || n == "vs+" || n == "vcc+" || n == "+vs") high = &p;
            if (n == "v-" || n == "vee" || n == "vss" || n == "vs-" || n == "vcc-" || n == "-vs" || n == "gnd") low = &p;
        }
    }
    const std::string end = units > 1 ? std::string(1, static_cast<char>('A' + s.unit - 1)) : std::string();
    const auto drawn = [&](const Pin* p) {
        Placed::Use one = use(p);
        one.drawn = false;
        for (const Pin& q : s.pins)
            if (&q == p) one.drawn = true;
        return one;
    };
    const Subcircuit* def = subckt(s.value);
    if (def == nullptr && has(s.lib, ":")) def = subckt(s.lib.substr(s.lib.find(':') + 1));
    if (def && high && low && def->pins == std::vector<std::string>{ "inp", "inn", "vcc", "vee", "out" })
        return addUses(s, instance(*def), { use(in), use(inv), drawn(high), drawn(low), use(o) }, end);
    Component c;
    c.type = "OpAmp";
    double v = 0;
    const auto rail = [&](const Pin* p, const char* param) {
        if (p == nullptr) return;
        const Net& n = d.nets[static_cast<size_t>(p->net)];
        if (n.ground) c.set(param, 0);
        for (const std::string& name : n.names)
            if (railVoltage(name, v)) c.set(param, v);
    };
    rail(high, "vmax");
    rail(low, "vmin");
    ideal.push_back(s.ref + end + " " + s.value);
    return add(s, c, { o, in, inv }, end);
}

bool Mapper::logic(const Symbol& s) {
    const std::string v = upper(s.value.empty() ? s.lib : s.value);
    std::string n;
    const size_t at = v.find("74");
    if (at != std::string::npos) {
        size_t k = at + 2;
        while (k < v.size() && std::isalpha(static_cast<unsigned char>(v[k]))) ++k;
        while (k < v.size() && std::isdigit(static_cast<unsigned char>(v[k]))) n += v[k++];
    } else {
        size_t k = v.find('4');
        while (k != std::string::npos && k < v.size() && std::isdigit(static_cast<unsigned char>(v[k]))) n += v[k++];
    }
    struct Entry { const char* number; const char* type; int kind; double hyst; };
    static const Entry table[] = {
        { "00", "Gate", 1, 0.1 }, { "02", "Gate", 3, 0.1 }, { "04", "Inverter", 0, 0.1 }, { "06", "Inverter", 0, 0.1 }, { "07", "Inverter", 1, 0.1 },
        { "08", "Gate", 0, 0.1 }, { "14", "Inverter", 0, 0.3 }, { "17", "Inverter", 1, 0.3 }, { "32", "Gate", 2, 0.1 }, { "34", "Inverter", 1, 0.1 },
        { "86", "Gate", 4, 0.1 }, { "132", "Gate", 1, 0.3 }, { "4001", "Gate", 3, 0.1 }, { "4011", "Gate", 1, 0.1 }, { "4030", "Gate", 4, 0.1 },
        { "4049", "Inverter", 0, 0.1 }, { "4050", "Inverter", 1, 0.1 }, { "4069", "Inverter", 0, 0.1 }, { "4070", "Gate", 4, 0.1 }, { "4071", "Gate", 2, 0.1 },
        { "4077", "Gate", 5, 0.1 }, { "4081", "Gate", 0, 0.1 }, { "4093", "Gate", 1, 0.3 }, { "40106", "Inverter", 0, 0.3 } };
    for (const Entry& e : table) {
        if (n != e.number) continue;
        std::vector<const Pin*> pins;
        for (const Pin* p : byNumber(s))
            if (p->kind == "output" || p->kind == "open_collector" || p->kind == "tri_state") pins.insert(pins.begin(), p);
            else if (p->kind == "input") pins.push_back(p);
        if (pins.size() != findType(e.type)->pins.size()) return !s.pins.empty() && s.pins[0].kind == "power_in";   // its supply unit
        Component c;
        c.type = e.type;
        c.set("kind", e.kind).set("hyst", e.hyst);
        int units = 0;
        double volts = 0;
        for (const Symbol& u : d.symbols) {
            if (u.ref != s.ref) continue;
            ++units;
            for (const Pin& p : u.pins)
                if (p.kind == "power_in")
                    for (const std::string& name : d.nets[static_cast<size_t>(p.net)].names)
                        if (railVoltage(name, volts) && volts > 0) c.set("high", volts);
        }
        return add(s, c, pins, units > 1 ? std::string(1, static_cast<char>('A' + s.unit - 1)) : std::string());
    }
    return false;
}

bool Mapper::plainPart(const Symbol& s) {
    std::string prefix;
    for (char c : s.ref)
        if (std::isalpha(static_cast<unsigned char>(c))) prefix += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        else break;
    const std::string part = has(s.lib, ":") ? s.lib.substr(s.lib.find(':') + 1) : s.lib, LIB = upper(part);
    const std::vector<const Pin*> pins = byNumber(s);
    double v = 0;
    Component c;
    const auto two = [&](const char* type, bool needValue) {
        c.type = type;
        if (value(s, s.value, v) && v > 0) c.set("value", v);
        else if (needValue) out.notes.push_back(s.ref + ": the value \"" + s.value + "\" is not a number; " + formatValue(c.get("value")) + " stands for it");
        return add(s, c, pins);
    };
    if (pins.size() == 2 && !has(LIB, "CRYSTAL")) {
        if (prefix == "R" || LIB == "R" || LIB.rfind("R_", 0) == 0) {
            if (value(s, s.value, v) && v == 0) return c.type = "R", c.set("value", 1e-3), add(s, c, pins);
            return two("R", true);
        }
        if (prefix == "C" || LIB == "C" || LIB.rfind("C_", 0) == 0 || LIB.rfind("CP", 0) == 0) return two("C", true);
        if (prefix == "FB" || prefix == "F" || prefix == "NT" || has(LIB, "FUSE") || has(LIB, "NETTIE") || has(LIB, "FERRITE")) return c.type = "R", c.set("value", 0.01), add(s, c, pins);
        if (prefix == "L" || LIB == "L" || LIB.rfind("L_", 0) == 0) return two("L", true);
        if (prefix == "D" || prefix == "DZ" || prefix == "ZD" || prefix == "LED" || prefix == "TVS" || LIB == "LED" || LIB.rfind("D_", 0) == 0) return semiconductor(s, "D");
        if (prefix == "BT" || prefix == "BAT" || has(LIB, "BATTERY") || prefix == "V" || LIB == "VSOURCE") {
            c.type = "V";
            c.set("offset", value(s, s.value, v) ? v : 5);
            const Pin *a = named(s, { "+" }), *b = named(s, { "-" });
            return add(s, c, a && b ? std::vector<const Pin*>{ a, b } : pins);
        }
        if (prefix == "SW" || prefix == "S" || prefix == "JP" || has(LIB, "JUMPER")) {
            c.type = "Switch";
            c.set("closed", has(LIB, "BRIDGED") || has(LIB, "SMALL_CLOSED") ? 1 : 0);
            return add(s, c, pins);
        }
    }
    if (pins.size() == 3 && (prefix == "RV" || prefix == "POT" || prefix == "VR" || has(LIB, "POTENTIOMETER"))) {   // two resistors
        if (!value(s, s.value, v) || v <= 0) v = 10e3;
        c.type = "R";
        c.set("value", v / 2);
        const Pin* wiper = named(s, { "w", "wiper" });
        const Pin *one = pins[0], *mid = wiper ? wiper : pins[1], *end = wiper == pins[2] ? pins[1] : pins[2];
        pots.push_back(s.ref);
        return add(s, c, { one, mid }, "a") && add(s, c, { mid, end }, "b");
    }
    if (pins.size() == 4 && (prefix == "D" || prefix == "BR" || prefix == "DB") && named(s, { "+" }) && named(s, { "-" })) {
        const Subcircuit* def = subckt(s.value);
        if (def == nullptr) def = subckt("W04M");
        std::vector<const Pin*> ac;
        for (const Pin* p : pins)
            if (p->name != "+" && p->name != "-") ac.push_back(p);
        if (def && def->pins.size() == 4 && ac.size() == 2 && named(s, { "+" }) && named(s, { "-" })) return add(s, instance(*def), { ac[0], ac[1], named(s, { "+" }), named(s, { "-" }) });
    }
    if (pins.size() == 4 && has(LIB, "TRANSFORMER_1P_1S"))
        if (const Subcircuit* def = subckt("TRAFO-230-12")) {
            out.notes.push_back(s.ref + ": check the turns ratio of the transformer");
            return add(s, instance(*def), pins);
        }
    if (pins.size() == 3 && prefix == "D") {   // two diodes in a package: both anodes, both cathodes or the middle in common
        std::vector<const Pin*> a, k, com;
        for (const Pin* p : pins) {
            const std::string n = upper(p->name);
            (n.rfind("A", 0) == 0 && n.rfind("AK", 0) != 0 ? a : n.rfind("K", 0) == 0 && n.rfind("KA", 0) != 0 ? k : com).push_back(p);
        }
        if (a.size() == 2 && k.size() == 1) return diode(s, a[0], k[0], "a") && diode(s, a[1], k[0], "b");
        if (a.size() == 1 && k.size() == 2) return diode(s, a[0], k[0], "a") && diode(s, a[0], k[1], "b");
        if (a.size() == 1 && k.size() == 1 && com.size() == 1) return diode(s, a[0], com[0], "a") && diode(s, com[0], k[0], "b");
    }
    if (pins.size() == 1 && (prefix == "TP" || has(LIB, "TESTPOINT"))) return true;
    if (semiconductor(s, "")) return true;
    if (opAmp(s) || logic(s)) return true;
    const Subcircuit* def = subckt(s.value);
    if (def == nullptr) def = subckt(part);
    return def != nullptr && libraryPart(s, *def);
}

}  // namespace ohm::kicad
