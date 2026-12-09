// src/core/sim_dev_opamp.cpp - the op-amp: out = gain * (in+ - in-), limited to vmin..vmax,
// no input current and no output resistance.
#include "sim_devices.h"

#include <cmath>

namespace ohm::sim {

void OpAmpDevice::read() {
    gain_ = comp.get("gain");
    vmax_ = comp.get("vmax");
    vmin_ = comp.get("vmin");
}

void OpAmpDevice::setup(Setup& s) {
    sOBr_ = s.slot(pins[0], branches[0]);  // the branch current leaves the output node inside the op-amp
    sBrO_ = s.slot(branches[0], pins[0]);  // the row of the branch: vout - gain*(vin+ - vin-) = 0
    sBrI_ = s.slot(branches[0], pins[1]);
    sBrM_ = s.slot(branches[0], pins[2]);
}

void OpAmpDevice::load(Load& l) {
    l.add(sOBr_, 1.0);
    l.add(sBrO_, 1.0);
    const double diff = l.v(pins[1]) - l.v(pins[2]);
    if (l.pass->snapOpAmps) {
        // Positive feedback (comparators, relaxation oscillators) makes Newton jump for ever between
        // the linear region and a limit; with snapOpAmps the output sits at the rail its inputs
        // demand in every iteration, never in the linear region.
        l.rhsAdd(branches[0], diff > 0 ? vmax_ : vmin_);
    } else {
        const double want = gain_ * diff;
        if (want >= vmin_ && want <= vmax_) {
            l.add(sBrI_, -gain_);
            l.add(sBrM_, gain_);
        } else {
            l.rhsAdd(branches[0], want < vmin_ ? vmin_ : vmax_);
        }
    }
}

double OpAmpDevice::current(const Load& l) const { return -l.v(branches[0]); }

bool OpAmpDevice::snaps() const { return true; }

bool OpAmpDevice::snapHolds(const double* x) const {
    const int o = pins[0];
    const double vout = o >= 0 ? x[o] : 0.0;
    const double diff = (pins[1] >= 0 ? x[pins[1]] : 0.0) - (pins[2] >= 0 ? x[pins[2]] : 0.0);
    const double want = gain_ * diff;
    // The snap pass leaves every output exactly at a rail; the rail is a true solution only when
    // the unlimited output would sit beyond it.
    if (std::fabs(vout - vmax_) <= 1e-9 * (1.0 + std::fabs(vout))) return want >= vmax_;
    return want <= vmin_;
}

std::complex<double> OpAmpDevice::currentAC(const AcLoad&, const std::complex<double>* xac) const {
    return -xac[branches[0]];
}

}  // namespace ohm::sim