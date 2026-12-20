// src/core/sim_devices.h - the device classes and makeDevice.  Internal to the simulator core.
// One class per part type or family; each is defined in its own sim_dev_*.cpp beside this header,
// and sim_devices.cpp makes one of them by type name.  The helpers they share live in sim_dev.h.
#pragma once
#include "sim_dev.h"
#include "sim_expr.h"

namespace ohm::sim {

/// R: a conductance between its two pins.
class ResistorDevice final : public Device {
public:
    explicit ResistorDevice(Component c) : Device(std::move(c)) {}
    bool linear() const override { return true; }
    void read() override;
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;
    void noise(const double* x, double f, std::vector<NoiseSource>& out) const override;

private:
    double g_ = 0;
    detail::TwoTerm slots_;
};

/// Switch: 10 milliohm between its pins when closed, 1 gigaohm when open.
class SwitchDevice final : public Device {
public:
    explicit SwitchDevice(Component c) : Device(std::move(c)) {}
    void read() override;
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;
    void noise(const double* x, double f, std::vector<NoiseSource>& out) const override;

private:
    double g_ = 0;
    detail::TwoTerm slots_;
};

/// C: the charge C * (va - vb) between its pins; two state values, the charge and its derivative.
class CapacitorDevice final : public Device {
public:
    explicit CapacitorDevice(Component c) : Device(std::move(c)) {}
    bool linear() const override { return vh_ == 0; }
    void read() override;
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override;
    void startTransient(double* prev, double* x, bool fromOperatingPoint) override;
    void loadAC(AcLoad& l) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;

private:
    double c_ = 0, vh_ = 0;   // vh_ > 0: a ceramic's DC-bias loss, C(v) = c (0.1 + 0.9 / (1 + (v/vh)^2))
    int q_ = 0;
    detail::TwoTerm slots_;
    double charge(double v) const { return vh_ > 0 ? c_ * (0.1 * v + 0.9 * vh_ * std::atan(v / vh_)) : c_ * v; }
    double capAt(double v) const { return vh_ > 0 ? c_ * (0.1 + 0.9 / (1 + (v / vh_) * (v / vh_))) : c_; }
};

/// L: the flux L * i of its one branch current; two state values, the flux and its derivative.
class InductorDevice final : public Device {
public:
    explicit InductorDevice(Component c) : Device(std::move(c)) {}
    bool linear() const override { return k_ == 0; }
    int branchCount() const override { return 1; }
    void read() override;
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override;
    void startTransient(double* prev, double* x, bool fromOperatingPoint) override;
    void loadAC(AcLoad& l) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;

