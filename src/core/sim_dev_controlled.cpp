// src/core/sim_dev_controlled.cpp - the controlled sources E G F H and the inductor coupling K, as in SPICE.
//   E out+ out- in+ in-: v(out+) - v(out-) = gain (v(in+) - v(in-)), a branch current like a V.
//   G out+ out- in+ in-: gm (v(in+) - v(in-)) flows from out+ through the source to out-.
//   F out+ out- (V): gain * I(V) flows from out+ through the source to out-.
//   H out+ out- (V): v(out+) - v(out-) = r * I(V), a branch current.
//   K (L1, L2): mutual inductance k sqrt(L1 L2), loaded by the inductors themselves.
#include "sim_devices.h"

#include <cmath>

namespace ohm::sim {
namespace {

/// The device that comp.refs[k] names, of one of the types given, or a CircuitError naming the problem.
Device& findRef(System& s, const Device& d, size_t k, std::initializer_list<const char*> types, const char* what) {
    const std::string& name = d.comp.refs[k];
    const auto it = s.deviceIndex.find(name);
    if (it == s.deviceIndex.end()) throw CircuitError(d.comp.id + ": there is no part " + name);
    Device& other = *s.devices[static_cast<size_t>(it->second)];
    for (const char* t : types)
        if (other.comp.type == t) return other;
    throw CircuitError(d.comp.id + ": " + name + " is not " + what);
}

}  // namespace

void ControlledDevice::link(System& s) {
    if (comp.type == "F" || comp.type == "H") ctrl_ = findRef(s, *this, 0, { "V" }, "a voltage source").branches[0];
}

void ControlledDevice::read() {
    const std::string& t = comp.type;
    kind_ = t == "E" ? Kind::E : t == "G" ? Kind::G : t == "F" ? Kind::F : Kind::H;
    k_ = comp.get(t == "E" || t == "F" ? "gain" : t == "G" ? "gm" : "r");
}

void ControlledDevice::setup(Setup& s) {
    const std::string& t = comp.type;
    if (t == "E") {
        const int br = branches[0];
        s_[0] = s.slot(pins[0], br); s_[1] = s.slot(pins[1], br);
        s_[2] = s.slot(br, pins[0]); s_[3] = s.slot(br, pins[1]);
        s_[4] = s.slot(br, pins[2]); s_[5] = s.slot(br, pins[3]);
    } else if (t == "G") {
        s_[0] = s.slot(pins[0], pins[2]); s_[1] = s.slot(pins[0], pins[3]);
        s_[2] = s.slot(pins[1], pins[2]); s_[3] = s.slot(pins[1], pins[3]);
    } else if (t == "F") {
        s_[0] = s.slot(pins[0], ctrl_); s_[1] = s.slot(pins[1], ctrl_);
    } else {   // H
        const int br = branches[0];
        s_[0] = s.slot(pins[0], br); s_[1] = s.slot(pins[1], br);
        s_[2] = s.slot(br, pins[0]); s_[3] = s.slot(br, pins[1]);
        s_[4] = s.slot(br, ctrl_);
    }
}

void ControlledDevice::load(Load& l) {
    if (kind_ == Kind::E) {
        l.add(s_[0], 1.0); l.add(s_[1], -1.0);
        l.add(s_[2], 1.0); l.add(s_[3], -1.0);
        l.add(s_[4], -k_); l.add(s_[5], k_);
    } else if (kind_ == Kind::G) {
        l.add(s_[0], k_); l.add(s_[1], -k_);
        l.add(s_[2], -k_); l.add(s_[3], k_);
    } else if (kind_ == Kind::F) {
        l.add(s_[0], k_); l.add(s_[1], -k_);
    } else {
        l.add(s_[0], 1.0); l.add(s_[1], -1.0);
        l.add(s_[2], 1.0); l.add(s_[3], -1.0);
        l.add(s_[4], -k_);
    }
}

double ControlledDevice::current(const Load& l) const {
    if (kind_ == Kind::E || kind_ == Kind::H) return l.v(branches[0]);
    if (kind_ == Kind::G) return k_ * (l.v(pins[2]) - l.v(pins[3]));
    return k_ * l.v(ctrl_);
}

std::complex<double> ControlledDevice::currentAC(const AcLoad&, const std::complex<double>* xac) const {
    if (kind_ == Kind::E || kind_ == Kind::H) return detail::acV(xac, branches[0]);
    if (kind_ == Kind::G) return k_ * (detail::acV(xac, pins[2]) - detail::acV(xac, pins[3]));
    return k_ * detail::acV(xac, ctrl_);
}

double InductorDevice::mutual(const Coupling& c) const { return c.k->k() * std::sqrt(l_ * c.other->l_); }

void CouplingDevice::link(System& s) {
    auto& a = static_cast<InductorDevice&>(findRef(s, *this, 0, { "L" }, "an inductor"));
    auto& b = static_cast<InductorDevice&>(findRef(s, *this, 1, { "L" }, "an inductor"));
    if (&a == &b) throw CircuitError(comp.id + ": an inductor cannot be coupled to itself");
    a.couple(&b, this);
    b.couple(&a, this);
}

}  // namespace ohm::sim
