// src/core/kind.h - the kinds of components (kinds/*.txt beside the program and the person's own): what a datasheet says
// about such a part, the model those values make, and a small circuit per value that shows whether the model does it.
//
//   [Kind]            name= about= order= note= (the part's description; {gbw} is the value as given) missing= (not modelled)
//                     must=VALUE > VALUE; SENTENCE (or >=, or > VALUE + VALUE; as many as needed)
//   [Value gbw]       ask= unit= typical= range=LOW..HIGH look= choices=LABEL:NUMBER:WORD, ...
//                     text=names (pins), program or table (rows of inputs and outputs): words instead of a number, lines= high
//   [Example NAME]    KEY=VALUE of the values it fills in; \ between the lines of a text
//   [Model]           the SPICE text of a part called NAME.  Every value is a parameter, in V, A, Hz, s, F, ohm;
//                     [chan] is the WORD of a choice, [in] a text.  Of names also
//                     [in#] how many, [in,] as typed with commas, [in@L] their places L0,L1..; a line that begins with [each in]
//                     is there once for each, [*] its name
//   [Check gbw]       how= within=5% 0.1 (percent, and/or in the value's unit) take=SIGNAL (without it: .meas ... result)
//                     then the lines of a test circuit that has the part in it, as X1 ... NAME
#pragma once
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "analysis.h"
#include "component.h"

namespace ohm {

struct KindChoice {
    std::string label, word;
    double number = 0;
};
struct KindValue {
    std::string key, ask, unit, look;
    std::string typical;                    ///< as one would type it; used for a value that is not given
    double low = 0, high = 0;               ///< in its unit; both 0: anything
    std::string text;                       ///< "names", "program" or "table" when it is words; "" a number
    int lines = 1;                          ///< how high its box is
    std::vector<KindChoice> choices;        ///< not empty: one of these instead of a number
};
struct KindCheck {
    std::string key, how, take, deck;
    double percent = 5, within = 0;         ///< it passes when either is met; within: in the value's unit
};
/// What must hold between some of the values: one above others (or equal), and what to say when it does not.
struct KindRule {
    std::string more, says;
    std::vector<std::string> less;          ///< their sum
    bool equal = false;
};
struct KindExample {
    std::string name;
    std::map<std::string, std::string> values;
};
struct ComponentKind {
    std::string name, about, note, missing, model;
    int order = 100;
    std::vector<KindValue> values;
    std::vector<KindRule> rules;
    std::vector<KindExample> examples;
    std::vector<KindCheck> checks;          ///< at most one per value
    const KindValue* value(const std::string& key) const;
    const KindCheck* check(const std::string& key) const;
};

/// A kind file; `error` says what is wrong with it, "" when it can be used.
ComponentKind readKind(const std::string& text, std::string& error);
/// Every .txt file of these folders, by order and name; one of the same name in a later folder replaces the one before.
std::vector<ComponentKind> readKindFolders(const std::vector<std::string>& folders, std::vector<std::string>& warnings);
const std::vector<ComponentKind>& componentKinds();
void setComponentKinds(std::vector<ComponentKind> kinds);
const ComponentKind* findKind(const std::string& name);

/// What "MHz" is in SI units, 1e6; 1 for one that is not known.
double unitFactor(const std::string& unit);
/// A value as people type it, in the unit: "3", "3M", "3 MHz", "500k" of a value in MHz.  "" or what is wrong; `v` in its unit.
std::string readKindValue(const KindValue& q, const std::string& text, double& v);
/// The same for a value that is words: `out` gets them tidy.
std::string readKindWords(const KindValue& q, const std::string& text, std::string& out);
/// Several lines as one, "a \ b", and back.
std::string oneLine(const std::string& text);
std::string manyLines(const std::string& text);
/// The value as it is kept: "0.5" for "500 kHz" of a value in MHz.
std::string keptNumber(double v);
/// Short, as it is shown and kept: 0.62, 1300
std::string kindNumber(double v);

/// The SPICE text of a draft that has a kind, made from its values: the values and their pages as comments, then the model.
std::string kindText(const ComponentKind& k, const ComponentDraft& d);
/// "" when the values fit together, else a sentence.
std::string kindWrong(const ComponentKind& k, const std::map<std::string, GivenValue>& given);
/// The part's description of these values.
std::string kindNote(const ComponentKind& k, const ComponentDraft& d);
/// The kind and the values that kindText wrote into a text; false when there are none, or it is a kind nobody has.
bool readKindText(const std::string& text, std::string& kind, std::map<std::string, GivenValue>& given);

struct KindResult {
    std::string key;
    bool ok = false;
    double value = 0, wanted = 0;           ///< in the value's unit
    std::string error;                      ///< why it could not be measured
    std::string detail;                     ///< a function table: what the model does, a row a line; or the first row that differs
};
/// Measures one value of the part whose model is `text` and name is `name`.  Throws only Cancelled.
KindResult runKindCheck(const ComponentKind& k, const KindCheck& c, const std::string& text, const std::string& name, const std::map<std::string, GivenValue>& given,
                        const RunControl& control = {});

/// sch_kind_logic.cpp: the texts of a kind put into a template; what is wrong with them; its function table run on the
/// model, take= table, delay or drop.  `p`: every number, in SI units.
std::string kindTextOf(const KindValue& q, const std::map<std::string, GivenValue>& given);
std::string withTexts(const ComponentKind& k, std::string text, const std::map<std::string, GivenValue>& given);
std::string textsWrong(const ComponentKind& k, const std::map<std::string, GivenValue>& given);
KindResult runTableCheck(const ComponentKind& k, const KindCheck& c, const std::string& text, const std::string& name, const std::map<std::string, GivenValue>& given,
                         const std::map<std::string, double>& p, const RunControl& control);

}  // namespace ohm