    /// K: this inductor's flux gains M * (the other's current), M = k sqrt(L1 L2) read at every load.
    void couple(const InductorDevice* other, const class CouplingDevice* k) { couplings_.push_back({ other, k, 0 }); }
    double inductance() const { return l_; }

private:
    struct Coupling {
        const InductorDevice* other;
        const class CouplingDevice* k;
        int slot;   ///< (this branch, the other's branch)
    };
    double mutual(const Coupling& c) const;   ///< k sqrt(L1 L2)
    double l_ = 0;
    double k_ = 0;   // > 0: saturation, flux(i) = l (0.98 k tanh(i/k) + 0.02 i), k = isat / 0.6329 (30 % less L at isat)
    int q_ = 0;
    double flux(double i) const { return k_ > 0 ? l_ * (0.98 * k_ * std::tanh(i / k_) + 0.02 * i) : l_ * i; }
    double slope(double i) const {
        if (k_ <= 0) return l_;
        const double c = std::cosh(i / k_);
        return l_ * (0.98 / (c * c) + 0.02);
    }
    int sAB_ = 0, sBB_ = 0, sBA_ = 0, sBC_ = 0, sLL_ = 0;
    std::vector<Coupling> couplings_;
};

/// V: va - vb = the waveform, with one branch-current unknown.
class VoltageSourceDevice final : public Device {
public:
    explicit VoltageSourceDevice(Component c) : Device(std::move(c)) {}
    bool linear() const override { return ilim_ == 0; }
    int branchCount() const override { return 1; }
    void read() override;
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override;
    bool exciteAC(std::complex<double>* rhs) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;

private:
    Wave wave_;
    int sAB_ = 0, sBB_ = 0, sBA_ = 0, sBC_ = 0, sBr_ = 0;
    double ilim_ = 0, rk_ = 0;   // the current limit and the slope beyond it (V/A)
};

/// I: the waveform's current from pin a to pin b through the source; no slots, no state.
class CurrentSourceDevice final : public Device {
public:
    explicit CurrentSourceDevice(Component c) : Device(std::move(c)) {}
    bool linear() const override { return true; }
    void read() override;
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override;
    bool exciteAC(std::complex<double>* rhs) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;

private:
    Wave wave_;
};

/// D: the SPICE diode.  Series resistance RS (an internal node between it and the junction when RS > 0), the junction
/// current with reverse breakdown at BV (the current there matched to IBV as ngspice does), the depletion charge (CJO,
/// VJ, M, linear above FC*VJ) and the diffusion charge TT*I.  State: the junction voltage of the last iteration, the
/// charge and its derivative.
class DiodeDevice final : public Device {
public:
    explicit DiodeDevice(Component c) : Device(std::move(c)) {}
    int internalNodeCount() const override { return comp.get("rs") > 0 ? 1 : 0; }
    void read() override;
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override;
    void startTransient(double* prev, double* x, bool fromOperatingPoint) override;
    void resetGuess(double* state) const override;
    void loadAC(AcLoad& l) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;
    void noise(const double* x, double f, std::vector<NoiseSource>& out) const override;

    /// The junction current and its slope at the junction voltage v (no limiting).
    void junction(double v, double& i, double& g) const;
    /// The junction's charge and capacitance at v, given the junction current i and slope g there.
    void charge(double v, double i, double g, double& q, double& c) const;

private:
    int junctionNode() const { return inner.empty() ? pins[0] : inner[0]; }
    double is_ = 0, nVt_ = 0, vcrit_ = 0, grs_ = 0;
    double cjo_ = 0, vj_ = 1, m_ = 0.5, fc_ = 0.5, tt_ = 0, bvEff_ = 0;   // bvEff_ 0: no breakdown
    bool charged_ = false;               // cjo or tt > 0
    int q_ = 0;
    detail::TwoTerm slots_, rs_;
};

/// NPN and PNP: SPICE Gummel-Poon (ngspice bjtload.c) without substrate, excess phase or quasi-saturation.  Pins
/// {collector, base, emitter}; an internal node behind each of RC, RB and RE that is > 0.  With every model parameter at
/// its default it is the Ebers-Moll transport model.  State: vbe and vbc of the last iteration, the B-E charge and its
/// derivative, the B-C charge and its derivative.
class BjtDevice final : public Device {
public:
    explicit BjtDevice(Component c) : Device(std::move(c)) {}
    int internalNodeCount() const override;
    void read() override;
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override;
    void startTransient(double* prev, double* x, bool fromOperatingPoint) override;
    void resetGuess(double* state) const override;
    void loadAC(AcLoad& l) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;
    void noise(const double* x, double f, std::vector<NoiseSource>& out) const override;

private:
    /// At vbe, vbc (device polarity): the DC currents into collector and base and their slopes by vbe and vbc, the
    /// base conductance, and with withCharge the two charges, their capacitances and d(B-E charge)/d vbc.
    struct Eval {
        double i[2] = { 0, 0 }, g[2][2] = { { 0, 0 }, { 0, 0 } }, gx = 0;
        double qbe = 0, qbc = 0, cbe = 0, cbeVbc = 0, cbc = 0;
    };
    void evaluate(double vbe, double vbc, bool withCharge, Eval& e) const;
    void junctions(const double* x, double j[2]) const;   ///< vbe, vbc at the internal nodes, device polarity
    void acTerms(const AcLoad& l, double j[2], Eval& e, std::complex<double> y[3][2]) const;

