// src/core/sim_tf.cpp - the small-signal transfer function (.tf) at the operating point, and the impedances an AC
// sweep can add: the one the source sees and the one at the output port with the source at rest.
#include "sim_analysis.h"

#include <algorithm>
#include <complex>
#include <numbers>
#include <string>
#include <vector>

namespace ohm {
namespace sim {
namespace {

using cd = std::complex<double>;

cd nodeV(const std::vector<cd>& y, int u) { return u >= 0 ? y[static_cast<size_t>(u)] : cd(0.0, 0.0); }

AcLoad loadFor(System& s, const std::vector<double>& x, const Device* src, double f) {
    AcLoad al;
    al.omega = 2.0 * std::numbers::pi * f;
    al.source = src;
    al.x = x.data();
    al.state = s.now.data();
    al.A = nullptr;   // the currents only read the solution
    return al;
}

/// The output of a solution: v(out) - v(ref), or the current of the output part.
cd outputOf(System& s, const Analysis& a, const std::vector<double>& x, const Device* src, double f, const std::vector<cd>& y) {
    if (a.outputCurrent) {
        const AcLoad al = loadFor(s, x, src, f);
        return s.devices[static_cast<size_t>(s.deviceIndex.at(a.output))]->currentAC(al, y.data());
    }
    return nodeV(y, s.nodeIndex.at(a.output)) - (a.outputRef.empty() ? cd(0.0, 0.0) : nodeV(y, s.nodeIndex.at(a.outputRef)));
}

/// The impedance the source sees, from the solution it excites: a V source's 1 V over the current it gives the
/// circuit, an I source's voltage over its 1 A.
cd inputImpedance(System& s, const std::vector<double>& x, const Device& src, double f, const std::vector<cd>& y) {
    if (src.comp.type == "I") return nodeV(y, src.pins[1]) - nodeV(y, src.pins[0]);
    const AcLoad al = loadFor(s, x, &src, f);
    const cd i = -src.currentAC(al, y.data());   // into the circuit at the + pin
    return std::abs(i) > 0 ? 1.0 / i : cd(1e20, 0.0);
}

/// The impedance at the output port with the source at rest (a V source shorted, an I source open): 1 A into the
/// output node and out of the reference.
cd portImpedance(SparseLU<cd>& lu, std::vector<cd>& rhs, int out, int ref) {
    std::fill(rhs.begin(), rhs.end(), cd(0.0, 0.0));
    if (out >= 0) rhs[static_cast<size_t>(out)] += 1.0;
    if (ref >= 0) rhs[static_cast<size_t>(ref)] -= 1.0;
    lu.solve(rhs);
    return nodeV(rhs, out) - nodeV(rhs, ref);
}

}  // namespace

Dataset runTF(System& s, const Analysis& a) {
    const Device& src = *s.devices[static_cast<size_t>(s.deviceIndex.at(a.source))];
    std::vector<double> x(static_cast<size_t>(s.dim()), 0.0);
    operatingPoint(s, x);
    SparseLU<cd> lu(s.pattern());
    acFactor(s, lu, src, x, 0.0);   // the AC matrix at 0 Hz is the DC one, linearised
    std::vector<cd> y(static_cast<size_t>(s.dim()), cd(0.0, 0.0));
    src.exciteAC(y.data());
    lu.solve(y);

    Dataset d;
    d.type = Analysis::Type::TF;
    d.x = { 0.0 };
    d.totals.emplace_back("input_impedance", inputImpedance(s, x, src, 0.0, y).real());
    if (!a.outputCurrent) {
        std::vector<cd> rhs(y.size());
        const int ref = a.outputRef.empty() ? -1 : s.nodeIndex.at(a.outputRef);
        d.totals.emplace_back("output_impedance", portImpedance(lu, rhs, s.nodeIndex.at(a.output), ref).real());
    }
    d.totals.emplace_back("transfer_function", outputOf(s, a, x, &src, 0.0, y).real());
    return d;
}

void addImpedances(System& s, const Analysis& a, const std::vector<double>& x, const std::vector<std::vector<cd>>& solutions, Dataset& d) {
    const Device& src = *s.devices[static_cast<size_t>(s.deviceIndex.at(a.source))];
    const int out = s.nodeIndex.at(a.output), ref = a.outputRef.empty() ? -1 : s.nodeIndex.at(a.outputRef);
    Signal zin{ "Zin(" + a.source + ")", "Ohm", {}, {} };
    Signal zout{ "Zout(" + a.output + (a.outputRef.empty() ? "" : "," + a.outputRef) + ")", "Ohm", {}, {} };
    SparseLU<cd> lu(s.pattern());
    std::vector<cd> rhs(static_cast<size_t>(s.dim()));
    for (size_t k = 0; k < d.x.size(); ++k) {
        const cd zi = inputImpedance(s, x, src, d.x[k], solutions[k]);
        acFactor(s, lu, src, x, d.x[k]);
        const cd zo = portImpedance(lu, rhs, out, ref);
        zin.re.push_back(zi.real());
        zin.im.push_back(zi.imag());
        zout.re.push_back(zo.real());
        zout.im.push_back(zo.imag());
    }
    d.signals.push_back(std::move(zin));
    d.signals.push_back(std::move(zout));
    std::sort(d.signals.begin(), d.signals.end(), [](const Signal& p, const Signal& q) { return p.name < q.name; });
}

}  // namespace sim
}  // namespace ohm
