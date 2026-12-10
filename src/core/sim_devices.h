// src/core/sim_devices.h - the device classes and makeDevice.  Internal to the simulator core.
// One class per part type or family; each is defined in its own sim_dev_*.cpp beside this header,
// and sim_devices.cpp makes one of them by type name.  The helpers they share live in sim_dev.h.
#pragma once
#include "sim_dev.h"

namespace ohm::sim {

/// R: a conductance between its two pins.
class ResistorDevice final : public Device {
public:
    explicit ResistorDevice(Component c) : Device(std::move(c)) {}
    void read() override;
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;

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

private:
    double g_ = 0;
    detail::TwoTerm slots_;
};

/// C: the charge C * (va - vb) between its pins; two state values, the charge and its derivative.
class CapacitorDevice final : public Device {
public:
    explicit CapacitorDevice(Component c) : Device(std::move(c)) {}
    void read() override;
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override;
    void startTransient(double* prev, double* x, bool fromOperatingPoint) override;
    void loadAC(AcLoad& l) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;

private:
    double c_ = 0;
    int q_ = 0;
    detail::TwoTerm slots_;
};

/// L: the flux L * i of its one branch current; two state values, the flux and its derivative.
class InductorDevice final : public Device {
public:
    explicit InductorDevice(Component c) : Device(std::move(c)) {}
    int branchCount() const override { return 1; }
    void read() override;
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override;
    void startTransient(double* prev, double* x, bool fromOperatingPoint) override;
    void loadAC(AcLoad& l) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;

private:
    double l_ = 0;
    int q_ = 0;
    int sAB_ = 0, sBB_ = 0, sBA_ = 0, sBC_ = 0, sLL_ = 0;
};

/// V: va - vb = the waveform, with one branch-current unknown.
class VoltageSourceDevice final : public Device {
public:
    explicit VoltageSourceDevice(Component c) : Device(std::move(c)) {}
    int branchCount() const override { return 1; }
    void read() override;
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override;
    bool exciteAC(std::complex<double>* rhs) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;

private:
    Wave wave_;
    int sAB_ = 0, sBB_ = 0, sBA_ = 0, sBC_ = 0;
};

/// I: the waveform's current from pin a to pin b through the source; no slots, no state.
class CurrentSourceDevice final : public Device {
public:
    explicit CurrentSourceDevice(Component c) : Device(std::move(c)) {}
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

/// NMOS level 1, pins {drain, gate, source}; works with drain and source swapped.  No state.
class MosDevice final : public Device {
public:
    explicit MosDevice(Component c) : Device(std::move(c)) {}
    void read() override;
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;

private:
    double vth_ = 0, kp_ = 0;
    int slots_[3][3] = {};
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