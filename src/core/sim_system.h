// src/core/sim_system.h - the inside of the simulator: devices behind one interface, and one set of equations used by
// DC, transient and AC.  Internal to the simulator core.  FIXED DESIGN: do not edit.
//
// Modified nodal analysis.  Unknowns: node voltages first (in order of first appearance in the circuit), then the
// internal nodes of the devices (a diode's node between RS and its junction; in device order), then branch currents
// (in device order).  The matrix is sparse (sparse.h): each device asks for its matrix slots once, in setup(),
// and adds into them by slot in every load().  Everything a device remembers between time points (capacitor charge,
// inductor flux, the junction voltages of the last Newton iteration) lives in two state vectors owned by the System,
// so saving and restoring a time step is a plain copy and no device keeps hidden history.
#pragma once
#include <cmath>
#include <complex>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "circuit.h"
#include "sparse.h"

namespace ohm::sim {

/// The circuit with every X part replaced by its definition's parts (sim_flatten.cpp), renamed after the part: node
/// X1.n, part X1.r1, nested X1.x2.r1.  The circuit itself when it has no X part.  Throws CircuitError.
Circuit flatten(const Circuit& c);

/// SPICE's physical constants (ngspice const.h) and its reference temperature, 27 C.
inline constexpr double kBoltz = 1.38064852e-23, kCharge = 1.6021766208e-19, kKoverQ = kBoltz / kCharge;
inline constexpr double kCtoK = 273.15, kRefTemp = 300.15;
inline constexpr double kVt = kKoverQ * kRefTemp;   ///< the thermal voltage at 27 C, 25.865 mV
inline constexpr double kGmin = 1e-12, kClosed = 0.01, kOpen = 1e9;

/// What one loading pass needs to know.
struct Pass {
    enum class Mode { DC, Transient } mode = Mode::DC;
    double t = 0;                   ///< sources are evaluated here
    double h = 0;                   ///< Transient: step size
    bool trapezoidal = false;       ///< Transient: false = backward Euler (unless gear)
    bool gear = false;              ///< Transient: Gear-2 (BDF2) over this step and the one before, h1
    double h1 = 0;                  ///< Transient, gear: the step before this one
    double gmin = kGmin;            ///< from every node to ground
    double sourceScale = 1;         ///< for source stepping: every independent source is multiplied by this
    bool snapOpAmps = false;        ///< op-amps only choose between vmin and vmax (sign of in+ - in-), never the linear region
    double coil = 0;                ///< DC: the resistance of an inductor; LTspice's 1 mOhm when a loop of them has no other answer
    bool search = false;            ///< newton(): bisect between steps that turn back on each other; the last resort
    double anchorG = 0;             ///< conductance from every node to its voltage in *anchorX; used by settle()
    const std::vector<double>* anchorX = nullptr;
};

/// Handed to Device::setup, once per System.
class Setup {
public:
    Setup(Pattern& pattern, int& stateCount) : pattern_(pattern), states_(stateCount) {}
    /// The matrix slot of (row, col); -1 (ground) in either gives the trash slot 0.
    int slot(int row, int col) { return pattern_.slot(row, col); }
    /// Reserves `count` values in the state vectors; returns the index of the first.
    int states(int count) { const int first = states_; states_ += count; return first; }
private:
    Pattern& pattern_;
    int& states_;
};

/// What a device sees while it loads itself into the equations.
struct Load {
    const Pass* pass = nullptr;
    const double* x = nullptr;      ///< the present guess, by unknown
    double* A = nullptr;            ///< matrix values, by slot (slot 0 is the trash slot)
    double* rhs = nullptr;          ///< right side, by unknown
    double* now = nullptr;          ///< state at the time point being solved; devices write it
    const double* prev = nullptr;   ///< state at the last accepted time point
    const double* prev2 = nullptr;  ///< state at the accepted point before that (Gear-2)
    bool limited = false;           ///< a device sets this when it limited a junction voltage in this pass

