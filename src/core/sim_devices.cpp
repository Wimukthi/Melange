// src/core/sim_devices.cpp - the nonlinear device models: currents and derivatives, no matrix.
#include "sim_devices.h"

#include <cmath>

namespace ohm::sim::detail {

double safeExp(double x) {
    constexpr double kCap = 80.0;
    if (x < kCap) return std::exp(x);
    const double e = std::exp(kCap);
    return e * (1.0 + (x - kCap));  // straight-line continuation of exp at x = 80
}

double safeExpSlope(double x) {
    constexpr double kCap = 80.0;
    return x < kCap ? std::exp(x) : std::exp(kCap);
}

double limitJunction(double vnew, double vold, double nVt, double vcrit, bool& limited) {
    if (vnew > vcrit && std::fabs(vnew - vold) > 2.0 * nVt) {
        if (vold > 0.0) {
            const double arg = 1.0 + (vnew - vold) / nVt;
            vnew = arg > 0.0 ? vold + nVt * std::log(arg) : vcrit;
        } else {
            vnew = nVt * std::log(vnew / nVt);
        }
        limited = true;
    }
    return vnew;
}

double criticalVoltage(double is, double nVt) {
    return nVt * std::log(nVt / (std::sqrt(2.0) * is));
}

DeviceResult diode(double v, double is, double nVt) {
    DeviceResult r;
    const double e = safeExp(v / nVt);
    const double g = is / nVt * safeExpSlope(v / nVt);
    r.i[0] = is * (e - 1.0);  // into the anode
    r.i[1] = -r.i[0];         // into the cathode
    r.g[0][0] = g;
    r.g[1][0] = -g;
    return r;
}

DeviceResult bjt(double vbe, double vbc, double is, double beta, double betaR, bool pnp) {
    // vbe and vbc already carry the polarity of the device: for a PNP they are the negated node
    // differences, so the NPN formulas below apply to them unchanged.  Negating the three currents
    // also negates the conductances with respect to those same junction voltages, because
    // d(-I)/dv = -dI/dv.  That negated pair is the Jacobian the stamp needs; keeping the NPN
    // conductances instead would make the base row of a conducting PNP negative and drive Newton
    // into oscillation between a limited and an unlimited state.
    const double gif = is / kVt * safeExpSlope(vbe / kVt);
    const double gir = is / kVt * safeExpSlope(vbc / kVt);
    const double ifwd = is * (safeExp(vbe / kVt) - 1.0);
    const double irev = is * (safeExp(vbc / kVt) - 1.0);
    const double ic = ifwd - irev * (1.0 + 1.0 / betaR);
    const double ib = ifwd / beta + irev / betaR;
    const double ie = -(ic + ib);
    const double dicDb = gif, dicDc = -gir * (1.0 + 1.0 / betaR);
    const double dibDb = gif / beta, dibDc = gir / betaR;
    const double sign = pnp ? -1.0 : 1.0;
    DeviceResult r;
    r.i[0] = sign * ic;  // into the collector
    r.i[1] = sign * ib;  // into the base
    r.i[2] = sign * ie;  // into the emitter
    r.g[0][0] = sign * dicDb;  r.g[0][1] = sign * dicDc;
    r.g[1][0] = sign * dibDb;  r.g[1][1] = sign * dibDc;
    r.g[2][0] = -sign * (dicDb + dibDb);  r.g[2][1] = -sign * (dicDc + dibDc);
    return r;
}

DeviceResult nmos(double vgs, double vds, double vth, double kp) {
    DeviceResult r;
    if (vds < 0.0) {
        // Drain and source are swapped: evaluate as if the pins were {s, g, d} and negate.
        const DeviceResult s = nmos(vgs - vds, -vds, vth, kp);
        r.i[0] = -s.i[0];  // into the real drain
        r.i[1] = 0.0;
        r.i[2] = s.i[0];   // into the real source
        // vgs' = vgs - vds and vds' = -vds, so the chain rule gives:
        r.g[0][0] = -s.g[0][0];
        r.g[0][1] = s.g[0][0] + s.g[0][1];
        r.g[2][0] = s.g[0][0];
        r.g[2][1] = -s.g[0][0] - s.g[0][1];
        return r;
    }
    const double vov = vgs - vth;
    if (vov <= 0.0) return r;  // cutoff: no current, no conductance
    double id, didvgs, didvds;
    if (vds < vov) {  // triode
        id = kp * (vov - vds * 0.5) * vds;
        didvgs = kp * vds;
        didvds = kp * (vov - vds);
    } else {  // saturation
        id = kp * 0.5 * vov * vov;
        didvgs = kp * vov;
        didvds = 0.0;
    }
    r.i[0] = id;   // into the drain
    r.i[2] = -id;  // into the source
    r.g[0][0] = didvgs;
    r.g[0][1] = didvds;
    r.g[2][0] = -didvgs;
    r.g[2][1] = -didvds;
    return r;
}

}  // namespace ohm::sim::detail