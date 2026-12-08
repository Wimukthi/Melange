// src/core/sim_devices.h - the nonlinear device models as plain functions.  Internal to the simulator core.
// Every function returns the currents INTO the pins and the derivatives of those currents with respect to
// the device's own junction voltages.  Stamping into the matrix happens in sim_system.cpp.
#pragma once
#include "sim_system.h"  // kVt

namespace ohm::sim {

/// Throws CircuitError when the component is malformed; used by System and by Simulator::update.
void validateComponent(const Component& comp);

}  // namespace ohm::sim

namespace ohm::sim::detail {

/// Currents into the pins and the derivatives dI_k/d(v_junction)_m.
/// A device has at most three pins and at most two junction voltages (a BJT's vbe/vbc, an NMOS's vgs/vds).
struct DeviceResult {
    double i[3] = {0, 0, 0};
    double g[3][2] = {{0, 0}, {0, 0}, {0, 0}};
};

/// exp(x) for x < 80, continued as a straight line above that, so no exponential overflows.
double safeExp(double x);

/// The slope of safeExp at x.
double safeExpSlope(double x);

/// SPICE pnjlim: limits a new junction voltage so that the exponential cannot jump too far in one Newton
/// step.  `vold` is the junction voltage of the previous iteration, `limited` reports that a limit kicked in.
double limitJunction(double vnew, double vold, double nVt, double vcrit, bool& limited);

/// The critical voltage of a junction: nVt*ln(nVt/(sqrt(2)*Is)).
double criticalVoltage(double is, double nVt);

/// Diode between anode (pin 0) and cathode (pin 1), v = vAnode - vCathode.
DeviceResult diode(double v, double is, double nVt);

/// BJT, Ebers-Moll transport form.  vbe and vbc already carry the polarity of the device
/// (for a PNP they are negated node differences) and the returned currents are the currents into
/// collector, base and emitter with the sign rules of ohm::Solution (negated for a PNP).
DeviceResult bjt(double vbe, double vbc, double is, double beta, double betaR, bool pnp);

/// NMOS level 1, pins {drain, gate, source}, vgs = Vg - Vs, vds = Vd - Vs; a negative vds means
/// drain and source are swapped and the currents come out negated accordingly.
DeviceResult nmos(double vgs, double vds, double vth, double kp);

}  // namespace ohm::sim::detail