// src/core/led.h - which diodes are LEDs, their colour and the current of their full light.  The colours are the lines
// of lib/LED light.txt, read with the libraries, never compiled in; how bright one is follows from its average current.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace ohm {

struct Component;
struct Library;

/// One line of LED light.txt: the words that must be in an LED's note or name ("any": all), and their colour.
struct LedColour {
    std::string words;                      ///< lower case, words apart by one space
    uint32_t rgb = 0;
    bool unseen = false;                    ///< infrared
};
struct LedColours {
    std::vector<LedColour> lines;           ///< in the order they are looked at
    double usual = 0;                       ///< the current of the full light when the note names none, A (0: the file has none)
};

/// The lines of the file.  Never throws: one that cannot be read is a warning naming its line.
LedColours readLedColours(const std::string& text, std::vector<std::string>& warnings);

/// How an LED shines.
struct LedLight {
    bool led = false;                       ///< false: an ordinary diode, and the rest means nothing
    uint32_t rgb = 0;
    bool unseen = false;
    double full = 0.02;                     ///< the average current of its full light, A

    /// Its light at this average current as a part of its full light: in proportion to the current, as real LEDs
    /// are within some percent up to their rated current; none backwards.
    double at(double amps) const { return amps > 0 ? amps / full : 0; }
};
/// How bright that looks, 0 to 1: the eye tells dim lights apart far better than bright ones (a power law, exponent 0.45).
double ledLooks(double light);

LedLight ledLight(const std::string& model, const std::string& note, const LedColours& colours);
/// The same for a part of a drawing: a D with a model.
LedLight ledLight(const Component& c, const Library& lib);

}  // namespace ohm
