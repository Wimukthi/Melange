// src/core/sim_wave.cpp - source waveforms, parseValue and formatValue.
#include "sim_wave.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cerrno>

namespace ohm::sim::detail {

namespace {

constexpr double k2Pi = 6.283185307179586476925286766559;
constexpr double kDegToRad = 0.017453292519943295;

/// Fraction of the current period passed at t, in [0, 1).  Negative times behave the same.
double periodPhase(const Wave& w, double t) {
    if (!(w.freq > 0)) return 0;
    const double x = t * w.freq;
    return x - std::floor(x);
}

}  // namespace

double waveAt(const Wave& w, double t) {
    switch (w.type) {
        case Wave::Type::DC:
            return w.offset;
        case Wave::Type::Sine: {
            if (t < w.td) return w.offset + w.amplitude * std::sin(w.phaseDeg * kDegToRad);
            const double u = t - w.td, damp = w.theta != 0 ? std::exp(-u * w.theta) : 1.0;
            return w.offset + w.amplitude * damp * std::sin(k2Pi * w.freq * u + w.phaseDeg * kDegToRad);
        }
        case Wave::Type::Pulse: {
            if (t < w.td) return w.v1;
            double u = t - w.td;
            if (w.per > 0 && u >= w.per) u -= std::floor(u / w.per) * w.per;
            if (u < w.tr) return w.v1 + (w.v2 - w.v1) * u / w.tr;
            if (u < w.tr + w.pw) return w.v2;
            if (u < w.tr + w.pw + w.tf) return w.v2 + (w.v1 - w.v2) * (u - w.tr - w.pw) / w.tf;
            return w.v1;
        }
        case Wave::Type::Pwl: {
            if (w.points.empty()) return 0.0;
            double u = t - w.td;
            const double last = w.points.back().first;
            if (w.repeat && last > 0 && u > last) u -= std::floor(u / last) * last;
            if (u <= w.points.front().first) return w.points.front().second;
            if (u >= last) return w.points.back().second;
            const auto it = std::upper_bound(w.points.begin(), w.points.end(), u, [](double v, const std::pair<double, double>& p) { return v < p.first; });
            const auto& b = *it;
            const auto& a = *(it - 1);
            return b.first > a.first ? a.second + (b.second - a.second) * (u - a.first) / (b.first - a.first) : b.second;
        }
        case Wave::Type::Square:
            // offset + amplitude for the first `duty` of each period, offset - amplitude for the rest.
            return periodPhase(w, t) < w.duty ? w.offset + w.amplitude : w.offset - w.amplitude;
        case Wave::Type::Triangle: {
            // Starts at offset, rises first, peak +-amplitude.
            double p = periodPhase(w, t) + w.phaseDeg / 360.0;
            p -= std::floor(p);
            const double tri = p < 0.25 ? 4 * p : (p < 0.75 ? 2 - 4 * p : 4 * p - 4);
            return w.offset + w.amplitude * tri;
        }
    }
    return w.offset;  // unreachable; silences a /W4 warning about a missing return
}

namespace {

// ---------------------------------------------------------------- the value text

char lowerAscii(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c + 32) : c; }

std::string lowerAscii(const std::string& s) {
    std::string r = s;
    for (char& c : r) c = lowerAscii(c);
    return r;
}

bool isDigit(char c) { return c >= '0' && c <= '9'; }

/// The text without leading and trailing blanks and tabs.
std::string trimBlanks(const std::string& text) {
    size_t b = 0, e = text.size();
    while (b < e && (text[b] == ' ' || text[b] == '\t')) ++b;
    while (e > b && (text[e - 1] == ' ' || text[e - 1] == '\t')) --e;
    return text.substr(b, e - b);
}

/// The number in `word`, or false when the whole of it is not a plain number: strtod alone decides what
/// is a number, and an exponent that overflows the double range is no number either.
bool readNumber(const std::string& word, double& out) {
    if (word.empty()) return false;
    const char* begin = word.c_str();
    char* stop = nullptr;
    errno = 0;
    const double v = std::strtod(begin, &stop);
    if (static_cast<size_t>(stop - begin) != word.size() || errno == ERANGE) return false;
    out = v;
    return true;
}

/// The SI multiplier of a prefix.  Lower case except "M", which is mega while a lower-case "m" is milli.
/// An upper-case "F" is the unit farad and so is not a prefix; a lower-case "f" is femto.
/// 0 when `w` is not a prefix.
double prefixScale(const std::string& w) {
    if (w == "M") return 1e6;
    if (w == "F") return 0;  // farad is a unit, not a prefix; only a lower-case "f" is femto
    const std::string l = lowerAscii(w);
    if (l == "m") return 1e-3;
    if (l == "meg") return 1e6;
    if (l == "k") return 1e3;
    if (l == "g") return 1e9;
    if (l == "t") return 1e12;
    if (l == "u" || l == "\xC2\xB5") return 1e-6;  // u and the UTF-8 micro sign
    if (l == "n") return 1e-9;
    if (l == "p") return 1e-12;
    if (l == "f") return 1e-15;
    if (l == "r") return 1;
    return 0;
}

/// True when `word` (lower case) is a unit name without a factor of its own.
bool isUnitWord(const std::string& word) {
    static const char* const units[] = {"", "r", "ohm", "ohms", "f", "farad", "farads", "h", "henry",
                                        "henrys", "v", "volt", "volts", "a", "amp", "amps", "hz", "hertz",
                                        "s", "sec", "secs", "w", "watt", "watts"};
    for (const char* u : units)
        if (word == u) return true;
    return false;
}

}  // namespace