    bool pnp_ = false, charged_ = false;
    double is_ = 0, bf_ = 0, br_ = 0, nfVt_ = 0, nrVt_ = 0, ivaf_ = 0, ivar_ = 0, iikf_ = 0, iikr_ = 0;
    double ise_ = 0, neVt_ = 0, isc_ = 0, ncVt_ = 0, rb_ = 0, rbm_ = 0, irb_ = 0, gre_ = 0, grc_ = 0;
    double cje_ = 0, vje_ = 0, mje_ = 0, cjc_ = 0, vjc_ = 0, mjc_ = 0, fc_ = 0, tf_ = 0, xtf_ = 0, ovtf_ = 0, itf_ = 0, tr_ = 0;
    double vcrit_ = 0;
    int q_ = 0;
    int ip_[3] = { -1, -1, -1 };          ///< collector, base, emitter behind RC, RB, RE (the pins when there is none)
    int slots_[3][3] = {};
    detail::TwoTerm rslots_[3];
};

/// NMOS, PMOS (pins drain, gate, source; the bulk on the source pin), NMOS4, PMOS4 (and bulk): SPICE level 1, see
/// sim_dev_mos.cpp.  An internal node behind each of RD and RS that is > 0.  State: vgs vds vbs of the last iteration;
/// the B-D and B-S charges with their derivatives; the halves of the Meyer capacitances; the G-S, G-D, G-B charges
/// with their derivatives.
class MosDevice final : public Device {
public:
    explicit MosDevice(Component c) : Device(std::move(c)) {}
    int internalNodeCount() const override;
    void read() override;
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override;
    void startTransient(double* prev, double* x, bool fromOperatingPoint) override;
    void loadAC(AcLoad& l) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;
    void noise(const double* x, double f, std::vector<NoiseSource>& out) const override;

private:
    struct Eval {
        double id = 0, dId[3] = { 0, 0, 0 }, von = 0, vdsat = 0;   ///< the channel current into d' and its slopes by vgs vds vbs
        bool normal = true;
    };
    bool fourPin() const;
    void voltages(const double* x, double j[3]) const;   ///< vgs, vds, vbs at the internal nodes, device polarity
    void channel(const double j[3], Eval& e) const;
    void acCaps(const AcLoad& l, double j[3], Eval& e, double& cbd, double& cbs, double& cgs, double& cgd, double& cgb) const;

    double s_ = 1, vbi_ = 0, beta_ = 0, lambda_ = 0, gamma_ = 0, phi_ = 0.6, grd_ = 0, grs_ = 0, is_ = 0, pb_ = 0.8;
    double mj_ = 0.5, mjsw_ = 0.5, fc_ = 0.5, czbd_ = 0, czbs_ = 0, czbdsw_ = 0, czbssw_ = 0, cgso_ = 0, cgdo_ = 0, cgbo_ = 0;
    double cox_ = 0, vcrit_ = 0;
    bool charged_ = false;
    int q_ = 0;
    int ip_[4] = { -1, -1, -1, -1 };   ///< d', g, s', bulk
    int slots_[4][4] = {};
    detail::TwoTerm rd_, rs_;
};

/// NJFET, PJFET: SPICE's JFET, see sim_dev_jfet.cpp.  Pins drain, gate, source; an internal node behind each of RD and
/// RS that is > 0.  State: vgs vgd of the last iteration, the G-S and G-D charges with their derivatives.
class JfetDevice final : public Device {
public:
    explicit JfetDevice(Component c) : Device(std::move(c)) {}
    int internalNodeCount() const override;
    void read() override;
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override;
    void startTransient(double* prev, double* x, bool fromOperatingPoint) override;
    void resetGuess(double* state) const override;
    void loadAC(AcLoad& l) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;
    void noise(const double* x, double f, std::vector<NoiseSource>& out) const override;

private:
    void voltages(const double* x, double j[2]) const;   ///< vgs, vgd at the internal nodes, device polarity
    void drain(double vgs, double vgd, double& id, double& dVgs, double& dVgd) const;
    /// Currents into drain, gate, source and their slopes by vgs, vgd (device polarity); with the charges when
    /// withCharge (writes the charge state through l).
    void evaluate(const double j[2], bool withCharge, const Load* l, double i[3], double g[3][2]) const;
    void caps(const double* x, double& cgs, double& cgd) const;

