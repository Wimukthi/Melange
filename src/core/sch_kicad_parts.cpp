// src/core/sch_kicad_parts.cpp - which Melange part a KiCad symbol is: its Sim fields when it has them, else its
// reference, library name, value and pin known.  See sch_kicad.h.
#include "sch_kicad_parts.h"

#include <algorithm>
#include <cctype>
#include <set>

namespace ohm::kicad {

std::string upper(const std::string& s) {
    std::string r;
    for (char c : s) r += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return r;
}

bool has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

bool railVoltage(const std::string& name, double& volts) {
    std::string s = upper(name);
    double sign = 1;
    if (!s.empty() && (s[0] == '+' || s[0] == '-')) {
        sign = s[0] == '-' ? -1 : 1;
        s.erase(0, 1);
    }
    size_t k = 0;
    std::string n;
    while (k < s.size() && (std::isdigit(static_cast<unsigned char>(s[k])) || s[k] == '.')) n += s[k++];
    if (n.empty() || k >= s.size() || s[k] != 'V') return false;
    std::string frac;
    for (++k; k < s.size() && std::isdigit(static_cast<unsigned char>(s[k])); ++k) frac += s[k];
    if (k < s.size() && s[k] != '_' && s[k] != 'A' && s[k] != 'D') return false;   // "+5VA", "3V3_ISO"
    double v = 0;
    if (!parseValue(n + (frac.empty() || has(n, ".") ? "" : "." + frac), v)) return false;
    volts = sign * v;
    return true;
}

std::vector<std::pair<std::string, std::string>> pairsOf(const std::string& text) {
    std::vector<std::pair<std::string, std::string>> out;
    size_t p = 0;
    const auto blank = [&] { while (p < text.size() && std::isspace(static_cast<unsigned char>(text[p]))) ++p; };
    for (blank(); p < text.size(); blank()) {
        std::string key, value;
        while (p < text.size() && text[p] != '=' && !std::isspace(static_cast<unsigned char>(text[p]))) key += text[p++];
        blank();
        if (p < text.size() && text[p] == '=') {
            ++p;
            blank();
            if (p < text.size() && (text[p] == '"' || text[p] == '\'')) {
                const char q = text[p++];
                while (p < text.size() && text[p] != q) value += text[p++];
                ++p;
            } else {
                while (p < text.size() && !std::isspace(static_cast<unsigned char>(text[p]))) value += text[p++];
            }
        }
        if (!key.empty()) out.emplace_back(key, value);
    }
    return out;
}

std::string plain(const std::string& name) {   // "~{RESET}" -> "reset"
    std::string r;
    for (char c : name)
        if (c != '~' && c != '{' && c != '}' && c != ' ' && c != '_' && c != '/') r += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return r;
}

namespace {

bool lessNumber(const Pin* a, const Pin* b) {
    const int x = std::atoi(a->number.c_str()), y = std::atoi(b->number.c_str());
    return x != y ? x < y : a->number < b->number;
}

}  // namespace

// ---------------------------------------------------------------------------------------------- Mapper

std::vector<const Pin*> Mapper::byNumber(const Symbol& s) {
    std::vector<const Pin*> out;
    std::set<std::string> seen;
    for (const Pin& p : s.pins)
        if (seen.insert(p.number).second) out.push_back(&p);
    std::stable_sort(out.begin(), out.end(), lessNumber);
    return out;
}

const Pin* Mapper::named(const Symbol& s, std::initializer_list<const char*> names) {
    for (const char* n : names)
        for (const Pin& p : s.pins)
            if (plain(p.name) == n) return &p;
    return nullptr;
}

Placed::Use Mapper::use(const Pin* p) {
    Placed::Use u;
    if (p != nullptr) u = { p->net, true, p->at };
    return u;
}

bool Mapper::add(const Symbol& s, Component c, const std::vector<const Pin*>& pins, const std::string& idEnd) {
    std::vector<Placed::Use> uses;
    for (const Pin* p : pins) uses.push_back(use(p));
    return addUses(s, std::move(c), std::move(uses), idEnd);
}

bool Mapper::addUses(const Symbol& s, Component c, std::vector<Placed::Use> uses, const std::string& idEnd) {
    std::string id;
    for (char ch : s.ref + end_ + idEnd)
        if (std::isalnum(static_cast<unsigned char>(ch)) || ch == '_') id += ch;
    if (id.empty()) id = "X";
    std::string unique = id;
    for (int k = 2; !ids_.insert(upper(unique)).second; ++k) unique = id + "_" + std::to_string(k);
    c.id = unique;
    const std::string wrong = checkComponent([&] { Component t = c; if (t.type != "X") t.nodes = findType(t.type)->pins; return t; }());
    if (!wrong.empty()) {
        out.notes.push_back(wrong + " (its default value is used)");
        c.params.clear();
    }
    for (const Placed::Use& u : uses)
        for (const Symbol& o : d.symbols)
            if (o.ref == s.ref && !o.power)
                for (const Pin& q : o.pins)
                    if (q.net == u.net && q.at == u.at) taken_.insert({ s.ref, q.number });
    Placed p;
    p.comp = std::move(c);
    if (p.comp.type != "X") p.comp.nodes = findType(p.comp.type)->pins;
    p.pins = std::move(uses);
    p.scope = s.scope;
    p.at = s.at;
    out.placed.push_back(std::move(p));
    return true;
}

bool Mapper::value(const Symbol& s, std::string text, double& v) {
    const size_t cut = text.find_first_of("/,;(");
    if (cut != std::string::npos) text.resize(cut);
    std::erase_if(text, [](char c) { return c == '*' || c == '~' || c == '?'; });
    while (!text.empty() && text.back() == ' ') text.pop_back();
    const size_t dash = text.find('-');   // "100-220u": the second
    if (dash != std::string::npos && dash > 0 && std::isalnum(static_cast<unsigned char>(text[dash - 1])) && upper(text.substr(dash - 1, 1)) != "E") text.erase(0, dash + 1);
    for (;;) {
        std::string t;
        for (size_t k = 0; k < text.size(); ++k) {   // the ohm and micro signs, in UTF-8
            if (text.compare(k, 2, "\xCE\xA9") == 0) ++k;
            else if (text.compare(k, 3, "\xE2\x84\xA6") == 0) k += 2;
            else if (text.compare(k, 2, "\xCE\xBC") == 0) t += 'u', ++k;
            else t += text[k];
        }
        if (parseValue(t, v)) return true;
        const size_t space = text.rfind(' ');
        if (space == std::string::npos) break;
        text.resize(space);   // "10uF 50V", "4k7 1%"
    }
    (void) s;
    return false;
}

const LibraryModel* Mapper::model(const std::string& name, const std::vector<std::string>& types) {
    const std::string n = upper(name);
    const LibraryModel* best = nullptr;
    if (n.size() < 3) return nullptr;
    for (const LibraryModel& m : lib.models) {
        if (std::find(types.begin(), types.end(), m.type) == types.end()) continue;
        const std::string k = upper(m.name);
        if (k == n) return &m;
        const bool starts = k.size() >= 4 && n.rfind(k, 0) == 0, longer = n.size() >= 5 && k.rfind(n, 0) == 0;
        if ((starts || longer) && (best == nullptr || (starts && m.name.size() > best->name.size()))) best = &m;
    }
    if (best == nullptr)
        if (const std::string* same = known.sameAs(name)) {
            const LibraryModel* m = lib.model(*same);
            if (m != nullptr && std::find(types.begin(), types.end(), m->type) != types.end()) return m;
        }
    return best;
}

const Subcircuit* Mapper::subckt(const std::string& name) {
    std::string n = upper(name);
    for (const char* family : { "78", "79" }) {   // L7805, uA7805, MC7805 ...: LM7805
        const size_t at = n.find(family);
        if (at != std::string::npos && at <= 3 && n.size() >= at + 4 && std::isdigit(static_cast<unsigned char>(n[at + 2]))) n = "LM" + n.substr(at);
    }
    const Subcircuit* best = nullptr;
    for (const Subcircuit& s : lib.subckts) {
        const std::string k = upper(s.name);
        if (k == n) return &s;
        if (k.size() >= 4 && n.rfind(k, 0) == 0 && (best == nullptr || s.name.size() > best->name.size())) best = &s;
    }
    if (best == nullptr) {   // JRC5532, MC1458: the number without the maker's letters
        const size_t digit = n.find_first_of("0123456789");
        for (const Subcircuit& s : lib.subckts) {
            const std::string k = upper(s.name);
            const size_t d0 = k.find_first_of("0123456789");
            if (digit == std::string::npos || d0 == std::string::npos || k.size() < d0 + 4 || has(k, "74") || k.rfind("CD", 0) == 0) continue;
            if (n.compare(digit, k.size() - d0, k, d0, std::string::npos) == 0) return &s;
        }
    }
    if (best == nullptr)
        if (const std::string* same = known.sameAs(name)) return lib.subckt(*same);
    const auto number = [&](size_t from) {   // the digits there, after the letters of the family
        while (from < n.size() && std::isalpha(static_cast<unsigned char>(n[from]))) ++from;
        std::string r;
        while (from < n.size() && std::isdigit(static_cast<unsigned char>(n[from]))) r += n[from++];
        return r;
    };
    const size_t family = n.find("74");
    if (best == nullptr && family != std::string::npos && family <= 4 && number(family + 2).size() >= 2) {   // SN74LS74AN: 74HC74
        best = lib.subckt("74HC" + number(family + 2));
        if (best == nullptr) best = lib.subckt("CD" + number(family + 2));                                // 74HC4051
    }
    if (best == nullptr && number(0).size() >= 4) {   // HEF4013, MC14013, 4013
        const std::string four = number(0);
        best = lib.subckt("CD" + (four.size() == 5 && four[0] == '1' ? four.substr(1) : four));
    }
    return best;
}

Component Mapper::instance(const Subcircuit& def) {
    Component c;
    c.type = "X";
    c.subckt = def.name;
    c.nodes = def.pins;
    if (drawnAsAmp(def)) c.model = "opamp";
    bool listed = false;
    for (const Subcircuit& s : out.subckts) listed = listed || s.name == def.name;
    if (!listed) out.subckts.push_back(def);
    return c;
}

/// A library subcircuit whose every pin has a pin of that name on some unit of the symbol.
bool Mapper::libraryPart(const Symbol& s, const Subcircuit& def) {
    std::vector<const Pin*> sorted = byNumber(s);
    std::erase_if(sorted, [](const Pin* p) { return p->kind == "no_connect"; });
    if (!sorted.empty() && std::all_of(sorted.begin(), sorted.end(), [](const Pin* p) { return called(*p).empty(); })) {   // a symbol whose pins have no names
        const std::vector<std::string>* line = known.order(def.name, "order");
        for (const std::string& n : { s.value, s.lib.substr(s.lib.find(':') + 1) })
            if (const std::vector<std::string>* own = known.order(n, "order")) line = own;
        std::vector<const Pin*> pins;
        if (line != nullptr)
            for (const std::string& n : *line)
                for (const Pin* p : sorted)
                    if (p->number == n) pins.push_back(p);
        int units = 0;
        for (const Symbol& u : d.symbols) units += u.ref == s.ref && !u.power && u.pins.size() * 2 > def.pins.size();
        const std::string end = units > 1 ? std::string(1, static_cast<char>('A' + s.unit - 1)) : std::string();
        if (pins.size() == def.pins.size()) return add(s, instance(def), pins, end);
        if (sorted.size() != def.pins.size()) return false;
        byOrder.push_back(s.ref + " " + s.value);
        return add(s, instance(def), sorted, end);
    }
    std::vector<const Pin*> found(def.pins.size(), nullptr);
    std::vector<char> here(def.pins.size(), 0);
    std::set<std::string> used;
    const auto look = [&](bool same) {
        for (size_t k = 0; k < def.pins.size(); ++k) {
            if (found[k] != nullptr) continue;
            int best = -1;
            const auto in = [&](const Symbol& u, bool own) {
                for (const Pin& p : u.pins) {
                    const int r = used.count(p.number) != 0 ? -1 : fits(p, def.pins[k], def.name);
                    if (r >= 0 && (!same || r == 0) && (best < 0 || r < best)) best = r, found[k] = &p, here[k] = own;
                }
            };
            in(s, true);
            if (best < 0)
                for (const Symbol& u : d.symbols)
                    if (u.ref == s.ref && !u.power) in(u, false);
            if (found[k] != nullptr) used.insert(found[k]->number);
        }
    };
    look(true);
    look(false);
    std::vector<Placed::Use> uses;
    size_t own = 0;
    for (size_t k = 0; k < found.size(); ++k) {
        if (found[k] == nullptr) {
            const std::vector<std::string>* open = known.order("pins", "open");
            if (open == nullptr || std::find(open->begin(), open->end(), def.pins[k]) == open->end()) return false;
            uses.push_back({});
            own += 1;
            continue;
        }
        own += here[k] != 0;
        uses.push_back(use(found[k]));
        uses.back().drawn = here[k] != 0;
    }
    if (own * 2 < def.pins.size()) return false;   // its supply unit
    int units = 0;
    for (const Symbol& u : d.symbols) units += u.ref == s.ref && !u.power && u.pins.size() * 2 > def.pins.size();
    return addUses(s, instance(def), std::move(uses), units > 1 && end_.empty() ? std::string(1, static_cast<char>('A' + s.unit - 1)) : std::string());
}

bool Mapper::diode(const Symbol& s, const Pin* a, const Pin* k, const std::string& idEnd) {
    pair_ = { a, k };
    const bool ok = semiconductor(s, "D", idEnd);
    pair_.clear();
    return ok;
}

bool Mapper::semiconductor(const Symbol& s, const std::string& kind, const std::string& idEnd) {
    const std::string all = upper(s.lib + " " + s.value + " " + s.prop("Description") + " " + s.prop("ki_description") + " " + s.prop("ki_keywords"));
    std::vector<const Pin*> pins;
    std::vector<std::string> types;
    if (kind == "D") {
        pins = !pair_.empty() ? pair_ : std::vector<const Pin*>{ named(s, { "a", "anode" }), named(s, { "k", "cathode" }) };
        if (!pins[0] || !pins[1]) {
            const std::vector<const Pin*> n = byNumber(s);
            if (n.size() != 2) return false;
            pins = { n[1], n[0] };   // KiCad's diodes: pin 1 is the cathode
        }
        types = { "D" };
    } else if (named(s, { "b" }) && named(s, { "c" }) && named(s, { "e" })) {
        pins = { named(s, { "c" }), named(s, { "b" }), named(s, { "e" }) };
        types = has(all, "PNP") ? std::vector<std::string>{ "PNP" } : has(all, "NPN") ? std::vector<std::string>{ "NPN" } : std::vector<std::string>{ "NPN", "PNP" };
    } else if (named(s, { "g" }) && named(s, { "d" }) && named(s, { "s" })) {
        pins = { named(s, { "d" }), named(s, { "g" }), named(s, { "s" }) };
        const bool p = has(all, "PMOS") || has(all, "P-CH") || has(all, "PJF") || has(all, "P-JFET") || has(all, "P-MOS");
        const bool n = has(all, "NMOS") || has(all, "N-CH") || has(all, "NJF") || has(all, "N-JFET") || has(all, "N-MOS");
        const bool j = has(all, "JFET") || has(all, "NJF") || has(all, "PJF");
        if (p && !n) types = j ? std::vector<std::string>{ "PJFET" } : std::vector<std::string>{ "PMOS", "PVDMOS" };
        else if (n && !p) types = j ? std::vector<std::string>{ "NJFET" } : std::vector<std::string>{ "NMOS", "NVDMOS" };
        else types = { "NMOS", "PMOS", "NVDMOS", "PVDMOS", "NJFET", "PJFET" };
    } else {
        return false;
    }
    if (kind != "D")   // B, C and E are inputs of many a chip
        for (const Pin& p : s.pins)
            for (std::string n : called(p)) {
                while (!n.empty() && std::isdigit(static_cast<unsigned char>(n.back()))) n.pop_back();
                static const std::set<std::string> fine{ "", "b", "c", "e", "g", "d", "s", "sub", "tab", "case", "nc", "pad", "ep", "ks", "ss", "sk", "ds", "bulk", "body" };
                if (fine.count(n) == 0) return false;
            }
    const std::string libName = has(s.lib, ":") ? s.lib.substr(s.lib.find(':') + 1) : s.lib;
    const LibraryModel* m = model(s.value, types);
    if (m == nullptr) m = model(libName, types);
    const bool byRating = m == nullptr && subckt(s.value) == nullptr && (m = nearest(s, types)) != nullptr;
    Component c;
    c.type = m ? m->type : types[0];
    if (m) {
        applyModel(c, *m);
        if (byRating) near.push_back(s.ref + " " + s.value + " as " + m->name);
        else if (upper(m->name) != upper(s.value)) alike.push_back(s.ref + " " + s.value + " as " + m->name);
    } else {
        if (const Subcircuit* def = subckt(s.value)) {   // a Darlington
            if (libraryPart(s, *def)) return true;
        }
        double v = 0;
        if (has(all, "LED") || has(" RED GREEN YELLOW BLUE WHITE ORANGE AMBER ", (" " + upper(s.value) + " ").c_str())) c.set("is", 1e-20).set("n", 1.8);
        else if (has(all, "SCHOTTKY")) c.set("is", 1e-7).set("n", 1.05);
        else if (has(all, "ZENER")) {
            if (value(s, s.value, v) && v > 0.5 && v < 400) c.set("bv", v);
            else c.set("bv", 5.1);
        }
        generic.push_back(s.ref + " " + s.value);
    }
    return add(s, c, pins, idEnd);
}

}  // namespace ohm::kicad