bool parseValue(const std::string& text, double& out) {
    // The grammar is: number, prefix, optional digits, optional unit.  "2k2 Ohm" is 2200 and "4n7F" is
    // 4.7e-9: the digits behind the prefix join the mantissa after a point, and a unit may follow.
    const std::string word = trimBlanks(text);
    if (word.empty()) return false;

    // The number: an optional sign, digits with at most one point, and an optional exponent.
    size_t pos = 0;
    const size_t start = pos;
    if (word[pos] == '-' || word[pos] == '+') ++pos;
    while (pos < word.size() && isDigit(word[pos])) ++pos;
    if (pos < word.size() && word[pos] == '.') {
        ++pos;
        while (pos < word.size() && isDigit(word[pos])) ++pos;
    }
    if (pos < word.size() && (word[pos] == 'e' || word[pos] == 'E')) {
        size_t q = pos + 1;
        if (q < word.size() && (word[q] == '-' || word[q] == '+')) ++q;
        if (q < word.size() && isDigit(word[q])) {
            while (q < word.size() && isDigit(word[q])) ++q;
            pos = q;
        }
    }
    std::string mantissa = word.substr(start, pos - start);

    // Blanks between the number and the unit are allowed: "0.1 uF".
    while (pos < word.size() && (word[pos] == ' ' || word[pos] == '\t')) ++pos;
    const std::string rest = word.substr(pos);

    double scale = 1;
    if (!rest.empty()) {
        bool matched = false;
        for (int len = static_cast<int>(rest.size()); len >= 1 && !matched; --len) {
            const double s = prefixScale(rest.substr(0, static_cast<size_t>(len)));
            if (s == 0) continue;
            size_t q = static_cast<size_t>(len);
            while (q < rest.size() && isDigit(rest[q])) ++q;
            const std::string tail = trimBlanks(rest.substr(q));
            if (!tail.empty() && !isUnitWord(lowerAscii(tail))) continue;
            if (q > static_cast<size_t>(len) && mantissa.find('.') != std::string::npos)
                continue;  // "4.7k7": two points are not a number
            matched = true;
            if (q > static_cast<size_t>(len))
                mantissa += "." + rest.substr(static_cast<size_t>(len), q - static_cast<size_t>(len));
            scale = s;
        }
        if (!matched && !isUnitWord(lowerAscii(rest))) return false;
    }
    if (mantissa.empty()) return false;
    double v = 0;
    if (!readNumber(mantissa, v)) return false;
    out = v * scale;
    return true;
}

std::string formatValue(double v, const std::string& unit) {
    if (v == 0) return "0" + unit;
    if (!std::isfinite(v)) return (v < 0 ? "-inf" : "inf") + unit;
    // Prefixes from femto (index 0) upwards; the scale of index i is 10^(3*i - 15).
    static const char* const prefixes[] = {"f", "p", "n", "u", "m", "", "k", "M", "G", "T"};
    constexpr int kLast = 9;
    const double a = std::fabs(v);
    int i = static_cast<int>(std::floor((std::log10(a) + 15.0) / 3.0));  // the prefix that keeps 1 <= |v|/scale < 1000
    if (i < 0) i = 0;
    if (i > kLast) i = kLast;
    for (;;) {
        const double scale = std::pow(10.0, 3.0 * i - 15.0);
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.4g", v / scale);              // at most 4 significant digits
        double rounded = 0;
        if (!readNumber(buf, rounded)) return std::string(buf) + prefixes[i] + unit;
        if (std::fabs(rounded) < 1000 || i == kLast) return std::string(buf) + prefixes[i] + unit;
        ++i;                                                             // "999.99" -> "1000": one step too small
    }
}

}  // namespace ohm::sim::detail

namespace ohm {

// The three public entry points are defined once, here, and forward to the implementations in ohm::sim::detail.
double Wave::at(double t) const { return sim::detail::waveAt(*this, t); }

std::vector<std::pair<double, double>> parsePwl(const std::string& text) {
    std::vector<double> v;
    std::string word;
    auto flush = [&] {
        if (word.empty()) return;
        double x = 0;
        if (!sim::detail::parseValue(word, x)) throw CircuitError("PWL: " + word + " is not a number");
        v.push_back(x);
        word.clear();
    };
    for (char ch : text) {
        if (ch == ' ' || ch == '\t' || ch == ',' || ch == '\n' || ch == '\r' || ch == '(' || ch == ')') flush();
        else word += ch;
    }
    flush();
    if (v.size() < 2 || v.size() % 2 != 0) throw CircuitError("PWL needs time value pairs");
    std::vector<std::pair<double, double>> out;
    for (size_t k = 0; k < v.size(); k += 2) {
        if (v[k] < 0) throw CircuitError("PWL: a time is negative");
        if (!out.empty() && v[k] < out.back().first) throw CircuitError("PWL: a time comes before the one before it");
        out.emplace_back(v[k], v[k + 1]);
    }
    return out;
}

std::string formatPwl(const std::vector<std::pair<double, double>>& points) {
    std::string out;
    char buf[40];
    for (const auto& [t, v] : points)
        for (double x : { t, v }) {
            if (!out.empty()) out += ' ';
            out.append(buf, std::to_chars(buf, buf + sizeof buf, x).ptr);
        }
    return out;
}

bool parseValue(const std::string& text, double& out) { return sim::detail::parseValue(text, out); }

std::string formatValue(double v, const std::string& unit) { return sim::detail::formatValue(v, unit); }

std::string spaced(const std::string& v) {
    const size_t k = v.find_first_not_of("0123456789.-+");
    if (k == std::string::npos || k == 0) return v;
    return v.substr(0, k) + " " + (v[k] == 'u' ? "\xC2\xB5" + v.substr(k + 1) : v.substr(k));
}

}  // namespace ohm
