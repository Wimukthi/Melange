// src/core/sch_kicad_names.h - the "Import names.txt" of the library: other names of parts and pins, the pins of symbols
// that only number them, and how part numbers say ratings.  Internal, see lib/Import names.txt for the format.
#pragma once
#include <string>
#include <vector>
#include "library.h"

namespace ohm::kicad {

struct Rating {
    double amps = 0, volts = 0;         ///< 0: not said
    std::string kind;                   ///< schottky fast switching rectifier zener tvs bridge; "" not said
};

class Names {
public:
    explicit Names(const std::vector<std::string>& lines);

    const std::string* sameAs(const std::string& part) const;                                   ///< Melange's name of a part that is the same; null
    const std::vector<std::string>* order(const std::string& part, const char* word) const;     ///< the right side of the "order", "diodes" or "relay" line of a part
    const std::string* described(const std::string& text, size_t pins) const;                   ///< Melange's part for a description in capitals ("describe" lines); null
    /// How well a symbol's pin name fits Melange's: 0 the same, 1 the best other name ...; -1 not at all.
    int rank(const std::string& part, const std::string& pin, const std::string& theirs) const;
    Rating rating(const std::string& part) const;
    double valueOf(const char* word, const std::string& part) const;                            ///< "reference": the feedback volts of an adjustable converter; "frequency": its Hz; 0
    double output(const std::string& part) const;                                               ///< a regulator's volts by its number; 0

private:
    struct Line {
        std::string word;
        std::vector<std::string> left, right;
    };
    struct Rule {
        std::string kind, amps, volts, start;
    };
    std::vector<Line> lines_;
    std::vector<Rule> ratings_, outputs_;
};

/// "40V 2A Schottky ...": the first volts and amps of a description and its kind.
Rating ratingIn(const std::string& description);
double cost(const Rating& want, const Rating& have);          ///< how far a part's ratings are from those wanted, too low far worse than too high; 1e9: no match
bool like(const std::string& pattern, const std::string& name);   ///< * ? and # for a digit, whatever the case

}  // namespace ohm::kicad
