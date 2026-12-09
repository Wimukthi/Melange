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

/// D: the Shockley equation between anode and cathode, pnjlim on its one junction voltage.
class DiodeDevice final : public Device {
public:
    explicit DiodeDevice(Component c) : Device(std::move(c)) {}
    void read() override;
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override;
    void resetGuess(double* state) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;

private:
    double is_ = 0, nVt_ = 0, vcrit_ = 0;
    int q_ = 0;
    detail::TwoTerm slots_;
};

/// NPN and PNP: the Ebers-Moll equations, pnjlim on both junction voltages.  Two state values.
class BjtDevice final : public Device {
public:
    explicit BjtDevice(Component c) : Device(std::move(c)) {}
    void read() override;
    void setup(Setup& s) override;
    void load(Load& l) override;
    double current(const Load& l) const override;
    void resetGuess(double* state) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;

private:
    double is_ = 0, beta_ = 0, betaR_ = 0, vcrit_ = 0;
    bool pnp_ = false;
    int q_ = 0;
    int slots_[3][3] = {};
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