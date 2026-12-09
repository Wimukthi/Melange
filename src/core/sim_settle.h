// src/core/sim_settle.h - finds the state a circuit flips to when Newton alone cannot (astable, flip-flop, Schmitt trigger).
#pragma once
#include <vector>
#include "sim_system.h"

namespace ohm::sim {

/// Buffers for settle(), sized once so that a time step allocates nothing.
struct SettleBuffers {
    std::vector<double> anchor;     ///< the voltages every node is held to
    std::vector<double> anchorNow;  ///< the device state at those voltages
};

/// Solves the pass `p` starting from x and the state in the System.  Every node gets an imaginary
/// conductance to its own last voltage, which acts like a small capacitor to ground: the circuit
/// moves to its new state the way a real one does, through states in between.  The conductance fades
/// out, and the last solve is the plain circuit, so the result is a true solution.  False when
/// nothing was found.
bool settle(System& s, const Pass& p, std::vector<double>& x, SettleBuffers& buf);

}  // namespace ohm::sim