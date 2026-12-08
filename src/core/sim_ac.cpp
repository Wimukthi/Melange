// src/core/sim_ac.cpp - the small-signal AC sweep around the operating point.
#include <complex>  // before sim_system.h: solveDense needs std::abs for complex numbers
#include "sim_system.h"

#include <cmath>
#include <limits>
#include <numbers>

namespace ohm {

AcResult solveAC(const Circuit& c, const std::string& source, const std::vector<double>& freqs) {
    sim::System s(c);
    auto it = s.deviceIndex.find(source);
    if (it == s.deviceIndex.end()) throw CircuitError("There is no part named " + source);
    const sim::Device& src = s.devices[static_cast<size_t>(it->second)];
    if (src.c.kind != Kind::V && src.c.kind != Kind::I)
        throw CircuitError(source + " is not a voltage or current source");

    // The operating point first: it gives the linearisation point of every nonlinear device.
    std::vector<double> x(static_cast<size_t>(s.dim()), 0.0);
    sim::operatingPoint(s, x);

    const int n = s.dim();
    std::vector<std::complex<double>> A(static_cast<size_t>(n) * static_cast<size_t>(n));
    std::vector<std::complex<double>> b(static_cast<size_t>(n));
    std::vector<double> Areal(static_cast<size_t>(n) * static_cast<size_t>(n)), breal(static_cast<size_t>(n));

    std::vector<std::string> names(static_cast<size_t>(s.nodeCount()));
    for (const auto& [name, idx] : s.nodeIndex)
        if (idx >= 0) names[static_cast<size_t>(idx)] = name;

    AcResult result;
    result.freqs = freqs;
    for (const std::string& nm : names) {
        result.db[nm].reserve(freqs.size());
        result.phaseDeg[nm].reserve(freqs.size());
    }
    result.db["0"].reserve(freqs.size());
    result.phaseDeg["0"].reserve(freqs.size());

    for (const double f : freqs) {
        const double w = 2.0 * std::numbers::pi * f;
        // One stamp at the operating point in DC mode: that real matrix is the AC matrix except for
        // the reactive parts, which are complex.
        sim::Pass p;
        p.mode = sim::Pass::Mode::DC;
        p.t = 0;
        p.gmin = sim::kGmin;
        p.sourceScale = 1;
        bool limited = false;
        s.stamp(p, x, Areal, breal, limited);
        for (size_t k = 0; k < A.size(); ++k) A[k] = Areal[k];

        auto addA = [&A, n](int row, int col, const std::complex<double>& v) {
            if (row >= 0 && col >= 0) A[static_cast<size_t>(row) * static_cast<size_t>(n) + col] += v;
        };
        for (const sim::Device& d : s.devices) {
            if (d.c.kind == Kind::C) {
                const std::complex<double> y(0.0, w * d.c.value);  // a capacitor adds j*w*C like a conductance
                const int a = d.p[0], z = d.p[1];
                addA(a, a, y);
                addA(z, z, y);
                addA(a, z, -y);
                addA(z, a, -y);
            } else if (d.c.kind == Kind::L) {
                addA(d.br, d.br, std::complex<double>(0.0, -w * d.c.value));
            }
        }

        // The right side is zero except for the chosen source.
        std::fill(b.begin(), b.end(), std::complex<double>(0.0, 0.0));
        if (src.c.kind == Kind::V) {
            b[static_cast<size_t>(src.br)] = 1.0;
        } else {
            if (src.p[0] >= 0) b[static_cast<size_t>(src.p[0])] = -1.0;
            if (src.p[1] >= 0) b[static_cast<size_t>(src.p[1])] = 1.0;
        }

        if (!sim::solveDense(A, b, n))
            throw CircuitError("The AC analysis is singular at " + std::to_string(f) + " Hz");

        for (int k = 0; k < s.nodeCount(); ++k) {
            const std::complex<double> v = b[static_cast<size_t>(k)];
            double phase = std::atan2(v.imag(), v.real()) * 180.0 / std::numbers::pi;
            if (phase <= -180.0) phase = 180.0;  // the phase is in (-180, 180]
            result.db[names[static_cast<size_t>(k)]].push_back(20.0 * std::log10(std::abs(v)));
            result.phaseDeg[names[static_cast<size_t>(k)]].push_back(phase);
        }
        result.db["0"].push_back(-std::numeric_limits<double>::infinity());
        result.phaseDeg["0"].push_back(0.0);
    }
    return result;
}

}  // namespace ohm