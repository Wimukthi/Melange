// src/core/sim_spice_lines.cpp - the text of a SPICE deck as logical lines and tokens, and the files that .include and
// .lib bring in.  See sim_spice.h.
#include "sim_spice.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace ohm {
namespace {

std::filesystem::path pathOf(const std::string& s) { return std::filesystem::path(std::u8string(s.begin(), s.end())); }
std::string textOf(const std::filesystem::path& p) {
    const std::u8string u = p.u8string();
    return std::string(u.begin(), u.end());
}

}  // namespace

std::vector<SpiceLogical> spiceLogicalLines(const std::string& text, std::string* title) {
    std::vector<std::string> raw;
    for (size_t start = 0;;) {
        const size_t nl = text.find('\n', start);
        raw.push_back(text.substr(start, nl == std::string::npos ? std::string::npos : nl - start));
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    // The first non-blank non-comment line is the title (when there is one); '*' comments, blank lines and the
    // .control block go away; '+' continues the line before.
    bool titleDone = title == nullptr, inControl = false;
    std::vector<SpiceLogical> logical;
    for (size_t i = 0; i < raw.size(); ++i) {
        std::string ln = raw[i];
        if (!ln.empty() && ln.back() == '\r') ln.pop_back();
        if (spiceStartsWith(spiceLower(ln), "*.program ")) {   // a microcontroller's: the comment lines "*|..." below it, as one line
            std::string program;
            const std::string name = spiceTrim(ln.substr(10));
            for (; i + 1 < raw.size() && spiceStartsWith(raw[i + 1], "*|"); ++i) {
                std::string l = raw[i + 1].substr(2);
                if (!l.empty() && l.back() == '\r') l.pop_back();
                program += l + "\n";
            }
            if (titleDone && !inControl) logical.push_back({ static_cast<int>(i) + 1, ".program " + name + " " + spiceHex(program) });
            continue;
        }
        const size_t semi = ln.find(';');
        if (semi != std::string::npos) ln.erase(semi);
        ln = spiceTrim(ln);
        if (spiceStartsWith(spiceLower(ln), "*.drawing")) ln.erase(0, 1);   // Melange's own, a comment to others
        if (ln.empty() || ln[0] == '*') continue;
        if (inControl) {
            if (spiceStartsWith(spiceLower(ln), ".endc")) inControl = false;
            continue;
        }
        if (spiceStartsWith(spiceLower(ln), ".control")) {
            inControl = true;
            continue;
        }
        if (!titleDone) {
            titleDone = true;
            *title = ln;
            continue;
        }
        if (ln[0] == '+') {
            if (!logical.empty()) logical.back().text += " " + ln.substr(1);
            continue;   // a stray continuation goes away
        }
        logical.push_back({ static_cast<int>(i) + 1, ln });
    }
    spiceUseFunctions(logical);
    return logical;
}

std::string spiceHex(const std::string& s) {
    std::string out;
    for (const char c : s) out += "0123456789abcdef"[static_cast<unsigned char>(c) >> 4], out += "0123456789abcdef"[c & 15];
    return out;
}

std::string spiceUnhex(const std::string& s) {
    std::string out;
    const auto digit = [](char c) { return c >= 'a' ? c - 'a' + 10 : c - '0'; };
    for (size_t k = 0; k + 1 < s.size(); k += 2) out += static_cast<char>(digit(s[k]) * 16 + digit(s[k + 1]));
    return out;
}

std::vector<std::string> spiceTokens(const std::string& low) {
    std::vector<std::string> tokens;
    int depth = 0;
    std::string cur;
    for (char ch : low) {
        if ((ch == ' ' || ch == '\t') && depth == 0) {
            if (!cur.empty()) {
                tokens.push_back(cur);
                cur.clear();
            }
            continue;
        }
        if (ch == '(') ++depth;
        else if (ch == ')' && depth > 0) --depth;
        cur += ch;
    }
    if (!cur.empty()) tokens.push_back(cur);
    return tokens;
}

std::string spiceReadFile(const std::string& path, int line) {
    std::ifstream in(pathOf(path), std::ios::binary);
    if (!in) SpiceDeckBuilder::fail(line, "cannot read the file " + path);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

std::string spiceResolve(const std::string& name, const std::string& dir) {
    std::string n = spiceTrim(name);
    if (n.size() >= 2 && (n.front() == '"' || n.front() == '\'') && n.back() == n.front()) n = n.substr(1, n.size() - 2);
    const std::filesystem::path p = pathOf(n);
    if (p.is_absolute() || dir.empty()) return n;
    return textOf(pathOf(dir) / p);
}

std::string spiceDirOf(const std::string& path) {
    return textOf(pathOf(path).parent_path());
}

std::vector<SpiceLogical> spiceLibSection(const std::vector<SpiceLogical>& lines, const std::string& section, int line) {
    std::vector<SpiceLogical> out;
    bool in = false, found = false;
    for (const SpiceLogical& l : lines) {
        const std::vector<std::string> t = spiceTokens(spiceLower(l.text));
        if (t.empty()) continue;
        if (!in && t[0] == ".lib" && t.size() == 2 && t[1] == section) {
            in = found = true;
            continue;
        }
        if (in && t[0] == ".endl") {
            in = false;
            continue;
        }
        if (in) out.push_back(l);
    }
    if (!found) SpiceDeckBuilder::fail(line, ".lib: the file has no section " + section);
    return out;
}

std::string spiceFmt(double v) {   // the shortest text that reads back as exactly this number
    char buf[40];
    const auto r = std::to_chars(buf, buf + sizeof buf, v);
    return std::string(buf, r.ptr);
}

std::string spiceTightEquals(const std::string& s) {
    std::string out;
    for (size_t p = 0; p < s.size(); ++p) {
        if (s[p] == '=') {
            while (!out.empty() && (out.back() == ' ' || out.back() == '\t')) out.pop_back();
            out += '=';
            while (p + 1 < s.size() && (s[p + 1] == ' ' || s[p + 1] == '\t')) ++p;
        } else {
            out += s[p];
        }
    }
    return out;
}

std::string spiceJoin(const std::vector<std::string>& t, size_t from) {
    std::string s;
    for (size_t k = from; k < t.size(); ++k) s += (k == from ? "" : " ") + t[k];
    return s;
}

std::vector<std::string> spiceSplitPairs(const std::vector<std::string>& t) {
    std::vector<std::string> out;
    for (const std::string& w : t) {
        if (w.size() < 2 || w.front() != '(') {
            out.push_back(w);
            continue;
        }
        std::string cur;
        for (char ch : w.substr(1, w.size() - 2) + ",") {
            if (ch == ',' || ch == ' ') {
                if (!cur.empty()) out.push_back(cur);
                cur.clear();
            } else {
                cur += ch;
            }
        }
    }
    return out;
}

std::string spicePoly(const std::vector<std::string>& x, const std::vector<double>& coef) {
    if (x.size() == 1 && coef.size() == 1) return spiceFmt(coef[0]) + "*" + x[0];   // SPICE: one coefficient is the linear one
    std::string e = coef.empty() ? "0" : spiceFmt(coef[0]);
    // The monomials degree by degree, each a non-decreasing list of control indices in lexicographic order.
    std::vector<size_t> idx;
    size_t k = 1;
    for (size_t degree = 1; k < coef.size(); ++degree) {
        idx.assign(degree, 0);
        for (;;) {
            if (k >= coef.size()) break;
            std::string term = "(" + spiceFmt(coef[k++]) + ")";
            for (size_t i : idx) term += "*" + x[i];
            e += "+" + term;
            size_t p = degree;   // the next list: raise the last index that can rise, the ones after it follow it
            while (p > 0 && idx[p - 1] + 1 >= x.size()) --p;
            if (p == 0) break;
            const size_t v = idx[p - 1] + 1;
            for (size_t q = p - 1; q < degree; ++q) idx[q] = v;
        }
    }
    return e;
}

bool spiceWaveOf(bool pulse, const std::vector<double>& v, bool repeats, Wave& w) {
    if (pulse) {   // PULSE(v1 v2 td tr tf pw per): v1 until td, then v2 for the rest of the period
        if (v.size() != 7 || repeats) return false;
        const double td = v[2], tr = v[3], tf = v[4], pw = v[5], per = v[6];
        if (!(per > 0) || tr != tf || tr < 0 || tr > 1e-3 * per || td < 0 || td > per) return false;
        if (std::fabs(pw - (per - td - tr - tf)) > 1e-9 * per) return false;
        w = Wave{};
        w.type = Wave::Type::Square;
        w.offset = (v[0] + v[1]) / 2;
        w.amplitude = (v[0] - v[1]) / 2;
        w.freq = 1 / per;
        w.duty = td / per;
        return true;
    }
    // PWL(t1 v1 ...) R=0, a triangle: from 0 to its period, its corners, values between two levels
    if (!repeats || v.size() < 6 || v.size() > 8 || v.size() % 2 != 0 || v[0] != 0) return false;
    double hi = v[1], lo = v[1];
    for (size_t k = 1; k < v.size(); k += 2) {
        hi = std::max(hi, v[k]);
        lo = std::min(lo, v[k]);
    }
    const double per = v[v.size() - 2];
    if (!(per > 0) || !(hi > lo)) return false;
    w = Wave{};
    w.type = Wave::Type::Triangle;
    w.offset = (hi + lo) / 2;
    w.amplitude = (hi - lo) / 2;
    w.freq = 1 / per;
    const double x = std::clamp((v[1] - w.offset) / w.amplitude, -1.0, 1.0);
    const bool rising = v[3] > v[1];
    double p0 = rising ? (x >= 0 ? x / 4 : 1 + x / 4) : (2 - x) / 4;
    p0 -= std::floor(p0);
    w.phaseDeg = p0 * 360;
    for (size_t k = 0; k < v.size(); k += 2)   // it must be that triangle at every point
        if (std::fabs(w.at(v[k]) - v[k + 1]) > 1e-9 * (hi - lo)) return false;
    return true;
}

}  // namespace ohm
