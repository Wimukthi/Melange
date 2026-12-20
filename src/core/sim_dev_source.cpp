// src/core/sim_dev_source.cpp - the independent sources: the voltage source and the current source.
#include "sim_devices.h"

#include <algorithm>
#include <cmath>

#include "sim_wave.h"

namespace ohm::sim {

// -------------------------------------------------------------------------------- voltage source

void VoltageSourceDevice::read() {
    wave_ = comp.wave();
    ilim_ = comp.get("ilim");
    // Beyond the limit the voltage falls steeply: all of it for 1 % more current, as a bench supply's constant-current mode.
    const double vmax = std::abs(comp.get("offset")) + std::abs(comp.get("amplitude")) + std::abs(comp.get("v1")) + std::abs(comp.get("v2"));
    rk_ = ilim_ > 0 ? 100.0 * std::max(1.0, vmax) / ilim_ : 0.0;
}

void VoltageSourceDevice::setup(Setup& s) {
    const int br = branches[0];
    sAB_ = s.slot(pins[0], br);  // the branch current leaves node a ...
    sBB_ = s.slot(pins[1], br);  // ... and enters node b
    sBA_ = s.slot(br, pins[0]);  // the row of the branch: va - vb = the waveform
    sBC_ = s.slot(br, pins[1]);
    sBr_ = ilim_ > 0 ? s.slot(br, br) : -1;   // the current limit's slope, only for a source with one (a limit set later waits for a restart)
}

void VoltageSourceDevice::load(Load& l) {
    const double v = l.pass->sourceScale * waveAt(wave_, l.pass->t);
    l.add(sAB_, 1.0);
    l.add(sBB_, -1.0);
    l.add(sBA_, 1.0);
    l.add(sBC_, -1.0);
    // With a limit, the row is va - vb - rk * over(i) = v, over(i) the current beyond +-ilim (0 within it): the
    // drop of a source resistance rk that is only there past the limit.  Linearised at the guess.
    const double i0 = l.v(branches[0]);
    if (ilim_ > 0 && sBr_ >= 0 && std::abs(i0) > ilim_) {
        const double over = i0 > 0 ? i0 - ilim_ : i0 + ilim_;
        l.add(sBr_, -rk_);
        l.rhsAdd(branches[0], v + rk_ * (over - i0));
    } else {
        l.rhsAdd(branches[0], v);
    }
}

double VoltageSourceDevice::current(const Load& l) const { return l.v(branches[0]); }

bool VoltageSourceDevice::exciteAC(std::complex<double>* rhs) const {
    rhs[branches[0]] = 1.0;  // the only excitation: one volt across the source
    return true;
}

std::complex<double> VoltageSourceDevice::currentAC(const AcLoad&, const std::complex<double>* xac) const {
    return detail::acV(xac, branches[0]);
}

// -------------------------------------------------------------------------------- current source

void CurrentSourceDevice::read() { wave_ = comp.wave(); }

void CurrentSourceDevice::setup(Setup&) {}  // no slots, no state

void CurrentSourceDevice::load(Load& l) {
    const double i = l.pass->sourceScale * waveAt(wave_, l.pass->t);
    l.rhsAdd(pins[0], -i);  // the current leaves node a ...
    l.rhsAdd(pins[1], i);  // ... and enters node b
}

double CurrentSourceDevice::current(const Load& l) const {
    return l.pass->sourceScale * waveAt(wave_, l.pass->t);
}

bool CurrentSourceDevice::exciteAC(std::complex<double>* rhs) const {
    if (pins[0] >= 0) rhs[pins[0]] = -1.0;  // the current a -> b through the source leaves a ...
    if (pins[1] >= 0) rhs[pins[1]] = 1.0;  // ... and enters b
    return true;
}

std::complex<double> CurrentSourceDevice::currentAC(const AcLoad& l, const std::complex<double>*) const {
    return l.source == this ? std::complex<double>(1.0, 0.0) : std::complex<double>(0.0, 0.0);
}

}  // namespace ohm::sim