    double v(int unknown) const { return unknown < 0 ? 0.0 : x[unknown]; }
    void add(int slot, double g) const { A[slot] += g; }
    void rhsAdd(int unknown, double i) const { if (unknown >= 0) rhs[unknown] += i; }
    /// The integration coefficient of the present step: 1/h for backward Euler, 2/h for trapezoidal, Gear-2
    /// (1 + 2r) / (h (1 + r)) with r = h / h1.
    double ag() const {
        if (pass->gear) {
            const double r = pass->h / pass->h1;
            return (1.0 + 2.0 * r) / (pass->h * (1.0 + r));
        }
        return pass->trapezoidal ? 2.0 / pass->h : 1.0 / pass->h;
    }
    /// Integrates a charge (or flux) that the device has written to now[q]; its last accepted value is prev[q] and the
    /// last accepted derivative prev[q + 1].  Writes the derivative at this time point to now[q + 1] and returns it:
    ///   backward Euler: (now[q] - prev[q]) / h          trapezoidal: 2 (now[q] - prev[q]) / h - prev[q + 1]
    /// The derivative of the result with respect to now[q] is ag().  So a device reserves two state values per charge.
    /// Gear-2 (variable step): a0 now[q] - (1 + r)/h prev[q] + r^2 / (h (1 + r)) prev2[q], a0 = ag().
    double integrate(int q) const {
        if (pass->gear) {
            const double h = pass->h, r = h / pass->h1;
            const double d = ag() * now[q] - (1.0 + r) / h * prev[q] + r * r / (h * (1.0 + r)) * prev2[q];
            now[q + 1] = d;
            return d;
        }
        const double d = ag() * (now[q] - prev[q]) - (pass->trapezoidal ? prev[q + 1] : 0.0);
        now[q + 1] = d;
        return d;
    }
};

/// What a device sees in the small-signal (AC) analysis.  The real part of the matrix is already there: it is the
/// Jacobian of a DC load() at the operating point.  loadAC adds only the j*omega terms.
class Device;
class LogicDevice;
class Digital;

struct AcLoad {
    double omega = 0;
    const Device* source = nullptr; ///< the excited V or I (an excited I reports the small-signal current 1, any other I 0)
    const double* x = nullptr;      ///< the operating point
    const double* state = nullptr;  ///< the state at the operating point
    std::complex<double>* A = nullptr;
    double v(int unknown) const { return unknown < 0 ? 0.0 : x[unknown]; }
    void add(int slot, std::complex<double> y) const { A[slot] += y; }
};

/// A noise current between two unknowns (-1: ground): its one-sided power spectral density in A^2/Hz.
struct NoiseSource {
    int a = -1, b = -1;
    double psd = 0;
};

/// One part in the equations.  One class per part type (or family), each in its own file, made by makeDevice().
class Device {
public:
    explicit Device(Component c) : comp(std::move(c)) {}
    virtual ~Device() = default;
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;

    Component comp;                 ///< as given; update() replaces it
    std::vector<int> pins;          ///< the unknown of each of comp.nodes, -1 for ground; set before setup()
    std::vector<int> branches;      ///< branchCount() unknowns; set before setup()
    std::vector<int> inner;         ///< internalNodeCount() node unknowns of the device's own; set before setup()
    double temp = kRefTemp;         ///< kelvin: the circuit's temperature (Circuit::temp), set before read()
    double vt() const { return kKoverQ * temp; }   ///< the thermal voltage at temp

    /// Node unknowns inside the device, from comp: a diode with RS > 0 has 1 (between RS and the junction).  Fixed for
    /// the life of the System: update() refuses a change of it.
    virtual int internalNodeCount() const { return 0; }

    /// Branch-current unknowns this device needs: V, L and OpAmp 1, the rest 0.
    virtual int branchCount() const { return 0; }
    /// Reads comp's parameters into the device's own fields.  comp has passed checkComponent.  Called before setup()
    /// and after every update; must not allocate after the first call.
    virtual void read() = 0;
    /// Finds the parts that comp.refs names (F, H, K); the unknowns are numbered, setup() comes after.  Throws
    /// CircuitError for a name that is not a part of the right type.
    virtual void link(class System& s) { (void) s; }
    /// Asks for every matrix slot and state value the device will ever use.
    virtual void setup(Setup& s) = 0;
    /// Adds the device, linearised around l.x, into l.A and l.rhs.  In DC mode capacitors are open and inductors
    /// shorted.  Independent sources multiply by pass->sourceScale.  Allocates nothing.
    virtual void load(Load& l) = 0;
    /// The current by the sign rules of ohm::Solution, from a solved l.x and the state in l.now.
    virtual double current(const Load& l) const = 0;

    /// Writes the state at t = 0 into prev.  fromOperatingPoint: x is the solved operating point and the state
    /// follows from it (a capacitor's charge from its voltage, an inductor's flux from its current).  Otherwise the
    /// parts' ic values set the state, and x is the starting guess, into which a capacitor puts its ic (first pin = ic
    /// when it is not ground, second pin = 0 when it is not ground).  Junction devices store their junction voltages from x.
    virtual void startTransient(double* prev, double* x, bool fromOperatingPoint) { (void) prev; (void) x; (void) fromOperatingPoint; }
    /// Junction devices: the starting guess of a fresh operating point (each junction at its critical voltage) into state.
    virtual void resetGuess(double* state) const { (void) state; }

    /// Adds the j*omega terms (see AcLoad).
    virtual void loadAC(AcLoad& l) const { (void) l; }
    /// The small-signal current (sign rules of ohm::Solution) for the solved AC unknowns xac.
    virtual std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const = 0;
    /// V and I: puts an excitation of amplitude 1, phase 0 into rhs and returns true.  Every other device: false.
    virtual bool exciteAC(std::complex<double>* rhs) const { (void) rhs; return false; }

    /// Adds the device's noise currents at the operating point x and the frequency f (Hz): thermal 4kT/R of its
    /// resistances, shot 2qI and flicker KF I^AF / f of its junctions and channels, as ngspice (sim_noise.cpp).
    virtual void noise(const double* x, double f, std::vector<NoiseSource>& out) const { (void) x; (void) f; (void) out; }

