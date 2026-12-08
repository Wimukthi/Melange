// src/core/sim_system.h - the inside of the simulator: one set of equations used by DC, transient and AC.  FIXED DESIGN: do not edit.
#pragma once
#include <cmath>
#include <map>
#include <string>
#include <vector>
#include "circuit.h"

namespace ohm::sim {

inline constexpr double kVt = 0.025852, kGmin = 1e-12, kClosed = 0.01, kOpen = 1e9;

/// One component with its unknowns resolved.  An index of -1 means ground (no row, no column).
struct Device {
    Component c;
    int p[3] = {-1, -1, -1};        ///< unknown index of each pin, in the order of Component::nodes
    int br = -1;                    ///< unknown index of the branch current from pin 0 to pin 1 through the part: V, L and OpAmp only
    double j[2] = {0, 0};           ///< junction voltages used in the last Newton iteration (D: [0]; BJT: be, bc with the polarity already applied)
    double v0 = 0, i0 = 0;          ///< C and L: voltage (pin 0 - pin 1) and current at the last accepted time point
};

/// What one stamping pass needs to know.
struct Pass {
    enum class Mode { DC, Transient } mode = Mode::DC;
    double t = 0;                   ///< sources are evaluated here
    double h = 0;                   ///< Transient: step size
    bool trapezoidal = false;       ///< Transient: false = backward Euler
    double gmin = kGmin;            ///< from every node to ground
    double sourceScale = 1;         ///< for source stepping
    bool snapOpAmps = false;        ///< op-amps only choose between vmin and vmax (sign of in+ - in-), never the linear region
    double anchorG = 0;             ///< conductance from every node to its voltage in *anchorX; used by settle()
    const std::vector<double>* anchorX = nullptr;
};

/// The equations A x = b.  Unknowns: node voltages first, then branch currents.  A is dense, row major, dim x dim.
class System {
public:
    explicit System(const Circuit& c);                                  ///< validates, numbers the unknowns; throws CircuitError
    int dim() const { return dim_; }
    int nodeCount() const { return nodes_; }
    /// Fills A and b, linearised around x.  Sets `limited` when a junction voltage was limited.  Allocates nothing.
    void stamp(const Pass& p, const std::vector<double>& x, std::vector<double>& A, std::vector<double>& b, bool& limited);
    /// Newton from the guess in x.  True when converged: every unknown moved less than 1e-6 + 1e-6*|value| (branch currents 1e-9 + 1e-6*|value|) and nothing was limited.
    /// A singular matrix throws CircuitError only when `throwSingular`.  Allocates nothing.
    bool newton(const Pass& p, std::vector<double>& x, int maxIterations, bool throwSingular);
    /// Current of device d by the sign rules of ohm::Solution, from a solved x.  For C in a transient it is d.i0.
    double current(const Device& d, const std::vector<double>& x, const Pass& p) const;
    void resetJunctions();                                              ///< back to the starting guess before a fresh operating point

    std::vector<Device> devices;
    std::map<std::string, int> nodeIndex;                               ///< "0" -> -1
    std::map<std::string, int> deviceIndex;
private:
    int nodes_ = 0, dim_ = 0;
    std::vector<double> A_, b_;
};

/// Solves the operating point into x: plain Newton, then gmin stepping, then source stepping.  Throws CircuitError.
void operatingPoint(System& s, std::vector<double>& x);

/// In-place LU with partial pivoting, then b becomes the solution.  T is double or std::complex<double>.  False when singular.
template <class T> bool solveDense(std::vector<T>& A, std::vector<T>& b, int n) {
    for (int k = 0; k < n; ++k) {
        int piv = k; double best = std::abs(A[k * n + k]);
        for (int r = k + 1; r < n; ++r) if (const double m = std::abs(A[r * n + k]); m > best) { best = m; piv = r; }
        if (!(best > 1e-18)) return false;
        if (piv != k) { for (int c = k; c < n; ++c) std::swap(A[k * n + c], A[piv * n + c]); std::swap(b[k], b[piv]); }
        for (int r = k + 1; r < n; ++r) {
            if (A[r * n + k] == T(0)) continue;
            const T f = A[r * n + k] / A[k * n + k];
            for (int c = k + 1; c < n; ++c) A[r * n + c] -= f * A[k * n + c];
            b[r] -= f * b[k];
        }
    }
    for (int r = n - 1; r >= 0; --r) { T s = b[r]; for (int c = r + 1; c < n; ++c) s -= A[r * n + c] * b[c]; b[r] = s / A[r * n + r]; }
    return true;
}

}  // namespace ohm::sim
