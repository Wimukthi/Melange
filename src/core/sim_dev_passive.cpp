// src/core/sim_dev_passive.cpp - the passive devices: resistor, switch, capacitor, inductor.
#include "sim_devices.h"

namespace ohm::sim {

// -------------------------------------------------------------------------------- resistor

void ResistorDevice::read() { g_ = 1.0 / (comp.get("value") * detail::tcFactor(comp.get("tc1"), comp.get("tc2"), temp)); }

void ResistorDevice::setup(Setup& s) { slots_ = detail::twoTermSlots(s, pins[0], pins[1]); }

void ResistorDevice::load(Load& l) { detail::addTwoTerm(l, slots_, g_); }

double ResistorDevice::current(const Load& l) const { return (l.v(pins[0]) - l.v(pins[1])) * g_; }

std::complex<double> ResistorDevice::currentAC(const AcLoad&, const std::complex<double>* xac) const {
    return (detail::acV(xac, pins[0]) - detail::acV(xac, pins[1])) * g_;
}

// -------------------------------------------------------------------------------- switch

void SwitchDevice::read() {
    const bool closed = comp.get("closed") != 0.0;
    g_ = 1.0 / (closed ? kClosed : kOpen);
}

void SwitchDevice::setup(Setup& s) { slots_ = detail::twoTermSlots(s, pins[0], pins[1]); }

void SwitchDevice::load(Load& l) { detail::addTwoTerm(l, slots_, g_); }

double SwitchDevice::current(const Load& l) const { return (l.v(pins[0]) - l.v(pins[1])) * g_; }

std::complex<double> SwitchDevice::currentAC(const AcLoad&, const std::complex<double>* xac) const {
    return (detail::acV(xac, pins[0]) - detail::acV(xac, pins[1])) * g_;
}

// -------------------------------------------------------------------------------- capacitor

void CapacitorDevice::read() {
    c_ = comp.get("value") * detail::tcFactor(comp.get("tc1"), comp.get("tc2"), temp);
    vh_ = comp.get("vh");
}

void CapacitorDevice::setup(Setup& s) {
    slots_ = detail::twoTermSlots(s, pins[0], pins[1]);
    q_ = s.states(2);  // the charge and its derivative
}

void CapacitorDevice::load(Load& l) {
    if (l.pass->mode == Pass::Mode::DC) return;  // open in DC
    const double v = l.v(pins[0]) - l.v(pins[1]);
    l.now[q_] = charge(v);
    const double i = l.integrate(q_);  // the current of this time point, written to l.now[q_ + 1]
    const double g = capAt(v) * l.ag();
    const double fixed = i - g * v;  // the constant part of the companion current
    detail::addTwoTerm(l, slots_, g);
    l.rhsAdd(pins[0], -fixed);
    l.rhsAdd(pins[1], fixed);
}

double CapacitorDevice::current(const Load& l) const {
    return l.pass->mode == Pass::Mode::DC ? 0.0 : l.now[q_ + 1];
}

void CapacitorDevice::startTransient(double* prev, double* x, bool fromOperatingPoint) {
    // From the operating point the charge follows the solved voltage; otherwise the ic value sets it,
    // and the starting guess x carries the same initial voltage.
    const double v0 = fromOperatingPoint
                          ? (pins[0] >= 0 ? x[pins[0]] : 0.0) - (pins[1] >= 0 ? x[pins[1]] : 0.0)
                          : comp.get("ic");
    prev[q_] = charge(v0);
    prev[q_ + 1] = 0.0;
    if (!fromOperatingPoint && v0 != 0) {   // one without an ic leaves the guess of the others alone
        if (pins[0] >= 0) x[pins[0]] = v0;
        if (pins[1] >= 0) x[pins[1]] = 0.0;
    }
}

void CapacitorDevice::loadAC(AcLoad& l) const {
    const double v = (pins[0] >= 0 ? l.x[pins[0]] : 0.0) - (pins[1] >= 0 ? l.x[pins[1]] : 0.0);
    const std::complex<double> y(0.0, l.omega * capAt(v));  // a capacitor adds j*omega*C like a conductance, C at its bias
    l.add(slots_.aa, y);
    l.add(slots_.bb, y);
    l.add(slots_.ab, -y);
    l.add(slots_.ba, -y);
}

std::complex<double> CapacitorDevice::currentAC(const AcLoad& l, const std::complex<double>* xac) const {
    const double v = (pins[0] >= 0 ? l.x[pins[0]] : 0.0) - (pins[1] >= 0 ? l.x[pins[1]] : 0.0);
    return std::complex<double>(0.0, l.omega * capAt(v)) * (detail::acV(xac, pins[0]) - detail::acV(xac, pins[1]));
}

// -------------------------------------------------------------------------------- inductor

void InductorDevice::read() {
    l_ = comp.get("value") * detail::tcFactor(comp.get("tc1"), comp.get("tc2"), temp);
    k_ = comp.get("isat") / 0.6329;   // sech^2(0.6329) = 0.7
}

void InductorDevice::setup(Setup& s) {
    const int br = branches[0];
    sAB_ = s.slot(pins[0], br);  // the branch current leaves node a ...
    sBB_ = s.slot(pins[1], br);  // ... and enters node b
    sBA_ = s.slot(br, pins[0]);  // the row of the branch: va - vb = vL
    sBC_ = s.slot(br, pins[1]);
    sLL_ = s.slot(br, br);  // the companion conductance of the flux
    for (Coupling& c : couplings_) c.slot = s.slot(br, c.other->branches[0]);
    q_ = s.states(2);  // the flux and its derivative
}

void InductorDevice::load(Load& l) {
    const int br = branches[0];
    l.add(sAB_, 1.0);
    l.add(sBB_, -1.0);
    l.add(sBA_, 1.0);
    l.add(sBC_, -1.0);
    if (l.pass->mode == Pass::Mode::DC) {  // shorted in DC: va - vb = 0
        if (l.pass->coil > 0) l.add(sLL_, -l.pass->coil);
        return;
    }
    const double i0 = l.v(br);
    l.now[q_] = flux(i0);  // the flux at the present guess, with the coupled inductors' share
    for (const Coupling& c : couplings_) {
        const double m = mutual(c);
        l.now[q_] += m * l.v(c.other->branches[0]);
        l.add(c.slot, -m * l.ag());
    }
    const double vL = l.integrate(q_);  // the voltage of this time point, written to l.now[q_ + 1]
    // The row of the branch, linearised at the guess: va - vb - ag*slope*i = vL - ag*(flux - slope*i0 + the others' share).
    const double s = slope(i0);
    l.add(sLL_, -s * l.ag());
    l.rhsAdd(br, vL - l.ag() * (l.now[q_] - flux(i0) + s * i0));
}

double InductorDevice::current(const Load& l) const { return l.v(branches[0]); }

void InductorDevice::startTransient(double* prev, double* x, bool fromOperatingPoint) {
    const double i0 = fromOperatingPoint ? x[branches[0]] : comp.get("ic");
    prev[q_] = flux(i0);
    for (const Coupling& c : couplings_)
        prev[q_] += mutual(c) * (fromOperatingPoint ? x[c.other->branches[0]] : c.other->comp.get("ic"));
    prev[q_ + 1] = 0.0;
}

void InductorDevice::loadAC(AcLoad& l) const {
    l.add(sLL_, std::complex<double>(0.0, -l.omega * slope(l.x[branches[0]])));  // v = j*omega*L*i, L at its bias
    for (const Coupling& c : couplings_) l.add(c.slot, std::complex<double>(0.0, -l.omega * mutual(c)));
}

std::complex<double> InductorDevice::currentAC(const AcLoad&, const std::complex<double>* xac) const {
    return detail::acV(xac, branches[0]);
}

}  // namespace ohm::sim