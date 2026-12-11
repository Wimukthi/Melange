// src/core/sim_dev_vdmos.h - the power MOSFETs, see sim_dev_vdmos.cpp.  Internal to the simulator core.
#pragma once
#include "sim_dev.h"

namespace ohm::sim {

/// NVDMOS, PVDMOS (pins drain, gate, source): SPICE's VDMOS.  An internal node behind each of RD (or RQ), RG, RS and
/// RB that is > 0.  State: the body diode's voltage of the last iteration; the G-S, G-D and body diode charges with
/// their derivatives.
class VdmosDevice final : public Device {
public:
    explicit VdmosDevice(Component c) : Device(std::move(c)) {}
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
    struct Channel {
        double id = 0, dVgs = 0, dVds = 0;   ///< the current from d' to s' and its slopes, device polarity
    };
    bool quasi() const { return comp.get("rq") > 0 && comp.get("vq") > 0; }
    bool drainNode() const { return comp.get("rd") > 0 || quasi(); }
    Channel channel(double vgs, double vds) const;
    /// The current from d to d' for v = v(d) - v(d'), and its slopes by v and by v(d) - v(s); device polarity.
    void drainResistance(double v, double vdsPins, double& i, double& g, double& gx) const;
    void gateDrain(double vgd, double& q, double& c) const;
    void body(double v, double& i, double& g) const;   ///< the junction's current, RB not in it
    void bodyCharge(double v, double i, double g, double& q, double& c) const;
    double at(const double* x, int u) const { return u < 0 ? 0.0 : s_ * x[u]; }

    double s_ = 1, vth_ = 0, beta_ = 0, lambda_ = 0, theta_ = 0, mtr_ = 1, slope_ = 0.1, shift_ = 0;
    double rd_ = 0, rq_ = 0, vq_ = 0, grg_ = 0, grs_ = 0, grb_ = 0, grds_ = 0;
    double cgs_ = 0, cgdmin_ = 0, cgdmax_ = 0, a_ = 1;
    double is_ = 0, nVt_ = 0, nbVt_ = 0, vcrit_ = 0, bv_ = 0, cjo_ = 0, vj_ = 0.8, m_ = 0.5, fc_ = 0.5, tt_ = 0;
    int q_ = 0;
    int ip_[3] = { -1, -1, -1 }, anode_ = -1;   ///< d', g', s'; the body diode's anode
    int slots_[3][3] = {}, sdx_[4] = {};
    detail::TwoTerm tRd_, tRg_, tRs_, tRb_, tRds_, tBody_;
};

}  // namespace ohm::sim
