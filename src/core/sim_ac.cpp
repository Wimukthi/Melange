// src/core/sim_ac.cpp - the small-signal AC sweep around the operating point.  The sweep itself
// lives in sim_analysis_ac.cpp and is shared with run(), so that there is one AC implementation.
#include "sim_analysis.h"

#include <cmath>
#include <complex>
#include <cstddef>
#include <limits>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

namespace ohm {

AcResult solveAC(const Circuit& c, const std::string& source, const std::vector<double>& freqs) {
    sim::System s(c);
    const auto it = s.deviceIndex.find(source);
    if (it == s.deviceIndex.end()) throw CircuitError("There is no part named " + source);
    const sim::Device& src = *s.devices[static_cast<size_t>(it->second)];
    if (src.comp.type != "V" && src.comp.type != "I")
        throw CircuitError(source + " is not a voltage or current source");

    // The operating point first: it gives the linearisation point of every nonlinear device.
    std::vector<double> x(static_cast<size_t>(s.dim()), 0.0);
    sim::operatingPoint(s, x);

    const std::vector<std::vector<std::complex<double>>> solutions = sim::acSolutions(s, src, freqs, x);

    std::vector<std::string> names(static_cast<size_t>(s.outerNodeCount()));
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

    for (const std::vector<std::complex<double>>& z : solutions) {
        for (int k = 0; k < s.outerNodeCount(); ++k) {
            const std::complex<double> v = z[static_cast<size_t>(k)];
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