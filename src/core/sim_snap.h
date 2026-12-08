// src/core/sim_snap.h - the op-amp snap retry.  When Newton does not converge in a circuit with
// op-amps (positive feedback makes it jump between the linear region and a limit for ever), the
// callers solve again from the starting state with Pass::snapOpAmps and keep the result only when
// every op-amp sits at the rail its inputs demand.  Internal to the simulator core.
#pragma once
#include <vector>
#include "sim_system.h"

namespace ohm::sim {

/// True when the circuit contains at least one op-amp, the only case the snap retry is for.
bool hasOpAmps(const System& s);

/// The retry for a Newton run that did not converge: solve again from the starting state `x0` (and
/// the flat junction backup `j0`, two per device) with every op-amp at a rail, and accept the
/// result only when it is a true solution: an output at vmax needs gain*(in+ - in-) >= vmax, one
/// at vmin needs gain*(in+ - in-) <= vmin.  When that first snap result is not a true solution the
/// differential input of every op-amp is reflected in the starting state and the snap is tried once
/// more, from the other side - near a switching point the iteration can settle in the basin of the
/// rail the inputs no longer demand.  On success x and the junction voltages hold the accepted
/// solution; otherwise they are put back to the starting state and false is returned.
bool snapRetry(System& s, const Pass& p, std::vector<double>& x, const std::vector<double>& x0,
               const std::vector<double>& j0, int maxIterations, bool throwSingular);

}  // namespace ohm::sim