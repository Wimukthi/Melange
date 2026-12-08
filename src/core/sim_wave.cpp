// src/core/sim_wave.cpp - source waveforms, parseValue and formatValue.
#include "sim_wave.h"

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
        case Wave::Type::Sine:
            return w.offset + w.amplitude * std::sin(k2Pi * w.freq * t + w.phaseDeg * kDegToRad);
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

bool isDigit(char c) { return c >= '0' && c <= '9'; }

/// True when `c` may stand in front of a decimal point: a digit or a point.
bool isNumberChar(char c) { return isDigit(c) || c == '.'; }

/// The text without leading and trailing blanks and tabs.
std::string trimBlanks(const std::string& text) {
    size_t b = 0, e = text.size();
    while (b < e && (text[b] == ' ' || text[b] == '\t')) ++b;
    while (e > b && (text[e - 1] == ' ' || text[e - 1] == '\t')) --e;
    return text.substr(b, e - b);
}

/// The number in `word`, or false when the whole of it is not a plain number.  strtod alone decides what is
/// a number, which is what rejects "1..2", "1.2.3", "1e", "inf" and "nan".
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

/// A plain number with an exponent and no unit: "1e-3", "1.5e3", "-2E+6".  An exponent without digits
/// ("1e") is not one and falls through to the unit path, where "e" is not a unit either.
bool readExponentForm(const std::string& text, double& out) {
    size_t pos = 0;
    const size_t n = text.size();
    if (pos < n && (text[pos] == '-' || text[pos] == '+')) ++pos;
    while (pos < n && isDigit(text[pos])) ++pos;
    if (pos >= n || (text[pos] != 'e' && text[pos] != 'E')) return false;
    return readNumber(text, out);
}

/// The SI multiplier of a prefix, or 0 when `word` (lower case) is not one.  "mfd" and "mf" are the
/// old-style microfarad abbreviations.
double prefixScale(const std::string& word) {
    if (word == "m") return 1e-3;
    if (word == "meg") return 1e6;
    if (word == "k") return 1e3;
    if (word == "g") return 1e9;
    if (word == "t") return 1e12;
    if (word == "u" || word == "\xC2\xB5") return 1e-6;   // u and the UTF-8 micro sign
    if (word == "mfd" || word == "mf") return 1e-6;
    if (word == "n") return 1e-9;
    if (word == "p") return 1e-12;
    if (word == "f") return 1e-15;
    return 0;
}

/// True when `word` is a unit name without a factor of its own, and so closes a unit token.
bool isUnitWord(const std::string& word) {
    static const char* const units[] = {"", "r", "ohm", "ohms", "f", "farad", "farads", "h", "henry",
                                        "henrys", "v", "volt", "volts", "a", "amp", "amps", "hz", "hertz",
                                        "s", "sec", "secs", "w", "watt", "watts"};
    for (const char* u : units)
        if (word == u) return true;
    return false;
}

/// Splits a unit word into a prefix and a unit name and returns mant * prefix: "k" -> 1e3, "meg" -> 1e6,
/// "u" -> 1e-6, "f" -> 1 (a unit without a factor), "r" -> 1.  The longest prefix wins, so "meg" is not
/// read as "m" plus the unit "eg".  False when the word is not a prefix followed by a unit name.
bool readScale(const std::string& word, double& scale) {
    static const int lengths[] = {3, 2, 1, 0};
    for (const int len : lengths) {
        if (len > 0 && word.size() < static_cast<size_t>(len)) continue;
        const double s = prefixScale(word.substr(0, static_cast<size_t>(len)));
        if (s == 0) continue;
        if (isUnitWord(word.substr(static_cast<size_t>(len)))) {
            scale = s;
            return true;
        }
    }
    return false;
}

}  // namespace

bool parseValue(const std::string& text, double& out) {
    const std::string word = trimBlanks(text);
    if (readExponentForm(word, out)) return true;                     // "1e3" and friends: no unit
    // Split the word into a number part and a unit part.  A sign belongs to the number part.
    size_t split = 0;
    while (split < word.size() && isNumberChar(word[split])) ++split;
    const std::string number = word.substr(0, split);
    const std::string unit = word.substr(split);
    double scale = 1;
    if (!unit.empty() && !readScale(unit, scale)) return false;
    // "4k7" and "4R7": the digit behind the prefix is the last significant one, so it joins the mantissa.
    if (split < word.size() && isDigit(word[split])) {
        std::string digits;
        size_t p = split;
        while (p < word.size() && isDigit(word[p])) digits += word[p++];
        // Only a digit may follow: "1k2k" has a second unit and is not a value.
        if (p != word.size()) return false;
        if (!readNumber(number + "." + digits, out)) return false;
        out *= scale;
        return true;
    }
    if (split != word.size()) return false;                           // junk after the unit ("5 apples")
    if (!readNumber(number, out)) return false;
    out *= scale;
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

bool parseValue(const std::string& text, double& out) { return sim::detail::parseValue(text, out); }

std::string formatValue(double v, const std::string& unit) { return sim::detail::formatValue(v, unit); }

}  // namespace ohm
