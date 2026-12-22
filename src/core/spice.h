// src/core/spice.h - reads SPICE netlists: the subset that Melange's part types can represent.  FIXED CONTRACT: do not edit.
//
// Accepted, case-insensitive, all names turned to lower case (ids, nodes and model names):
//   - the first line is the title; '*' starts a comment line, ';' a comment to the end of a line, '+' continues the line before;
//     blank lines are skipped; ".end" ends the deck; lines from ".control" to ".endc" are skipped (ngspice scripts).
//   - numbers in SPICE notation: 1e3, 4.7k, 10u, 2meg, 3mil; suffixes f p n u m k meg g t mil, case-insensitive, so "M" and
//     "m" are milli and "MEG" is mega; letters after a number or suffix are ignored ("10uF", "1kOhm").  Note: unlike parseValue().
//   - R C L:   Rxx a b value          Cxx a b value [IC=v]        Lxx a b value [IC=i]
//   - V I:     Vxx a b [DC] value [AC mag [phase]]                Vxx a b [DC v] SIN(vo va freq [td [theta [phase]]]) [AC mag]
//              td and theta must be 0; a DC value given together with SIN must equal vo; AC phase must be 0;
//              "AC" marks the AC source of an .ac (only one source may have it).
//   - D:       Dxx anode cathode model           .model name D(IS= N=)
//   - Q:       Qxx c b e model                   .model name NPN(IS= BF= BR=)    .model name PNP(...)
//   - M:       Mxx d g s b model [W=w] [L=l]     .model name NMOS(LEVEL=1 VTO= KP=)   b must be the same node as s;
//                                                kp of the part = KP * W / L (W and L default 1)
//   - .op   .dc src start stop step   .ac dec|oct|lin n fstart fstop   .tran tstep tstop [0 [tmax]] [uic]
//     .dc sweeps the source's DC value (part = src, param = "offset"); .ac lin n: n points in all.
//   - .options .save .print .probe .plot .width are skipped with a warning naming the line.
//   - .subckt name pins [params: a=1 ...] / .ends and X lines (nested), .param, {expression} and 'expression' values,
//     .include file, .lib file section; E G F H with POLY(n) or VALUE={expr} become B sources (sim_spice_subckt.cpp).
// Anything else (another element letter, another source form such as PULSE, a model parameter not listed, a .tran
// tstart other than 0, td or theta not 0, a missing model, too few nodes, a name used twice, a .dc or
// .ac whose source does not exist or has no AC, an empty deck) throws CircuitError "line N: ..." naming what is wrong
// or not supported yet.  Model parameters that are not given take the part type's defaults.
#pragma once
#include <string>
#include <vector>
#include "analysis.h"
#include "fourier.h"
#include "measure.h"
#include "step.h"

namespace ohm {

struct SpiceDeck {
    std::string title;
    Circuit circuit;                ///< in the order of the element lines; types R C L V I D NPN PNP NMOS
    std::vector<Analysis> analyses; ///< in the order of the dot lines
    std::vector<Measure> measures;  ///< the .meas (.measure) lines of tran, ac and dc, in order (measure.h)
    std::vector<FourierRequest> fouriers;   ///< the .four lines: .four F0 v(n) v(n,m) i(part) ... (fourier.h)
    /// .step lines (LTspice's syntax) and a .temp with more than one value: the axes every analysis is repeated over
    /// (step.h).  .step [dec|oct] param NAME | temp | SOURCE  then  START STOP STEP (dec, oct: points per decade or
    /// octave) or  list V1 V2 ...;  SOURCE is a V or I part, its DC value stepped.  At most three.
    std::vector<StepAxis> steps;
    std::vector<std::string> warnings;
};
/// `dir`: the folder that relative .include and .lib file names are read from (the working folder when empty).
/// `params`: values that replace those of the deck's own top-level .param lines of the same names (stepping).
SpiceDeck readSpice(const std::string& text, const std::string& dir = std::string(), const std::map<std::string, double>& params = {});
/// A deck from a file; its .include and .lib files are found next to it.
SpiceDeck readSpiceFile(const std::string& path);
/// The circuit of a point of the deck's steps (runSteps): the deck read again with the stepped .param values when it
/// steps any, then stepCircuit for the part values and the temperature.  `text` and `dir` as given to readSpice.
CircuitAt spiceStepper(const std::string& text, const std::string& dir, const SpiceDeck& deck);

/// The circuit and its analyses as a deck that ngspice runs and readSpice reads back into the same circuit (sim_spice_write.cpp):
/// the parts' ids and node names made SPICE names (a part starts with its element letter, "U1" of an op-amp becomes
/// "BU1"; unique whatever their case), every semiconductor with a .model of its own values, the subcircuit
/// definitions first.  An op-amp is written as the B source of its exact function and a switch as its resistance, so
/// those two read back as a B source and a resistor.  A square wave becomes a PULSE with edges of 1e-5 of a period, a
/// triangle a PWL that repeats; both read back as themselves.  Throws CircuitError for an analysis SPICE cannot say
/// (a .dc of anything but a source's value, or not linear).
std::string writeSpice(const Circuit& c, const std::vector<Analysis>& analyses, const std::string& title);

/// The circuit as a .subckt of that name, for Melange itself: its digital parts stay what they are, as U lines ("U1 q qn d
/// clk set reset vdd vss dff delay=20n").  `pins`: the circuit's node and what the pin is called, in order; `more`:
/// lines after the first.  The definitions of the chips it uses come before it.
std::string writeSpiceSubckt(const Circuit& c, const std::string& name, const std::vector<std::pair<std::string, std::string>>& pins, const std::string& more);

}  // namespace ohm
