// src/core/sch_kicad_chips.cpp - the parts a KiCad symbol may be beyond the plain ones: chips with several channels in one
// symbol, fixed regulators, and the nearest library part by its ratings.
// The names and numbers it goes by are in lib/Import known.txt.  See sch_kicad_parts.h.
#include "sch_kicad_parts.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <regex>

namespace ohm::kicad {

std::string partName(const Symbol& s) { return has(s.lib, ":") ? s.lib.substr(s.lib.find(':') + 1) : s.lib; }
std::string about(const Symbol& s) { return upper(s.prop("Description") + " " + s.prop("ki_description") + " " + s.prop("ki_keywords")); }

namespace {

/// "1in+" and "in1+" and "out1" -> channel '1' of "in+" and "out"; "outa" -> 'a' of "out".  0: no channel in it.
char channelOf(const std::string& n, bool letters, std::string& stem) {
    const auto mark = [&](char c) { return letters ? c >= 'a' && c <= 'h' : c >= '1' && c <= '9'; };
    const auto take = [&](size_t at) {
        stem = n.substr(0, at) + n.substr(at + 1);
        const size_t real = static_cast<size_t>(std::count_if(stem.begin(), stem.end(), [](char c) { return std::isalpha(static_cast<unsigned char>(c)); }));
        return !stem.empty() && (!letters || real >= 2 || stem == "+" || stem == "-") ? n[at] : '\0';
    };
    if (n.size() < 2) return 0;
    if (mark(n.front()) && !std::isdigit(static_cast<unsigned char>(n[1]))) return take(0);
    size_t end = n.size() - 1;
    if ((n[end] == '+' || n[end] == '-') && end > 0) --end;
    if (mark(n[end]) && (end == 0 || !std::isdigit(static_cast<unsigned char>(n[end - 1])))) return take(end);
    if (end + 1 < n.size() && end + 1 == n.size() - 1 && mark(n.back())) return take(n.size() - 1);
    if (!letters && n.back() == 'n' && n.size() > 2 && mark(n[n.size() - 2])) return take(n.size() - 2);   // "clr1n": it had a bar
    return 0;
}

}  // namespace

std::vector<std::string> Mapper::called(const Pin& p) {
    const std::string n = plain(p.name);
    if (n.empty() || p.name == p.number) return {};
    const bool bar = p.name.size() > 1 && (p.name[0] == '~' || p.name[0] == '/');
    if (!bar) return { n };
    return n == "q" ? std::vector<std::string>{ "qn" } : std::vector<std::string>{ n + "n", n };
}

int Mapper::fits(const Pin& p, const std::string& ours, const std::string& part) const {
    int best = -1;
    for (const std::string& n : called(p)) {
        const int r = known.rank(part, ours, n);
        if (r >= 0 && (best < 0 || r < best)) best = r;
    }
    return best;
}

const Pin* Mapper::pinFor(const Symbol& s, const char* ours) const {
    const Pin* best = nullptr;
    int rank = -1;
    for (const Pin& p : s.pins) {
        const int r = fits(p, ours, "");
        if (r >= 0 && (rank < 0 || r < rank)) best = &p, rank = r;
    }
    return best;
}

/// One symbol of a chip with the same thing several times over (1IN+ 1IN- 1OUT 2IN+ ...), as a symbol for each.
std::vector<Symbol> Mapper::channels(const Symbol& s) {
    for (const bool letters : { false, true }) {
        std::map<char, Symbol> all;
        std::map<char, std::set<std::string>> stems;
        for (const Pin& p : s.pins) {
            const std::vector<std::string> n = called(p);
            std::string stem;
            const char c = n.empty() ? '\0' : channelOf(n[0], letters, stem);
            if (c == 0 || !stems[c].insert(stem).second) continue;
            Pin q = p;
            q.name = stem;
            all[c].pins.push_back(q);
        }
        std::map<std::set<std::string>, std::vector<char>> alike;
        for (const auto& [c, names_] : stems)
            if (names_.size() >= 2) alike[names_].push_back(c);
        std::vector<Symbol> out;
        for (const auto& [names_, cs] : alike) {
            const bool whole = cs.size() == 1 && std::all_of(s.pins.begin(), s.pins.end(), [&](const Pin& p) {   // E1 B1 C1, a unit of its own
                const std::vector<std::string> n = called(p);
                std::string stem;
                return p.kind == "no_connect" || (!n.empty() && channelOf(n[0], letters, stem) == cs[0]);
            });
            if ((cs.size() < 2 && !whole) || cs.size() <= out.size()) continue;
            out.clear();
            for (const char c : cs) {
                Symbol one = s;
                one.pins = all[c].pins;
                one.at = one.pins[0].at;
                out.push_back(std::move(one));
            }
        }
        if (!out.empty()) return out;
    }
    return {};
}

bool Mapper::manyInOne(const Symbol& s) {
    if (!end_.empty() || s.pins.size() < 3) return false;
    const std::vector<Symbol> all = channels(s);
    bool any = false;
    char c = all.size() == 1 ? static_cast<char>('A' + s.unit - 1) : 'A';
    for (const Symbol& one : all) {
        end_ = std::string(1, c++);
        any = manyDiodes(one) || semiconductor(one, "") || opAmp(one) || logic(one) || chip(one) || any;
        end_.clear();
    }
    return any;
}

bool Mapper::chip(const Symbol& s) {
    const Subcircuit* def = subckt(s.value);
    if (def == nullptr) def = subckt(partName(s));
    if (def == nullptr)
        if (const std::string* ours = known.described(about(s), s.pins.size()); ours != nullptr && (def = lib.subckt(*ours)) != nullptr && libraryPart(s, *def)) {
            near.push_back(s.ref + " " + s.value + " as " + upper(def->name));
            return true;
        }
    return def != nullptr && libraryPart(s, *def);
}

/// The library part of the same kind whose volts and amps are nearest, rather above than below.
const LibraryModel* Mapper::nearest(const Symbol& s, const std::vector<std::string>& types) {
    const std::string text = about(s) + " " + upper(s.value + " " + s.lib);
    Rating want = ratingIn(about(s));
    for (const std::string& n : { s.value, partName(s) }) {
        const Rating r = known.rating(n);
        if (r.kind.empty()) continue;
        if (want.volts <= 0) want.volts = r.volts;
        if (want.amps <= 0) want.amps = r.amps;
        if (want.kind.empty() || want.kind == "rectifier") want.kind = r.kind;
    }
    const bool diodes = types[0] == "D";
    if (diodes && want.kind.empty()) want.kind = ratingIn(text).kind;
    if (diodes && has(text, "LED") && !has(text, "OLED")) {
        for (const auto& [word, name] : { std::pair{ "INFRARED", "LED-IR" }, std::pair{ "RED", "LED-RED" }, std::pair{ "GREEN", "LED-GREEN" }, std::pair{ "YELLOW", "LED-YELLOW" },
                                          std::pair{ "BLUE", "LED-BLUE" }, std::pair{ "WHITE", "LED-WHITE" }, std::pair{ "ORANGE", "LED-ORANGE" }, std::pair{ "AMBER", "LED-AMBER" } })
            if (std::regex_search(text, std::regex(std::string("(^|[^A-Z])") + word + "([^A-Z]|$)")))
                if (const LibraryModel* m = lib.model(name)) return m;
        return nullptr;
    }
    if (want.kind == "zener" || want.kind == "tvs") {
        std::smatch m;
        const std::string v = upper(s.value);
        if (std::regex_search(v, m, std::regex("(\\d+)V(\\d)"))) want.volts = std::atof((m[1].str() + "." + m[2].str()).c_str());
        else if (std::regex_search(v, m, std::regex("C(\\d\\d?)$"))) want.volts = std::atof(m[1].str().c_str());
        want.amps = 0;
    }
    if ((want.volts <= 0 && want.amps <= 0) || has(text, "DARLINGTON") || has(text, "DIGITAL") || has(text, "BIAS")) return nullptr;
    if (diodes && want.kind.empty()) want.kind = "rectifier";
    const LibraryModel* best = nullptr;
    double least = want.kind == "zener" || want.kind == "tvs" ? 0.15 : 1e8;
    for (const LibraryModel& m : lib.models) {
        if (std::find(types.begin(), types.end(), m.type) == types.end()) continue;
        const Rating have = ratingIn(lib.note(m.name));
        if (diodes && have.kind != want.kind) continue;
        const double c = want.kind == "zener" || want.kind == "tvs" ? (have.volts > 0 ? std::fabs(std::log(have.volts / want.volts)) : 1e9) : cost(want, have);
        if (c < least) least = c, best = &m;
    }
    return best;
}

/// Several diodes or LEDs in one symbol: a common A or K with RK GK BK, or RA RK GA GK ..., A1 K1 A2 K2.
bool Mapper::manyDiodes(const Symbol& s) {
    std::map<std::string, std::pair<const Pin*, const Pin*>> pairs;
    for (const Pin& p : s.pins) {
        if (p.kind == "no_connect") continue;
        const std::vector<std::string> n = called(p);
        std::smatch m;
        if (n.empty() || n[0] == "ep" || n[0] == "nc") continue;
        if (!std::regex_match(n[0], m, std::regex("([rgbwyc]|[1-9])?([ak])([1-9])?"))) return false;
        (m[2].str() == "a" ? pairs[m[1].str() + m[3].str()].first : pairs[m[1].str() + m[3].str()].second) = &p;
    }
    if (pairs.size() < 2) return false;
    const std::pair<const Pin*, const Pin*> common = pairs[""];
    pairs.erase("");
    for (auto& [tag, two] : pairs) {
        if (!two.first) two.first = common.first;
        if (!two.second) two.second = common.second;
        if (!two.first || !two.second) return false;
    }
    for (const auto& [tag, two] : pairs) {
        Symbol one = s;
        for (const auto& [letter, word] : { std::pair{ "r", " RED" }, std::pair{ "g", " GREEN" }, std::pair{ "b", " BLUE" }, std::pair{ "w", " WHITE" }, std::pair{ "y", " YELLOW" } })
            if (tag == letter) one.value += word;
        diode(one, two.first, two.second, tag);
    }
    return true;
}

/// A regulator or reference with a fixed output, by the voltage in its name or description.
bool Mapper::regulator(const Symbol& s) {
    const std::string text = about(s), name = upper(s.value), part = upper(partName(s));
    if (s.pins.size() == 2 || (s.pins.size() == 3 && pinFor(s, "cathode") && pinFor(s, "anode") && !pinFor(s, "ref"))) {   // a reference diode
        const Pin *a = pinFor(s, "anode"), *k = pinFor(s, "cathode");
        std::smatch v;
        const std::string t = name + " " + text;
        if (!a || !k || a == k || !has(text, "REFERENCE") || !std::regex_search(t, v, std::regex("(?:-| )(\\d+\\.\\d+)(?: ?V| |$)"))) return false;
        Component z;
        z.type = "D";
        z.set("bv", std::atof(v[1].str().c_str())).set("ibv", 1e-4);
        outputs.push_back(s.ref + " " + s.value + " " + v[1].str() + " V");
        return add(s, z, { a, k });
    }
    const Pin *in = pinFor(s, "vin"), *out_ = pinFor(s, "vout"), *com = pinFor(s, "com");
    const Pin* adj = nullptr;
    for (const Pin& p : s.pins)
        for (const std::string& n : called(p))
            if (n == "adj" || n == "adjust") adj = &p;
    const bool adjustable = adj != nullptr && (com == nullptr || com == adj) && has(text, "REGULATOR");   // like the LM317: 1.25 V from its output to it
    if (adjustable) com = adj;
    if (!in || !out_ || !com || in == out_ || com == in || com == out_) return false;
    size_t others = 0;
    for (const Pin& p : s.pins)
        for (const std::string& n : called(p)) {
            for (const char* no : adjustable ? std::vector<const char*>{} : std::vector<const char*>{ "sw", "lx", "fb", "boot", "bst", "boost", "adj", "comp", "phase", "ph", "l1", "l2", "cap+", "c1+", "set", "vin-", "vout-", "in-", "out-" })
                if (n == no) return false;
            others += fits(p, "vin", "") < 0 && fits(p, "vout", "") < 0 && fits(p, "com", "") < 0;
        }
    if (has(text, "SWITCHING") || has(text, "BUCK") || has(text, "BOOST") || has(text, "STEP-") || has(text, "DC-DC") || has(text, "DC/DC") || has(text, "CHARGE PUMP")) return false;
    const bool said = has(text, "REGULATOR") || has(text, "LDO") || has(text, "DROPOUT") || has(text, "DROP-OUT") || has(text, "VOLTAGE REF");
    if (has(text, "DRIVER")) return false;
    double volts = adjustable ? 1.25 : known.output(s.value);
    if (volts <= 0) volts = known.output(part);
    if (volts <= 0 && !said && others > 3) return false;
    std::smatch m;
    const auto find = [&](const std::string& t, const char* expression) {
        if (volts <= 0 && std::regex_search(t, m, std::regex(expression))) volts = std::atof(m[1].str().c_str());
    };
    if (volts <= 0 && std::regex_search(name, m, std::regex("(\\d+)V(\\d+)"))) volts = std::atof((m[1].str() + "." + m[2].str()).c_str());
    find(name, "[-_ ](\\d+\\.\\d+)");
    if (said) {
        if (!adjustable && known.output(part) <= 0 && std::regex_search(text, std::regex("\\d ?V? ?(?:TO|-|\\.\\.) ?\\d+(?:\\.\\d+)? ?V (?:ADJ|PROG|OUT)"))) return false;   // a range of outputs
        find(text, "(\\d+(?:\\.\\d+)?) ?V ?(?:FIXED|OUTPUT|VOLTAGE REF)");
        find(text, "(?:FIXED|OUTPUT)[^0-9,]{0,20}(\\d+(?:\\.\\d+)?) ?V");
        if (has(text, "REFERENCE")) find(text, "(\\d+(?:\\.\\d+)?) ?V");
        find(name, "-(\\d\\d?)(?:$|[^0-9])");
        if (volts > 24.5) volts /= 10;
    }
    if (volts < 0.4 || volts > 60) return false;
    const bool negative = has(text, "NEGATIVE") || std::regex_search(name, std::regex("^[A-Z]{0,3}79"));
    const Subcircuit* def = lib.subckt(negative ? "LDO-NEG" : "LDO");
    if (def == nullptr) return false;
    Component c = instance(*def);
    const double amps = ratingIn(text).amps;
    c.set("vo", volts);
    if (amps > 0 && amps < 20) c.set("imax", amps);
    if (adjustable) c.set("iq", 5e-5);
    outputs.push_back(s.ref + " " + s.value + " " + (negative ? "-" : "") + formatValue(volts) + " V");
    return add(s, c, negative ? std::vector<const Pin*>{ com, in, out_ } : std::vector<const Pin*>{ in, com, out_ });
}

/// What the models leave out: pins that go somewhere in the drawing and nowhere in the model.
std::string Mapper::ignoredPins(const std::string& ref) const {
    std::string text;
    std::set<std::string> said;
    std::set<std::pair<std::string, int>> modelled;
    for (const Symbol& s : d.symbols)
        if (s.ref == ref)
            for (const Pin& p : s.pins)
                if (taken_.count({ ref, p.number }) != 0) modelled.insert({ plain(p.name), p.net });
    for (const Symbol& s : d.symbols) {
        if (s.ref != ref || s.pins.size() < 2) continue;
        for (const Pin& p : s.pins) {
            const std::string n = plain(p.name);
            if (p.net < 0 || p.kind == "no_connect" || n == "nc" || taken_.count({ ref, p.number }) != 0 || modelled.count({ n, p.net }) != 0 || !said.insert(p.number).second) continue;
            bool joined = false;
            for (const Symbol& o : d.symbols)
                for (const Pin& q : o.pins) joined = joined || (q.net == p.net && !(o.ref == ref && q.number == p.number) && !o.power);
            if (joined) text += (text.empty() ? "" : " ") + (n.empty() ? p.number : p.name);
        }
    }
    return text.empty() ? text : ref + " " + text;
}

}  // namespace ohm::kicad
