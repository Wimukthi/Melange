// src/core/sim_analysis_ac.cpp - the AC sweep of run(): the small-signal solutions per frequency,
// shared with solveAC so that there is one AC implementation.
#include "sim_analysis.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <memory>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

namespace ohm {

void sim::acLoad(sim::System& s, std::vector<std::complex<double>>& values, const sim::Device& src, const std::vector<double>& x, double f) {
    // One load at the operating point in DC mode: that real matrix is the AC matrix except for the reactive parts,
    // which are complex.
    sim::Pass p;
    p.mode = sim::Pass::Mode::DC;
    p.t = 0;
    p.gmin = sim::kGmin;
    p.sourceScale = 1;
    bool limited = false;
    s.load(p, x, limited);
    const std::vector<double>& real = s.matrix().values();
    values.resize(real.size());
    std::complex<double>* const A = values.data();
    for (size_t k = 0; k < real.size(); ++k) A[k] = std::complex<double>(real[k], 0.0);

    sim::AcLoad al;
    al.omega = 2.0 * std::numbers::pi * f;
    al.source = &src;
    al.x = x.data();
    al.state = s.now.data();
    al.A = A;
    for (const std::unique_ptr<sim::Device>& d : s.devices) d->loadAC(al);
}

void sim::acFactor(sim::System& s, sim::SparseLU<std::complex<double>>& lu, const sim::Device& src, const std::vector<double>& x, double f) {
    acLoad(s, lu.values(), src, x, f);
    if (!lu.factor()) {
        const int k = lu.singularUnknown();
        throw CircuitError(k >= 0 ? s.unknownNames[static_cast<size_t>(k)] + " cannot be solved at " + std::to_string(f) + " Hz"
                                  : "The AC analysis is singular at " + std::to_string(f) + " Hz");
    }
}

std::vector<std::vector<std::complex<double>>> sim::acSolutions(sim::System& s, const sim::Device& src,
                                                                const std::vector<double>& freqs,
                                                                const std::vector<double>& x) {
    std::vector<std::complex<double>> zrhs(static_cast<size_t>(s.dim()));
    sim::SparseLU<std::complex<double>> zlu(s.pattern());  // made once from the same pattern
    std::vector<std::vector<std::complex<double>>> out;
    out.reserve(freqs.size());
    for (const double f : freqs) {
        acFactor(s, zlu, src, x, f);
        std::fill(zrhs.begin(), zrhs.end(), std::complex<double>(0.0, 0.0));
        src.exciteAC(zrhs.data());
        zlu.solve(zrhs);
        out.push_back(zrhs);
    }
    return out;
}

Dataset sim::runAC(sim::System& s, const Analysis& a, const std::vector<SavedSignal>& signals,
                   const RunControl& control) {
    const std::vector<double> freqs = sweepValues(a.sweep);
    const auto it = s.deviceIndex.find(a.source);
    if (it == s.deviceIndex.end()) throw CircuitError("There is no part named " + a.source);
    const sim::Device& src = *s.devices[static_cast<size_t>(it->second)];

    // The operating point first: it gives the linearisation point of every nonlinear device.
    std::vector<double> x(static_cast<size_t>(s.dim()), 0.0);
    sim::operatingPoint(s, x);
    const std::vector<std::vector<std::complex<double>>> solutions = acSolutions(s, src, freqs, x);

    Dataset d;
    d.type = Analysis::Type::AC;
    d.xName = "frequency";
    d.xUnit = "Hz";
    d.x = freqs;
    d.signals.resize(signals.size());
    for (size_t k = 0; k < signals.size(); ++k) {
        d.signals[k].name = signals[k].name;
        d.signals[k].unit = signals[k].current ? "A" : "V";
        d.signals[k].re.reserve(freqs.size());
        d.signals[k].im.reserve(freqs.size());
    }

    for (size_t j = 0; j < freqs.size(); ++j) {
        if (control.cancel && control.cancel->load()) throw Cancelled();
        if (control.progress)
            control.progress->store(static_cast<double>(j) / static_cast<double>(freqs.size()));
        const std::vector<std::complex<double>>& z = solutions[j];
        sim::AcLoad al;
        al.omega = 2.0 * std::numbers::pi * freqs[j];
        al.source = &src;
        al.x = x.data();
        al.state = s.now.data();
        al.A = nullptr;  // the currents read the solution, they add nothing
        for (size_t k = 0; k < signals.size(); ++k) {
            const SavedSignal& sig = signals[k];
            const std::complex<double> v =
                sig.current
                    ? s.devices[static_cast<size_t>(sig.index)]->currentAC(al, z.data())
                    : (sig.index >= 0 ? z[static_cast<size_t>(sig.index)] : std::complex<double>(0.0, 0.0));
            d.signals[k].re.push_back(v.real());
            d.signals[k].im.push_back(v.imag());
        }
    }
    if (!a.output.empty()) addImpedances(s, a, x, solutions, d);
    return d;
}

}  // namespace ohm