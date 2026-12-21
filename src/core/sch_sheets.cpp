// src/core/sch_sheets.cpp - names of nets and buses, sheets and the pins of their blocks.
#include "sch_net.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <set>

namespace ohm {

namespace {

bool plainName(const std::string& name) {
    if (name.empty()) return false;
    for (char c : name)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '+' && c != '-') return false;
    return true;
}

bool holds(const Schematic& s, const std::string& outer, const std::string& inner, std::set<std::string>& seen) {
    if (outer == inner) return true;
    const Sheet* sh = seen.insert(outer).second ? findSheet(s, outer) : nullptr;
    if (sh == nullptr) return false;
    for (const Part& p : sh->parts)
        if (isBlock(p) && holds(s, p.comp.subckt, inner, seen)) return true;
    return false;
}

}  // namespace

std::vector<std::string> busNets(const std::string& name) {
    const size_t open = name.find('['), dots = name.find("..", open == std::string::npos ? 0 : open);
    if (open == std::string::npos || dots == std::string::npos || name.back() != ']' || !plainName(name.substr(0, open))) return {};
    const std::string a = name.substr(open + 1, dots - open - 1), b = name.substr(dots + 2, name.size() - dots - 3);
    for (const std::string* n : { &a, &b }) {
        if (n->empty() || n->size() > 3) return {};
        for (char c : *n)
            if (!std::isdigit(static_cast<unsigned char>(c))) return {};
    }
    const int from = std::atoi(a.c_str()), to = std::atoi(b.c_str()), step = to < from ? -1 : 1;
    if (std::abs(to - from) >= 64) return {};
    std::vector<std::string> out;
    for (int k = from;; k += step) {
        out.push_back(name.substr(0, open) + std::to_string(k));
        if (k == to) return out;
    }
}

std::string probeSettingError(const std::string& name, double v) {
    const bool flag = v == 0 || v == 1;
    if (name == "show" || name == "invert") return flag ? "" : "a probe's " + name + " is 0 or 1";
    if (name == "coupling") return v == 0 || v == 1 || v == 2 ? "" : "a probe's coupling is 0 (DC), 1 (AC) or 2 (ground)";
    if (name == "pos") return v >= -8 && v <= 8 ? "" : "a probe's pos is -8 to 8 divisions";
    if (name == "vdiv") return v == 0 || (v >= 1e-9 && v <= 1e6) ? "" : "a probe's vdiv is 0 (automatic) or 1n to 1MEG";
    return "a probe has no setting named " + name;
}

std::string checkLabelName(const std::string& name) {
    if (name.empty()) return "A net label needs a name";
    if (name.size() > 40) return "A net name has at most 40 characters";
    if (name.find_first_of("[].") != std::string::npos) {
        if (busNets(name).empty()) return "A bus is named like D[0..7], at most 64 nets: " + name;
        return {};
    }
    if (!plainName(name)) return "A net name has only letters, digits, _ + and -: " + name;
    return {};
}

const Sheet* findSheet(const Schematic& s, const std::string& name) {
    for (const Sheet& sh : s.sheets)
        if (sh.name == name) return &sh;
    return nullptr;
}

bool sheetHolds(const Schematic& s, const std::string& outer, const std::string& inner) {
    std::set<std::string> seen;
    return holds(s, outer, inner, seen);
}

void refreshBlocks(Schematic& s) {
    const auto refresh = [&](std::vector<Part>& parts) {
        for (Part& b : parts) {
            if (!isBlock(b)) continue;
            std::vector<const Part*> sides[2];
            if (const Sheet* sh = findSheet(s, b.comp.subckt))
                for (const Part& p : sh->parts)
                    if (isPort(p)) sides[(p.rot & 3) == 2 ? 0 : 1].push_back(&p);
            b.comp.nodes.clear();
            for (auto& side : sides) {
                std::stable_sort(side.begin(), side.end(), [](const Part* l, const Part* r) { return l->pos.y != r->pos.y ? l->pos.y < r->pos.y : l->pos.x < r->pos.x; });
                for (const Part* p : side)   // a name twice is one pin
                    if (std::find(b.comp.nodes.begin(), b.comp.nodes.end(), p->comp.expr) == b.comp.nodes.end()) b.comp.nodes.push_back(p->comp.expr);
                if (&side == &sides[0]) b.left = static_cast<int>(b.comp.nodes.size());
            }
        }
    };
    refresh(s.parts);
    for (Sheet& sh : s.sheets) refresh(sh.parts);
    const auto library = [&](std::vector<Part>& parts) {
        for (Part& p : parts) {
            if (p.type != Part::Type::Component || p.comp.type != "X" || isBlock(p)) continue;
            std::string name = p.comp.subckt;
            for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            for (const Subcircuit& d : s.subckts)
                if (d.name == name) {
                    p.drawing = drawingOf(d);
                    if (p.drawing.has() && p.comp.model == "opamp") p.comp.model.clear();
                    if (!isAmp(p.comp)) p.left = drawnLeft(d);
                }
        }
    };
    library(s.parts);
    for (Sheet& sh : s.sheets) library(sh.parts);
}

int drawnLeft(const Subcircuit& def) {
    size_t at = 0;
    while (at < def.text.size()) {
        size_t end = def.text.find('\n', at);
        if (end == std::string::npos) end = def.text.size();
        std::string line = def.text.substr(at, end - at);
        at = end + 1;
        for (char& c : line) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (line.rfind(".drawing", 0) != 0 || line.find("place=") != std::string::npos) continue;
        const size_t k = line.find("left=");
        if (k == std::string::npos) continue;
        const int n = std::atoi(line.c_str() + k + 5);
        return n >= 0 && n <= static_cast<int>(def.pins.size()) ? n : -1;
    }
    return -1;
}

}  // namespace ohm
