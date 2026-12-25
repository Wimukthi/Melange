// src/app/ai_draw_parts.cpp - ai_draw.h: the list of Melange's parts that the AI is told, made from the library: the
// parts of one kind with the same pins on one line.
#include "ai_draw.h"

#include <algorithm>
#include <map>

namespace ohm {

namespace {

constexpr size_t kMostNames = 26;               ///< of one kind; the library has the usual ones first

struct Row {
    std::string head, pins;
    std::vector<std::string> names;
    size_t all = 0;
};

/// "NAND gate" of "NAND gate, 2 inputs, high-speed CMOS".
std::string headOf(const std::string& note, const std::string& other) {
    std::string h = note.substr(0, note.find_first_of(",:;("));
    while (!h.empty() && h.back() == ' ') h.pop_back();
    if (h.size() > 60) h = h.substr(0, h.rfind(' ', 60));
    return h.empty() ? other : h;
}

void put(std::vector<Row>& rows, std::map<std::string, size_t>& known, const std::string& head, const std::string& pins, const std::string& name) {
    const auto [it, fresh] = known.try_emplace(head + "|" + pins, rows.size());
    if (fresh) rows.push_back({ head, pins, {}, 0 });
    Row& r = rows[it->second];
    ++r.all;
    if (r.names.size() < kMostNames) r.names.push_back(name);
}

std::string lineOf(const Row& r) {
    std::string t = r.head + (r.pins.empty() ? "" : " [" + r.pins + "]") + ":";
    for (const std::string& n : r.names) t += " " + n;
    return t + (r.all > r.names.size() ? " and more\n" : "\n");
}

}  // namespace

std::string drawParts(const Library& lib, size_t most) {
    static const std::pair<const char*, const char*> kModels[] = {
        { "D", "D lines: diode [anode cathode]" },         { "NPN", "Q lines: NPN transistor [c b e]" },   { "PNP", "Q lines: PNP transistor [c b e]" },
        { "NVDMOS", "M lines: N-channel MOSFET [d g s s]" }, { "PVDMOS", "M lines: P-channel MOSFET [d g s s]" },
        { "NMOS", "M lines: N-channel MOSFET, small [d g s s]" }, { "PMOS", "M lines: P-channel MOSFET, small [d g s s]" },
        { "NJFET", "J lines: N-channel JFET [d g s]" },    { "PJFET", "J lines: P-channel JFET [d g s]" },
    };
    std::vector<Row> rows;
    std::map<std::string, size_t> known;
    for (const auto& [type, says] : kModels)
        for (const LibraryModel& m : lib.models)
            if (m.type == type) put(rows, known, m.type == "D" ? "D lines, anode then cathode: " + headOf(lib.note(m.name), "Diode") : says, "", m.name);
    const size_t chips = rows.size();
    for (const bool micro : { false, true })   // microcontrollers last: their long lists of pins would crowd out the rest
        for (const Subcircuit& s : lib.subckts) {
            if (microCode(s).empty() == micro) continue;
            std::string pins;
            for (const std::string& p : s.pins) pins += (pins.empty() ? "" : " ") + p;
            put(rows, known, headOf(lib.note(s.name), "Chip"), pins, subcktTitle(s));
        }
    std::string out;
    size_t left = 0;
    bool told = false;
    constexpr size_t kLast = 60;   // the line that says how many are missing
    for (size_t k = 0; k < rows.size(); ++k) {
        const std::string l = (k >= chips && !told ? "X lines, the pins in this order:\n" : "") + lineOf(rows[k]);
        if (out.size() + l.size() + kLast > most) {
            ++left;
            continue;
        }
        out += l;
        told = told || k >= chips;
    }
    return out + (left > 0 ? "(" + std::to_string(left) + " more kinds are left out here.)\n" : "");
}

}  // namespace ohm
