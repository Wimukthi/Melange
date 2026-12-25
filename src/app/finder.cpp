// src/app/finder.cpp - the part search: what it can find (every part type, the markers, every model and subcircuit of
// the library), which of it the typed words match and in what order, and where its box is.  The same list, limited to
// the models one part can take, is the model picker.  app_finder.cpp works it, render_finder.cpp draws it.
#include "ui.h"

#include "editor_internal.h"

#include <algorithm>
#include <cctype>
#include <map>

namespace ohm {

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

/// More words a person may search a part type by.
const char* wordsFor(const std::string& type) {
    static const std::map<std::string, const char*> k = {
        { "R", "ohm" }, { "C", "condenser farad" }, { "L", "coil choke henry" },
        { "V", "battery dc ac sine square triangle pulse pwl supply signal generator" }, { "I", "dc ac sine pulse" },
        { "D", "rectifier zener schottky led" }, { "NPN", "bjt" }, { "PNP", "bjt" }, { "NMOS", "mosfet fet" },
        { "PMOS", "mosfet fet" }, { "NMOS4", "nmos fet body" }, { "PMOS4", "pmos fet body" }, { "NVDMOS", "nmos mosfet fet vdmos switch" }, { "PVDMOS", "pmos mosfet fet vdmos switch" }, { "NJFET", "fet" }, { "PJFET", "fet" },
        { "E", "vcvs gain" }, { "G", "vccs transconductance" }, { "F", "cccs" }, { "H", "ccvs transresistance" },
        { "K", "transformer mutual inductance" }, { "B", "arbitrary expression math multiplier bsource" },
        { "T", "transmission line coax cable delay reflection impedance tline ltra" }, { "Laplace", "transfer function filter pole zero integrator control pid hs delay" },
        { "OpAmp", "operational amplifier opamp comparator" }, { "Switch", "button contact" }, { "Gate", "and nand or nor xor xnor digital logic" }, { "Inverter", "not gate buffer schmitt digital logic" },
        { "DFF", "flipflop latch register counter digital logic" }, { "JKFF", "flipflop toggle counter digital logic" }, { "Clock", "oscillator square wave pulse timer digital" },
        { "PWM", "pulse width modulation duty motor dimmer digital" }, { "X", "subckt library block" } };
    const auto it = k.find(type);
    return it == k.end() ? "" : it->second;
}

/// The first numbers of a model, as the properties call them: "NPN transistor:  Saturation current 6.7f, ...".
std::string modelDetail(const LibraryModel& m, const TypeInfo& ti) {
    std::string out = ti.title;
    int n = 0;
    for (const ParamDef& pd : ti.params) {
        const auto it = m.params.find(pd.name);
        if (pd.advanced || it == m.params.end() || n >= 2) continue;
        out += (n++ == 0 ? ":  " : ", ") + pd.label + " " + formatValue(it->second * pd.display, pd.unit == "Ohm" ? "" : pd.unit);
    }
    return out;
}

FinderRow row(Part::Type what, const std::string& type, const std::string& label, const std::string& detail, const std::string& words) {
    FinderRow r;
    r.what = what;
    r.type = type;
    r.label = label;
    r.detail = detail;
    r.words = words;
    return r;
}

/// How well a row matches one word: 0 not at all, 4 best.
int matchOf(const FinderRow& r, const std::string& word) {
    const std::string label = lower(r.label);
    if (label == word) return 4;
    if (label.rfind(word, 0) == 0) return 3;
    if (label.find(word) != std::string::npos) return 2;
    return lower(r.detail + " " + r.words + " " + r.type).find(word) != std::string::npos ? 1 : 0;
}

}  // namespace

