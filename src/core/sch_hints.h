// src/core/sch_hints.h - the drawing assistant's knowledge: small circuits it recognises in a drawing, and what it says
// about them.  None of it is compiled in: lib/Hints.txt holds the rules (its head explains the language), Documents\
// Melange\Hints the person's own.  sch_hints_read.cpp reads the text, sch_hints_find.cpp finds the circuits in a drawing,
// sch_hints_math.cpp works out the values.  No AI is involved.
#pragma once
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "library.h"
#include "schematic.h"

namespace ohm {

/// A word for parts: "LED" is a D whose library note has the word LED.  Several lines of one name: any of them.
struct HintKind {
    std::string name;
    std::string type;                           ///< the part type
    std::string note, model;                    ///< a word of the library's note; the model's or chip's name, * for anything
    std::string where;                          ///< a condition on its values, "wave == 0"
    std::vector<int> pins;                      ///< which of the type's pins the rule's nets are, in order; empty: the first ones
    bool either = false;                        ///< its two pins may be the other way round
};

/// "R r(in out)": a part of that kind whose pins are on these nets.  "0" is ground, "_" any net.
struct HintNeed {
    std::string kind, var;
    std::vector<std::string> nets;
};

struct HintFix {
    std::string title;                          ///< "Add {value|Ohm} in series"
    std::vector<std::string> lines;             ///< a repair's lines (ai_fix_lines.h), or a pull's steps (hint_pull.h)
};

enum class HintLevel { Mistake, Advice, Unfinished };

/// One rule.  Its texts hold {expression|unit}, {r} (a part's name) and {net a} (a pin of that net, for a repair).
struct HintRule {
    std::string key, name;
    std::vector<std::vector<HintNeed>> find;    ///< any of these
    std::vector<HintNeed> without;              ///< none of these parts is there
    std::vector<std::string> when;              ///< all of these hold
    std::vector<std::pair<std::string, std::string>> let;
    std::string mark, on;                       ///< the text of a mark, and the part it is on (the first one by default)
    HintLevel level = HintLevel::Advice;
    std::string why, formula;
    std::string measure;                        ///< "i(d) current through {d}": what a trial compares
    std::vector<HintFix> fixes;
    std::vector<std::pair<std::string, std::string>> about, typing;   ///< by part: what it does here; what the value being typed does
    std::string pull;                           ///< the net a wire was pulled from: then the fixes are what can come next
    bool own = false;                           ///< the person's
};

struct HintBook {
    std::vector<HintKind> kinds;
    std::vector<HintRule> rules;
    std::vector<std::string> warnings;          ///< what could not be read, a sentence with its line each
    const HintRule* rule(const std::string& key) const;
};
/// Adds a file's rules; one of the same key takes the place of the one there.  Never throws.
void readHints(HintBook& book, const std::string& text, const std::string& file, bool own = false);

struct HintMeasure {
    bool current = true;                        ///< through the part, else the voltage at its pin
    std::string part;                           ///< with its sheet's prefix
    int pin = 0;
    std::string label;
    bool there() const { return !part.empty(); }
};

/// A rule that fits these parts, its texts filled in.
struct HintFound {
    const HintRule* rule = nullptr;
    std::vector<std::pair<std::string, std::string>> parts;   ///< the rule's name -> the part's id
    std::string on;                             ///< the marked part
    std::string mark, why, formula;
    std::vector<HintFix> fixes;                 ///< those that can be worked out
    HintMeasure measure;
    std::vector<std::pair<std::string, std::string>> about, typing;   ///< part id -> text
    std::string id() const;                     ///< the same for the same rule and parts
    const std::string* aboutPart(const std::string& id) const;
    const std::string* typingPart(const std::string& id) const;
};

struct HintPin { std::string part; int pin = 0; };   ///< a pin of the sheet shown

/// Everything the rules find on the sheet with this prefix ("" the main drawing), in the book's order.  With `pull`: only
/// what can come next at that pin's net.  Never throws; a drawing that cannot be read gives nothing.
std::vector<HintFound> findHints(const HintBook& book, const Library& library, const Schematic& whole, const std::string& prefix = {},
                                 const HintPin* pull = nullptr);

// sch_hints_math.cpp
/// The value of a name in an expression; NaN when there is none.
using HintLookup = std::function<double(const std::string&)>;
/// An expression of sim_expr.h's language whose names are the lookup's, also "r.value" and "pins(a)" (asked for as
/// "pins.a"), with e12(x), e12up(x), e12down(x) and e24(x): the next value one can buy.  NaN when it has no value.
double hintValue(const std::string& expression, const HintLookup& values);
/// "" or why the text is no expression.
std::string hintExpressionError(const std::string& expression);
/// A text with its braces filled in; `names` gives {r} and {net a} their words, "" for none.  Nothing when one has no value.
/// Units: |Ohm |A |V |Hz ... "4.7 kOhm" with its sign; |% percent; |x a plain number; |= as typed into a box, "4.7k".
std::optional<std::string> hintText(const std::string& text, const HintLookup& values, const std::function<std::string(const std::string&)>& names);
double e12Value(double v, int way = 0, bool fine = false);   ///< the nearest, or the next above (1) or below (-1); fine: the nearest of E24

}  // namespace ohm
