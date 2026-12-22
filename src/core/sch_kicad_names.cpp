// src/core/sch_kicad_names.cpp - see sch_kicad_names.h.
#include "sch_kicad_names.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <regex>
#include <sstream>

namespace ohm::kicad {

namespace {

std::string upper(const std::string& s) {
    std::string r;
    for (char c : s) r += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return r;
}
std::string lower(const std::string& s) {
    std::string r;
    for (char c : s) r += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return r;
}
std::vector<std::string> words(const std::string& s) {
    std::istringstream in(s);
    std::vector<std::string> out;
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}
bool likeAt(const char* p, const char* n) {
    for (; *p != 0; ++p, ++n) {
        if (*p == '*') {
            for (;; ++n) {
                if (likeAt(p + 1, n)) return true;
                if (*n == 0) return false;
            }
        }
        if (*n == 0) return false;
        if (*p == '#' ? !std::isdigit(static_cast<unsigned char>(*n)) : *p != '?' && *p != *n) return false;
    }
    return *n == 0;
}
double letterVolts(char c) {
    switch (c) {
        case 'A': return 50;
        case 'B': return 100;
        case 'D': return 200;
        case 'G': return 400;
        case 'J': return 600;
        case 'K': return 800;
        case 'M': return 1000;
        default: return 0;
    }
}
/// The brackets that a part number's start fills; empty when it does not fit, or the expression is wrong.
std::vector<std::string> brackets(const std::string& start, const std::string& part) {
    std::vector<std::string> out;
    if (part.size() > 60) return out;
    try {
        std::smatch m;
        const std::string name = upper(part);
        if (!std::regex_search(name, m, std::regex(start), std::regex_constants::match_continuous)) return out;
        for (size_t k = 1; k < m.size(); ++k)
            if (m[k].matched) out.push_back(m[k].str());
    } catch (const std::regex_error&) {
        out.clear();
    }
    return out;
}

}  // namespace

bool like(const std::string& pattern, const std::string& name) {
    const std::string p = upper(pattern), n = upper(name);
    return likeAt(p.c_str(), n.c_str());
}

Names::Names(const std::vector<std::string>& lines) {
    for (const std::string& text : lines) {
        std::vector<std::string> w = words(text);
        if (w.empty()) continue;
        const std::string word = lower(w[0]);
        if (word == "rating" && w.size() == 5) ratings_.push_back({ lower(w[1]), w[2], w[3], w[4] });
        else if (word == "output" && w.size() == 3) outputs_.push_back({ "", "", w[1], w[2] });
        else {
            Line l;
            l.word = word;
            bool right = false;
            for (size_t k = 1; k < w.size(); ++k)
                if (w[k] == "=" && !right) right = true;
                else (right ? l.right : l.left).push_back(word == "pin" ? lower(w[k]) : w[k]);
            if (!l.left.empty() && !l.right.empty()) lines_.push_back(std::move(l));
        }
    }
}

const std::string* Names::sameAs(const std::string& part) const {
    for (const Line& l : lines_)
        if (l.word == "part")
            for (const std::string& p : l.right)
                if (like(p, part)) return &l.left[0];
    return nullptr;
}

const std::vector<std::string>* Names::order(const std::string& part, const char* word) const {
    for (const Line& l : lines_)
        if (l.word == word)
            for (const std::string& p : l.left)
                if (like(p, part)) return &l.right;
    return nullptr;
}

const std::string* Names::described(const std::string& text, size_t pins) const {
    for (const Line& l : lines_)
        if (l.word == "describe" && l.left.size() == 2 && std::atoi(l.left[1].c_str()) == static_cast<int>(pins)
            && std::all_of(l.right.begin(), l.right.end(), [&](const std::string& w) { return w[0] == '!' ? text.find(upper(w.substr(1))) == std::string::npos : text.find(upper(w)) != std::string::npos; }))
            return &l.left[0];
    return nullptr;
}

int Names::rank(const std::string& part, const std::string& pin, const std::string& theirs) const {
    if (pin == theirs) return 0;
    for (const std::string& ours : { lower(part) + "." + pin, pin })
        for (const Line& l : lines_)
            if (l.word == "pin" && l.left[0] == ours) {
                const auto it = std::find(l.right.begin(), l.right.end(), theirs);
                if (it != l.right.end()) return 1 + static_cast<int>(it - l.right.begin());
            }
    return -1;
}

Rating Names::rating(const std::string& part) const {
    for (const Rule& r : ratings_) {
        const std::vector<std::string> b = brackets(r.start, part);
        const bool fixed = !r.amps.empty() && r.amps[0] == '=';
        if (b.size() != (fixed ? 1u : 2u)) continue;
        Rating out;
        out.kind = r.kind;
        out.amps = fixed ? std::atof(r.amps.c_str() + 1) : std::atof(b[0].c_str()) * std::atof(r.amps.c_str());
        out.volts = r.volts == "L" ? letterVolts(b.back()[0]) : std::atof(b.back().c_str()) * std::atof(r.volts.c_str());
        return out;
    }
    return {};
}

double Names::valueOf(const char* word, const std::string& part) const {
    for (const Line& l : lines_)
        if (l.word == word)
            for (const std::string& p : l.right)
                if (like(p, part)) return std::atof(l.left[0].c_str());
    return 0;
}

double Names::output(const std::string& part) const {
    for (const Rule& r : outputs_) {
        const std::vector<std::string> b = brackets(r.start, part);
        if (b.size() == 1) return std::round(std::atof(b[0].c_str()) * std::atof(r.volts.c_str()) * 1e4) / 1e4;
    }
    return 0;
}

Rating ratingIn(const std::string& description) {
    Rating r;
    const std::string s = upper(description);
    for (size_t k = 0; k < s.size(); ++k) {
        if (!std::isdigit(static_cast<unsigned char>(s[k])) || (k > 0 && (std::isalnum(static_cast<unsigned char>(s[k - 1])) || s[k - 1] == '.'))) continue;
        char* end = nullptr;
        double v = std::strtod(s.c_str() + k, &end);
        size_t e = static_cast<size_t>(end - s.c_str());
        while (e < s.size() && s[e] == ' ') ++e;
        if (e < s.size() && (s[e] == 'M' || s[e] == 'K') && e + 1 < s.size()) v *= s[e++] == 'M' ? 1e-3 : 1e3;
        const bool ends = e + 1 >= s.size() || !std::isalnum(static_cast<unsigned char>(s[e + 1])) || s.compare(e, 2, "VR") == 0;
        if (e < s.size() && ends && s[e] == 'V' && r.volts == 0) r.volts = s.compare(e + 1, 4, " RMS") == 0 || s.compare(e + 1, 5, " VRMS") == 0 ? v * 1.43 : v;
        if (e < s.size() && ends && s[e] == 'A' && r.amps == 0) r.amps = v;
        k = std::max(k, e > 0 ? e - 1 : e);
    }
    const auto says = [&](const char* w) { return s.find(w) != std::string::npos; };
    r.kind = says("BRIDGE") ? "bridge" : says("SCHOTTKY") ? "schottky" : says("ZENER") ? "zener" : says("TRANSIENT") || says("TVS") || says("SUPPRESS") ? "tvs"
           : says("ULTRAFAST") || says("ULTRA FAST") || says("ULTRA-FAST") || says("HYPERFAST") || says("FAST R") ? "fast"
           : says("SWITCHING") || says("SIGNAL") ? "switching" : says("RECTIFIER") ? "rectifier" : "";
    return r;
}

double cost(const Rating& want, const Rating& have) {
    double sum = 0;
    for (const auto& [w, h] : { std::pair{ want.volts, have.volts }, std::pair{ want.amps, have.amps } }) {
        if (w <= 0) continue;
        if (h <= 0) return 1e9;
        const double r = std::log(h / w);
        if (r < -std::log(4.0) || r > std::log(40.0)) return 1e9;
        sum += r < -0.03 ? 1 - 3 * r : std::max(r, 0.0);
    }
    return sum;
}

}  // namespace ohm::kicad