std::vector<FinderRow> finderRows(const Library& lib, const Component* picker, const std::string& text, const std::vector<std::string>& sheets) {
    std::vector<FinderRow> all;
    const std::string want = picker == nullptr ? std::string() : ed::modelKind(*picker);
    if (picker == nullptr) {
        for (const TypeInfo& ti : partTypes())   // not the insides of a library chip, nor the simple MCU of older files
            if (ti.name != "Micro" && ti.name != "Logic" && ti.name != "MCU") all.push_back(row(Part::Type::Component, ti.name, ti.title, "Part", wordsFor(ti.name)));
        all.push_back(row(Part::Type::Ground, "", "Ground", "Marker", "gnd earth 0 reference"));
        all.push_back(row(Part::Type::Probe, "", "Probe", "Marker", "scope trace measure"));
        all.push_back(row(Part::Type::Label, "", "Net label", "Marker", "name port flag wire"));
        all.push_back(row(Part::Type::Note, "", "Text note", "Marker", "comment annotation"));
        all.push_back(row(Part::Type::Label, "", "Port", "Marker: a pin of the sheet's block", "sheet hierarchical pin"));
        all.back().model = "port";
        all.push_back(row(Part::Type::Component, "X", "New sheet", "A block that holds its own drawing", "hierarchical block subcircuit"));
        all.back().model = "sheet:";
        for (const std::string& name : sheets) {
            all.push_back(row(Part::Type::Component, "X", name, "Another block of this sheet", "sheet hierarchical block"));
            all.back().model = "sheet:" + name;
        }
    } else if (want != "X") {
        all.push_back(row(Part::Type::Component, picker->type, "No model", "Keep the part's values as they are", "none generic ideal"));
    }
    for (const LibraryModel& m : lib.models) {
        if (picker != nullptr && !ed::modelFits(*picker, m)) continue;
        const TypeInfo* ti = findType(m.type);
        if (ti == nullptr) continue;
        FinderRow r = row(Part::Type::Component, picker != nullptr ? picker->type : m.type, m.name, lib.note(m.name).empty() ? modelDetail(m, *ti) : lib.note(m.name), wordsFor(m.type));
        r.model = m.name;
        all.push_back(r);
    }
    for (const Subcircuit& s : lib.subckts) {
        if (picker != nullptr && want != "X") continue;
        std::string detail = "Subcircuit, " + std::to_string(s.pins.size()) + (s.pins.size() == 1 ? " pin:" : " pins:");
        for (const std::string& p : s.pins) detail += " " + p;
        const std::string& note = lib.note(s.name);
        FinderRow r = row(Part::Type::Component, "X", subcktTitle(s), note.empty() ? detail : note, (microCode(s).empty() ? "subckt library " : "subckt library microcontroller mcu micro arduino program code c processor digital ") + detail);
        r.model = subcktTitle(s);
        r.pins = static_cast<int>(s.pins.size());
        all.push_back(r);
    }

    // Every word has to match; the better matches come first, equal ones in the list's own order.
    std::vector<std::string> words(1);
    for (const char c : lower(text)) {
        if (c != ' ') words.back() += c;
        else if (!words.back().empty()) words.emplace_back();
    }
    if (words.back().empty()) words.pop_back();
    std::vector<std::pair<int, size_t>> found;
    for (size_t i = 0; i < all.size(); ++i) {
        int score = 0;
        bool ok = true;
        for (const std::string& w : words) {
            const int m = matchOf(all[i], w);
            ok = ok && m > 0;
            score += m;
        }
        if (ok) found.emplace_back(score, i);
    }
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<FinderRow> out;
    for (const auto& f : found) out.push_back(all[f.second]);
    return out;
}

FinderGeom finderGeom(const UiState& s) {
    FinderGeom g;
    if (!s.finder.open) return g;
    constexpr float kRow = 32, kHead = 78, kFoot = 28;
    const float w = std::min(620.0f, s.w - 40), room = s.h - 160 - kHead - kFoot;
    g.capacity = std::clamp(static_cast<int>(room / kRow), 3, 12);
    const float x = (s.w - w) / 2, y = std::max(20.0f, std::min(90.0f, s.h * 0.1f));
    g.box = { x, y, x + w, y + kHead + kFoot + kRow * static_cast<float>(g.capacity) };
    g.input = { x + 14, y + 36, x + w - 14, y + 68 };
    g.foot = { x + 14, g.box.y1 - kFoot, x + w - 14, g.box.y1 };
    const int n = static_cast<int>(s.finder.rows.size());
    g.top = std::clamp(s.finder.top, 0, std::max(0, n - g.capacity));
    for (int k = 0; k < g.capacity && g.top + k < n; ++k) {
        const float ry = y + kHead + kRow * static_cast<float>(k);
        g.rows.push_back({ x + 8, ry, x + w - 14, ry + kRow });
    }
    return g;
}

int finderRowAt(const UiState& s, float x, float y) {
    const FinderGeom g = finderGeom(s);
    for (size_t k = 0; k < g.rows.size(); ++k)
        if (g.rows[k].has(x, y)) return g.top + static_cast<int>(k);
    return -1;
}

}  // namespace ohm
