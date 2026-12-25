// src/core/sch_chip.cpp - how a library chip is drawn: the .drawing line of its definition, and where that puts its
// pins.  "*.drawing", as a comment for other SPICE programs, is read the same (sim_spice_lines.cpp).
#include "schematic.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>

namespace ohm {

namespace {

std::vector<std::string> commaList(const std::string& s) {
    std::vector<std::string> out(1);
    for (const char c : s) {
        if (c == ',') out.emplace_back();
        else out.back() += c;
    }
    return out;
}

std::string lowerOf(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

/// The characters of a text, for how wide it is.
size_t letters(const std::string& s) {
    size_t n = 0;
    for (const char c : s) n += (static_cast<unsigned char>(c) & 0xC0) != 0x80;
    return n;
}

}  // namespace

ChipSize chipSize(const ChipDrawing& d) {
    ChipSize s;
    if (d.shape == ChipDrawing::Shape::Amp) return { 2, 2, 2, 1 };
    size_t left = 0, right = 0, across = 0;
    bool ends = false;
    for (const PinSpot& p : d.pins) {
        const bool level = p.side == 'L' || p.side == 'R';
        (level ? s.rows : s.cols) = std::max(level ? s.rows : s.cols, p.slot + 1);
        ends = ends || !level;
        if (p.side == 'L') left = std::max(left, letters(p.label));
        else if (p.side == 'R') right = std::max(right, letters(p.label));
        else across = std::max(across, letters(p.label));
    }
    const int names = static_cast<int>((static_cast<double>(left + right) * 0.36 + 1.6) / 2 + 0.999);   // room for the names side by side
    const int tops = static_cast<int>(static_cast<double>(across) * 0.18 + 0.999) + s.cols - 1;
    s.w = std::clamp(std::max({ 2, s.cols, names, tops }), 2, 40);
    s.h = std::max(1, s.rows) + (ends ? 1 : 0);
    return s;
}

Pt chipPin(const ChipDrawing& d, const PinSpot& p) {
    const ChipSize s = chipSize(d);
    if (d.shape == ChipDrawing::Shape::Amp) {
        if (p.side == 'L') return { -3, p.slot == 0 ? -1 : 1 };
        return p.side == 'R' ? Pt{ 3, 0 } : Pt{ 0, p.side == 'T' ? -2 : 2 };
    }
    const int y = 2 * p.slot - (std::max(s.rows, 1) - 1), x = 2 * p.slot - (std::max(s.cols, 1) - 1);
    if (p.side == 'L') return { -s.w - 1, y };
    if (p.side == 'R') return { s.w + 1, y };
    return { x, p.side == 'T' ? -s.h - 1 : s.h + 1 };
}

ChipDrawing drawingOf(const Subcircuit& def) {
    ChipDrawing d;
    std::istringstream in(def.text);
    for (std::string line; std::getline(in, line);) {
        if (line.rfind("*.", 0) == 0) line.erase(0, 1);
        if (lowerOf(line.substr(0, 8)) != ".drawing") continue;
        std::istringstream words(line);
        std::vector<std::string> place, labels, numbers;
        for (std::string w; words >> w;) {
            const size_t eq = w.find('=');
            if (eq == std::string::npos) continue;
            const std::string key = lowerOf(w.substr(0, eq)), value = w.substr(eq + 1);
            if (key == "shape") d.shape = lowerOf(value) == "opamp" ? ChipDrawing::Shape::Amp : ChipDrawing::Shape::Box;
            else if (key == "place") place = commaList(value);
            else if (key == "labels") labels = commaList(value);
            else if (key == "numbers") numbers = commaList(value);
        }
        if (place.size() != def.pins.size()) return {};
        for (size_t k = 0; k < place.size(); ++k) {
            PinSpot p;
            p.side = place[k].empty() ? '?' : static_cast<char>(std::toupper(static_cast<unsigned char>(place[k][0])));
            p.slot = place[k].size() > 1 ? std::atoi(place[k].c_str() + 1) : 0;
            if (std::string("LRTB").find(p.side) == std::string::npos || p.slot < 0 || p.slot > 99) return {};
            for (const PinSpot& o : d.pins)
                if (o.side == p.side && o.slot == p.slot) return {};   // two pins at one place
            p.label = k < labels.size() && !labels[k].empty() ? labels[k] : def.pins[k];
            if (k < numbers.size()) p.number = numbers[k];
            d.pins.push_back(std::move(p));
        }
        if (d.shape == ChipDrawing::Shape::Amp)
            for (const PinSpot& p : d.pins)
                if (p.slot > (p.side == 'L' ? 1 : 0)) return {};
        return d;
    }
    return d;
}

bool isLogicOutput(const Subcircuit& def, const std::string& pin) {
    std::istringstream in(def.text);
    for (std::string line; std::getline(in, line);) {
        std::istringstream words(lowerOf(line));
        std::string word;
        std::vector<std::string> nets;
        if (!(words >> word) || word[0] != 'u') continue;
        while (words >> word && word != "logic" && word != "micro") nets.push_back(word);
        if (word == "micro") {   // hardly anyone uses every pin of a microcontroller; its supply it needs, unless it makes that itself
            const std::string p = lowerOf(pin), text = "\n" + lowerOf(def.text);
            return nets.size() > 2 && p != nets.back() && (p != nets[nets.size() - 2] || text.find("\nv") != std::string::npos);
        }
        size_t outputs = 0;
        while (words >> word)
            if (word.rfind("outputs=", 0) == 0) outputs = static_cast<size_t>(std::atoi(word.c_str() + 8));
        for (size_t i = 0; i < std::min(outputs, nets.size()); ++i)
            if (nets[i] == lowerOf(pin)) return true;
    }
    return false;
}

std::string drawingLine(const ChipDrawing& d) {
    std::string place, labels, numbers;
    bool any = false;
    for (const PinSpot& p : d.pins) {
        const char* comma = place.empty() ? "" : ",";
        place += comma + std::string(1, p.side) + std::to_string(p.slot);
        labels += comma + p.label;
        numbers += comma + p.number;
        any = any || !p.number.empty();
    }
    return std::string("*.drawing shape=") + (d.shape == ChipDrawing::Shape::Amp ? "opamp" : "box") + " place=" + place + " labels=" + labels +
           (any ? " numbers=" + numbers : "");
}

std::string pinTextError(const std::string& t) {
    if (letters(t) > 16) return "A pin's name has at most 16 characters";
    for (const char c : t)
        if (static_cast<unsigned char>(c) <= ' ' || c == ',' || c == ';' || c == '"' || c == '{' || c == '}') return "A pin's name has no spaces, commas, semicolons or braces";
    return {};
}

bool drawnAsAmp(const Subcircuit& def) { return isOpAmp(def.pins) && !drawingOf(def).has(); }

}  // namespace ohm
