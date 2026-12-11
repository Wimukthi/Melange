// src/core/sch_ltspice_sym.cpp - LTspice's symbols (.asy), see sch_deck.h.
#include "sch_deck.h"

#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace ohm::deck {

std::vector<std::string> linesOf(const std::string& text) {
    std::vector<std::string> out;
    std::istringstream in(text);
    for (std::string l; std::getline(in, l);) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        out.push_back(l);
    }
    return out;
}

/// The words of a line; the last takes the rest.
std::vector<std::string> wordsOf(const std::string& line, size_t most) {
    std::vector<std::string> out;
    size_t p = 0;
    while (p < line.size() && out.size() < most) {
        while (p < line.size() && line[p] == ' ') ++p;
        if (p >= line.size()) break;
        const size_t e = out.size() + 1 == most ? line.size() : std::min(line.find(' ', p), line.size());
        out.push_back(line.substr(p, e - p));
        p = e;
    }
    return out;
}

long long num(const std::string& s) { return std::strtoll(s.c_str(), nullptr, 10); }

namespace {

Shape shapeOf(const std::string& text) {
    Shape s;
    for (const std::string& l : linesOf(text)) {
        const std::vector<std::string> w = wordsOf(l, 3);
        if (w.empty()) continue;
        if (w[0] == "SymbolType" && w.size() > 1) s.block = w[1] == "BLOCK";
        else if (w[0] == "SYMATTR" && w.size() > 1) s.attrs[w[1]] = w.size() > 2 ? w[2] : std::string();
        else if (w[0] == "PIN" && w.size() > 2) s.pins.push_back({ num(w[1]), num(w[2]), 0, {} });
        else if (w[0] == "PINATTR" && w.size() > 2 && !s.pins.empty()) {
            if (w[1] == "PinName") s.pins.back().name = w[2];
            if (w[1] == "SpiceOrder") s.pins.back().order = static_cast<int>(num(w[2]));
        }
    }
    int last = 0;
    for (const Shape::Pin& p : s.pins) last = std::max(last, p.order);
    for (Shape::Pin& p : s.pins)
        if (p.order <= 0) p.order = ++last;
    std::stable_sort(s.pins.begin(), s.pins.end(), [](const Shape::Pin& a, const Shape::Pin& b) { return a.order < b.order; });
    return s;
}

}  // namespace

const Shape* Shapes::find(const std::string& dir, const std::string& rawName) {
    std::string name = rawName;
    std::replace(name.begin(), name.end(), '\\', '/');
    const auto it = shapes_.find(name);
    if (it != shapes_.end()) return it->second.pins.empty() && !it->second.block ? nullptr : &it->second;
    Shape& out = shapes_[name];
    const std::string base = lower(stemOf(name + ".asy"));
    std::vector<std::string> paths{ joinPath(dir, name + ".asy"), joinPath(dir, base + ".asy") };
    for (const std::string& f : ltspiceFiles().folders) paths.push_back(joinPath(f, "sym/" + name + ".asy"));
    std::string text;
    for (const std::string& p : paths)
        if (fileThere(p) && readText(p, text)) return &(out = shapeOf(text));
    const auto in = symbolIndex().find(base);
    if (in != symbolIndex().end() && readText(in->second, text)) return &(out = shapeOf(text));
    if (!ownRead_) {
        ownRead_ = true;
        if (readText(ltspiceFiles().symbols, text)) {
            std::string* to = nullptr;
            for (const std::string& l : linesOf(text)) {
                if (l.rfind("SYMBOL ", 0) == 0) to = &own_[lower(l.substr(7))];
                else if (to != nullptr) *to += l + "\n";
            }
        }
    }
    auto own = own_.find(base);
    if (own == own_.end() && lower(name).rfind("opamps/", 0) == 0) own = own_.find("opamp2");   // most of them are drawn alike
    if (own != own_.end()) {
        out = shapeOf(own->second);
        if (own->first != base) out.attrs["Value"] = out.attrs["Value2"] = stemOf(name + ".asy");
        return &out;
    }
    return nullptr;
}

}  // namespace ohm::deck
