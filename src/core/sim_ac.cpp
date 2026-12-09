// src/core/sim_ac.cpp - the small-signal AC sweep around the operating point.
#include "sim_system.h"

#include <cmath>
#include <complex>
#include <cstddef>
#include <limits>
#include <memory>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

namespace ohm {

AcResult solveAC(const Circuit& c, const std::string& source, const std::vector<double>& freqs) {
    sim::System s(c);
    const auto it = s.deviceIndex.find(source);
    if (it == s.deviceIndex.end()) throw CircuitError("There is no part named " + source);
    sim::Device& src = *s.devices[static_cast<size_t>(it->second)];
    if (src.comp.type != "V" && src.comp.type != "I")
        throw CircuitError(source + " is not a voltage or current source");

    // The operating point first: it gives the linearisation point of every nonlinear device.
    std::vector<double> x(static_cast<size_t>(s.dim()), 0.0);
    sim::operatingPoint(s, x);

    const int n = s.dim();
    std::vector<std::complex<double>> zrhs(static_cast<size_t>(n), std::complex<double>(0.0, 0.0));
    sim::SparseLU<std::complex<double>> zlu(s.pattern());  // made once from the same pattern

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
        // One load at the operating point in DC mode: that real matrix is the AC matrix except for
        // the reactive parts, which are complex.
        sim::Pass p;
        p.mode = sim::Pass::Mode::DC;
        p.t = 0;
        p.gmin = sim::kGmin;
        p.sourceScale = 1;
        bool limited = false;
        s.load(p, x, limited);
        const std::vector<double>& real = s.matrix().values();
        std::complex<double>* const A = zlu.values().data();
        for (size_t k = 0; k < real.size(); ++k) A[k] = std::complex<double>(real[k], 0.0);

        sim::AcLoad al;
        al.omega = 2.0 * std::numbers::pi * f;
        al.source = &src;
        al.x = x.data();
        al.state = s.now.data();
        al.A = A;
        for (const std::unique_ptr<sim::Device>& d : s.devices) d->loadAC(al);

        std::fill(zrhs.begin(), zrhs.end(), std::complex<double>(0.0, 0.0));
        src.exciteAC(zrhs.data());

        if (!zlu.factor()) {
            const int k = zlu.singularUnknown();
            throw CircuitError(k >= 0 ? s.unknownNames[static_cast<size_t>(k)] + " cannot be solved at " +
                                              std::to_string(f) + " Hz"
                                      : "The AC analysis is singular at " + std::to_string(f) + " Hz");
        }
        zlu.solve(zrhs);

        for (int k = 0; k < s.nodeCount(); ++k) {
            const std::complex<double> v = zrhs[static_cast<size_t>(k)];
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