    /// T, and Laplace with a delay: it keeps a history of its own (sim_dev_delay.h), which follows the steps by the calls below.
    virtual bool remembers() const { return false; }
    /// The step to time t is accepted, with the solution x.
    virtual void accepted(double t, const double* x) { (void) t; (void) x; }
    /// The steps after t are taken back; no step will be taken back to before t.
    virtual void rewind(double t) { (void) t; }
    virtual void forget(double t) { (void) t; }
    /// The solution has a corner at t, the present; `h` is the largest step.  Asked back: when the next one arrives.
    virtual void corner(double t, double h) { (void) t; (void) h; }
    virtual double nextArrival(double t) const { (void) t; return std::numeric_limits<double>::infinity(); }
    virtual double longestStep() const { return std::numeric_limits<double>::infinity(); }

    /// B: the unknowns its expression reads, beside its pins (after link()).
    virtual const std::vector<int>* reads() const { return nullptr; }
    /// A gate or flip-flop: itself.  See sim_digital.h.
    virtual LogicDevice* logic() { return nullptr; }
    /// A microcontroller: itself.  See sim_micro.h.
    virtual class MicroDevice* micro() { return nullptr; }

    /// Its load is the same linear equation whatever l.x (no junction, limit, switch or expression): a circuit of only
    /// such parts is solved exactly by one Newton iteration.
    virtual bool linear() const { return false; }
    /// Op-amps: true.  See sim_snap.h.
    virtual bool snaps() const { return false; }
    /// Op-amps: whether the solution x is a true solution of the unsnapped circuit (an output at vmax needs
    /// gain*(in+ - in-) >= vmax, one at vmin needs <= vmin, one between them needs the linear equation).
    virtual bool snapHolds(const double* x) const { (void) x; return true; }
};

/// Makes the device of a component that has passed checkComponent.
std::unique_ptr<Device> makeDevice(const Component& c);

/// The equations A x = b.
class System {
public:
    /// Checks every component (the first checkComponent problem is thrown as CircuitError), duplicate ids and that
    /// the ground node "0" is used; makes the devices, numbers the unknowns, runs every setup() and allocates
    /// everything a solve needs.
    explicit System(const Circuit& c);
    int dim() const { return dim_; }
    int nodeCount() const { return nodes_; }   ///< every node unknown, the devices' internal nodes too
    int outerNodeCount() const { return outer_; }   ///< the circuit's own nodes: unknowns 0 .. outer-1, all named in nodeIndex

    /// Fills matrix().values() and rhs(), linearised around x, using and updating the state in `now`.
    /// Adds pass gmin from every node to ground and the anchor of settle().  Sets `limited`.  Allocates nothing.
    void load(const Pass& p, const std::vector<double>& x, bool& limited);
    /// Newton from the guess in x.  True when converged: every unknown moved less than 1e-6 + 1e-6*|value|
    /// (branch currents 1e-9 + 1e-6*|value|) and nothing was limited.  A singular matrix throws CircuitError, naming
    /// the unknown that has no pivot ("node out", "the current of V1"), only when `throwSingular`; otherwise it
    /// returns false.  With p.search the steps that turn back on each other are bisected: it solves more, but in a
    /// circuit with several states it may find one that a shorter time step would not go to.  Allocates nothing.
    bool newton(const Pass& p, std::vector<double>& x, int maxIterations, bool throwSingular);
    /// The current of a device by the sign rules of ohm::Solution, from a solved x and the state in `now`.
    double current(const Device& d, const std::vector<double>& x, const Pass& p) const;
    /// Every junction back to its starting guess, in `now`.
    void resetGuess();
    /// The state at t = 0 into prev (see Device::startTransient), then now = prev.
    void startTransient(std::vector<double>& x, bool fromOperatingPoint);
    /// The present time point is accepted: prev = now.  Allocates nothing.
    void accept() { prev2.swap(prev); prev = now; }

    SparseLU<double>& matrix() { return *lu_; }
    std::vector<double>& rhs() { return rhs_; }
    const Pattern& pattern() const { return *pattern_; }

    std::vector<std::unique_ptr<Device>> devices;
    std::map<std::string, int> nodeIndex;           ///< "0" -> -1
    std::map<std::string, int> deviceIndex;
    std::vector<std::string> unknownNames;          ///< for messages: "node out", "the current of V1"
    std::shared_ptr<Digital> digital;               ///< the events of the gates and flip-flops; null without any
    std::vector<double> now, prev, prev2;           ///< the device state, see Load
    std::vector<double> noiseRhs;                   ///< transient noise: currents into each unknown for this step (empty: none)
private:
    int nodes_ = 0, outer_ = 0, dim_ = 0;
    std::unique_ptr<Pattern> pattern_;
    std::unique_ptr<SparseLU<double>> lu_;
    std::vector<double> rhs_, lastMove_, scale_;    ///< the last two: for the search of newton()
    std::vector<int> diag_;                         ///< the slot of (k, k) for every node, for gmin and the anchor
};

/// Solves the operating point into x: plain Newton, then gmin stepping, then source stepping; with digital parts, until
/// their levels agree with it.  Throws CircuitError.
void operatingPoint(System& s, std::vector<double>& x);

}  // namespace ohm::sim