    double s_ = 1, vto_ = -2, beta_ = 0, lambda_ = 0, b_ = 1, bfac_ = 0, pb_ = 1, is_ = 0, nVt_ = 0, fc_ = 0.5;
    double cgs_ = 0, cgd_ = 0, grd_ = 0, grs_ = 0, vcrit_ = 0;
    bool charged_ = false;
    int q_ = 0;
    int ip_[3] = { -1, -1, -1 };
    int slots_[3][3] = {};
    detail::TwoTerm rd_, rs_;
};

/// E: out+ - out- = gain (in+ - in-); one branch current.  G: gm (in+ - in-) from out+ through it to out-.
class ControlledDevice final : public Device {
public:
    explicit ControlledDevice(Component c) : Device(std::move(c)) {}
    bool linear() const override { return true; }
    int branchCount() const override { return comp.type == "E" || comp.type == "H" ? 1 : 0; }
    void link(System& s) override;
    void read() override;
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;

private:
    enum class Kind { E, G, F, H } kind_ = Kind::E;
    double k_ = 0;
    int ctrl_ = -1;                       ///< F, H: the branch current of the controlling V
    int s_[8] = {};
};

/// B: v(+) - v(-) = f (a branch current, like a V) or f flowing from + through the source to -, f its expression of node
/// voltages, branch currents and time; linearised by the expression's own derivatives.
class BSourceDevice final : public Device {
public:
    explicit BSourceDevice(Component c) : Device(std::move(c)), expr_(comp.expr) {}
    int branchCount() const override { return comp.get("output") == 0 ? 1 : 0; }
    void link(System& s) override;
    const std::vector<int>* reads() const override { return &unk_; }
    void read() override { expr_.setTemper(temp - kCtoK); }
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;

private:
    /// The value at x and time t; the gradient into grad_.
    double evaluate(const double* x, double t) const;
    Expression expr_;
    std::vector<int> unk_;                ///< the unknown of each var, -1 for ground
    std::vector<int> slots_;              ///< voltage: (branch, var); current: (+, var) then (-, var)
    mutable std::vector<double> vals_, grad_;
    int s_[4] = {};
};

/// K: couples two inductors (see InductorDevice::couple); no unknowns, no stamps of its own.
class CouplingDevice final : public Device {
public:
    explicit CouplingDevice(Component c) : Device(std::move(c)) {}
    bool linear() const override { return true; }
    void link(System& s) override;
    void read() override { k_ = comp.get("k"); }
    double k() const { return k_; }
    void setup(Setup& s) override { (void) s; }
    void load(Load& l) override { (void) l; }
    double current(const Load& l) const override { (void) l; return 0; }
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override { (void) l; (void) xac; return 0; }

private:
    double k_ = 1;
};

/// OpAmp: out = gain * (in+ - in-), limited to vmin..vmax; one branch-current unknown, no input current.
class OpAmpDevice final : public Device {
public:
    explicit OpAmpDevice(Component c) : Device(std::move(c)) {}
    int branchCount() const override { return 1; }
    void read() override;
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override;
    bool snaps() const override;
    bool snapHolds(const double* x) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;

private:
    double gain_ = 0, vmax_ = 0, vmin_ = 0;
    int sOBr_ = 0, sBrO_ = 0, sBrI_ = 0, sBrM_ = 0;
};

/// Makes the device of a component that has passed checkComponent.
std::unique_ptr<Device> makeDevice(const Component& c);

}  // namespace ohm::sim