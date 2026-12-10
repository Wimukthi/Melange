// src/core/sch_analysis.h - the analyses a schematic keeps: their settings by name (for the file and the properties
// panel), defaults taken from the circuit, and running one on the schematic.  No Windows headers.  Own header.
#pragma once
#include <string>
#include <vector>
#include "analysis.h"
#include "schematic.h"

namespace ohm {

/// One setting of an analysis.  Number: a value ("10m", "1k"); Count: a whole number >= 1; Text: a part, probe or
/// node name; Choice: one of `choices`, kept as its index.
struct AnalysisParam {
    enum class Kind { Number, Count, Text, Choice };
    std::string key, label, unit;
    Kind kind = Kind::Number;
    std::vector<std::string> choices;
};

/// "op" "tran" "ac" "dc" "noise" "tf" "sens": the word of the file.
const char* analysisKeyword(Analysis::Type t);
/// "Operating point", "Transient", "AC sweep", "DC sweep", "Noise", "Transfer function", "Sensitivity".
const char* analysisName(Analysis::Type t);
/// A short line for a list: "Transient to 10 ms", "AC sweep 10 Hz to 1 MHz from V1".
std::string analysisSummary(const Analysis& a);

/// The settings that matter for this analysis's type, in the order the panel shows them.  A sensitivity's source and
/// sweep only when it is an AC one.
std::vector<AnalysisParam> analysisParams(const Analysis& a);
/// A setting as text: a number in its shortest exact form ("0.01"), a name as it is, a choice as its index ("1").
std::string analysisText(const Analysis& a, const std::string& key);
/// Sets one setting from text: numbers as parseValue reads them ("10m"), a choice by index or name (any case).
/// Throws CircuitError for an unknown key or text that does not read; the rules of checkAnalysis are not applied.
void setAnalysisText(Analysis& a, const std::string& key, const std::string& text);
/// The rules run() applies to the numbers, without a circuit: the transient's steps, the sweep.  Throws CircuitError.
void checkAnalysis(const Analysis& a);

/// "tran tstop=0.01 tstep=1e-05 ..." (the file's line after "analysis "): the keyword and every setting of
/// analysisParams, names escaped (\\ \s \n \r \t).  parseAnalysis reads it back exactly; it throws CircuitError.
std::string formatAnalysis(const Analysis& a);
Analysis parseAnalysis(const std::string& text);

/// A new analysis of this type with settings that suit the circuit: a transient of ten scope divisions in 1000
/// output steps; AC and noise 10 Hz to 1 MHz, 20 points a decade, from the first V or I that is not DC (or the
/// first V or I); a DC sweep of the first V (or I) from 0 to twice its value (5 when that is 0), 51 points; the
/// output is the first probe.
Analysis defaultAnalysis(Analysis::Type t, const Schematic& s);

/// Runs an analysis of the schematic: the netlist, outputs named by a probe id become its node, and in the result a
/// probed node's voltage is named after the probe ("V(P1)", the first probe of the node).  Throws CircuitError.
Dataset runSchematic(const Schematic& s, const Analysis& a, const RunControl& control = {});

}  // namespace ohm
