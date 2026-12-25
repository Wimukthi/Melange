// src/core/sim_led.cpp - led.h: reading LED light.txt, and finding an LED's colour and current from its library note.
#include "led.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>

#include "circuit.h"
#include "library.h"

namespace ohm {

namespace {

/// Lower case, everything but letters, digits and points a space, one space between words, one at each end.
std::string wordsOf(const std::string& text) {
    std::string out = " ";
    for (const char ch : text) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (std::isalnum(c) || c == '.' || c >= 0x80) out += static_cast<char>(std::tolower(c));
        else if (out.back() != ' ') out += ' ';
    }
    if (out.back() != ' ') out += ' ';
    return out;
}

std::string trimmed(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

/// "20 mA", "0.35 A" -> amperes; 0 when it is not a current.
double amperes(const std::string& number, const std::string& unit) {
    const double scale = unit == "a" ? 1 : unit == "ma" ? 1e-3 : unit == "ua" || unit == "\xC2\xB5" "a" ? 1e-6 : 0;
    char* end = nullptr;
    const double v = std::strtod(number.c_str(), &end);
    return end != number.c_str() && *end == 0 && std::isfinite(v) && v > 0 ? v * scale : 0;
}

/// The current of "... at 350 mA" in a note; 0 without one.
double currentIn(const std::string& words) {
    std::istringstream in(words);
    std::vector<std::string> w;
    for (std::string t; in >> t;) w.push_back(t);
    for (size_t i = 0; i + 2 < w.size(); ++i)
        if (w[i] == "at")
            if (const double a = amperes(w[i + 1], w[i + 2]); a > 0) return a;
    return 0;
}

}  // namespace

LedColours readLedColours(const std::string& text, std::vector<std::string>& warnings) {
    LedColours out;
    std::istringstream in(text);
    std::string raw;
    for (int n = 1; std::getline(in, raw); ++n) {
        const std::string t = trimmed(raw);
        if (t.empty() || t[0] == '*') continue;
        const std::string where = "line " + std::to_string(n) + ": ";
        const size_t eq = t.find('=');
        const std::string key = eq == std::string::npos ? std::string() : trimmed(wordsOf(t.substr(0, eq)));
        if (key.empty()) {
            warnings.push_back(where + "expected words = colour, for example red = FF3426");
            continue;
        }
        std::istringstream value(t.substr(eq + 1));
        std::string first, second, more;
        value >> first >> second >> more;
        if (key == "usual current") {
            const std::string unit = trimmed(wordsOf(second));
            const double a = more.empty() ? amperes(first, unit) : 0;
            if (a > 0) out.usual = a;
            else warnings.push_back(where + "expected a current, for example 20 mA");
            continue;
        }
        const bool hex = first.size() == 6 && std::all_of(first.begin(), first.end(), [](unsigned char c) { return std::isxdigit(c) != 0; });
        if (!hex || !more.empty() || (!second.empty() && second != "unseen")) {
            warnings.push_back(where + "expected a colour as RRGGBB, and after it nothing or unseen");
            continue;
        }
        out.lines.push_back({ key, static_cast<uint32_t>(std::stoul(first, nullptr, 16)), second == "unseen" });
    }
    return out;
}

double ledLooks(double light) { return light > 0 ? std::min(1.0, std::pow(light, 0.45)) : 0; }

LedLight ledLight(const std::string& model, const std::string& note, const LedColours& colours) {
    LedLight out;
    const std::string words = wordsOf(note + " " + model);
    if (words.find(" led ") == std::string::npos && words.find(" leds ") == std::string::npos) return out;
    for (const LedColour& c : colours.lines) {
        if (c.words != "any" && words.find(" " + c.words + " ") == std::string::npos) continue;
        out.led = true;
        out.rgb = c.rgb;
        out.unseen = c.unseen;
        break;
    }
    const double named = currentIn(words);
    out.full = named > 0 ? named : colours.usual > 0 ? colours.usual : out.full;
    return out;
}

LedLight ledLight(const Component& c, const Library& lib) {
    return c.type == "D" && !c.model.empty() ? ledLight(c.model, lib.note(c.model), lib.leds) : LedLight{};
}

}  // namespace ohm
