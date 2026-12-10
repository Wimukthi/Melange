// src/core/step.h - one analysis repeated over the values of up to three axes (a part parameter, the temperature, a
// .param of a SPICE deck), every combination once, the runs spread over a job pool.  No Windows headers.
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "analysis.h"
#include "jobs.h"
#include "measure.h"

namespace ohm {

struct StepAxis {
    enum class Kind { Part, Temp, Param } kind = Kind::Part;
    std::string part, param;        ///< Part: a part's id and one of its numeric parameters ("V1" "offset"); Param: the .param name
    std::vector<double> values;     ///< at least one
    std::string label() const;      ///< "V1.offset", "temp", or the .param name
};

/// The values of an axis from a sweep (linear, decade, octave: sweepValues).
std::vector<double> stepValues(const Sweep& s);

/// Every combination of the axes' values, the first axis the outermost; one empty point when there are no axes.
/// Throws CircuitError for more than three axes, an axis without values, or more than 100,000 points.
std::vector<std::vector<double>> stepPoints(const std::vector<StepAxis>& axes);

/// The base circuit with the Part and Temp values of one point set.  Throws CircuitError for an unknown part, a
/// parameter its type does not have, and a Param axis (only a deck's text can be read again with another .param).
Circuit stepCircuit(const Circuit& base, const std::vector<StepAxis>& axes, const std::vector<double>& at);

/// The circuit of a point: stepCircuit on a base, or the deck read again (spice.h spiceStepper).
using CircuitAt = std::function<Circuit(const std::vector<double>& at)>;

struct StepResult {
    std::vector<double> at;         ///< one value per axis
    Dataset data;
    std::vector<MeasureResult> measures;   ///< measureAll of the measurements on this run
    std::string error;              ///< "" when the run worked; then data and measures are empty
};

/// Runs `a` at every point of the axes, in parallel on `pool` (nullptr: one after the other on this thread; never
/// call it from a job of the same pool, which could wait for itself), and measures each run.  A run that fails
/// keeps its error and the others go on.  control: progress over all runs; cancel stops them all, then Cancelled.
/// The results are in the order of stepPoints, the same whatever the number of threads.
std::vector<StepResult> runSteps(const CircuitAt& circuitAt, const std::vector<StepAxis>& axes, const Analysis& a,
                                 const std::vector<Measure>& measures, JobPool* pool, const RunControl& control = {});

/// What runSteps does for any list of points: the circuit of each from circuitAt, the same order, pool and errors.
std::vector<StepResult> runPoints(const CircuitAt& circuitAt, const std::vector<std::vector<double>>& points, const Analysis& a,
                                  const std::vector<Measure>& measures, JobPool* pool, const RunControl& control = {});

/// One line per run: the axes' values, then the measurements ("" for one without a value), comma-separated, under a
/// header of the axes' labels and the measurements' names.
std::string stepTable(const std::vector<StepAxis>& axes, const std::vector<StepResult>& runs);

}  // namespace ohm
