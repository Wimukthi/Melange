// src/core/sim_wave.h - source waveforms and the value text ("4k7" -> 4700).  Internal to the simulator core.
#pragma once
#include <string>
#include "circuit.h"

namespace ohm::sim::detail {

/// Value of a source waveform at time t (seconds).  See the Wave documentation for the shapes.
double waveAt(const Wave& w, double t);

/// The two public text functions, implemented once here and re-exported by namespace ohm in sim_wave.cpp.
bool parseValue(const std::string& text, double& out);
std::string formatValue(double v, const std::string& unit);

}  // namespace ohm::sim::detail

namespace ohm::sim {

using detail::waveAt;

}  // namespace ohm::sim
