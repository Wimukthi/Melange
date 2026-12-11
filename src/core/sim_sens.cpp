// src/core/sim_sens.cpp - .sens: how much the output moves per unit of each numeric parameter of each part.  As ngspice:
// the parameter is moved a little either way, the circuit's equations are evaluated at the unchanged solution, and the
// change of those residuals, through the solution's own Jacobian, gives the change of the solution.  DC: the
// derivative of the operating point.  AC: the derivative of the small-signal response with the operating point held.
#include "sim_analysis.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace ohm {
namespace sim {
namespace {

using cd = std::complex<double>;

Pass dcPass() {
    Pass p;
    p.mode = Pass::Mode::DC;
    p.t = 0;
    p.gmin = kGmin;
    p.sourceScale = 1;
    return p;
}

/// Loads s at x until nothing is limited (the state then sits at x), so that the matrix is the Jacobian at x.
void loadAt(System& s, const std::vector<double>& x) {
    const Pass p = dcPass();
    bool limited = true;
    for (int k = 0; k < 4 && limited; ++k) s.load(p, x, limited);
}

/// f(x) = A x - rhs of the loaded system: the circuit's equations, zero at its solution.
std::vector<double> residual(System& s, const std::vector<double>& x) {
    loadAt(s, x);
    std::vector<double> r(x.size(), 0.0);
    for (size_t k = 0; k < r.size(); ++k) r[k] = -s.rhs()[k];
    const std::vector<double>& v = s.matrix().values();
    const auto& e = s.pattern().entries();
    for (size_t k = 1; k < e.size(); ++k)
        if (e[k].row >= 0 && e[k].col >= 0) r[static_cast<size_t>(e[k].row)] += v[k] * x[static_cast<size_t>(e[k].col)];
    return r;
}

/// The AC matrix of s at x times y.
std::vector<cd> acTimes(System& s, const std::vector<double>& x, const std::string& source, double f, const std::vector<cd>& y) {
    loadAt(s, x);
    std::vector<cd> m;
    acLoad(s, m, *s.devices[static_cast<size_t>(s.deviceIndex.at(source))], x, f);
    std::vector<cd> out(y.size(), cd(0.0, 0.0));
    const auto& e = s.pattern().entries();
    for (size_t k = 1; k < e.size(); ++k)
        if (e[k].row >= 0 && e[k].col >= 0) out[static_cast<size_t>(e[k].row)] += m[k] * y[static_cast<size_t>(e[k].col)];
    return out;
}

/// One parameter moved by delta: its system, or none when the value is not allowed or changes the circuit's shape.
std::unique_ptr<System> moved(const Circuit& c, size_t part, const std::string& param, double value, int dim) {
    Circuit m = c;
    m.components[part].set(param, value);
    try {
        auto s = std::make_unique<System>(m);
        if (s->dim() == dim) return s;
    } catch (const CircuitError&) {
    }
    return nullptr;
}

struct Param {
    size_t part;
    std::string name, label, unit;
    double value, delta;
};

/// The parameters to move: every numeric one that is not 0 (a 0 can mean "absent", and moving it can add a node), and
/// a source's DC value even at 0.
std::vector<Param> paramsOf(const Circuit& c) {
    std::vector<Param> out;
    for (size_t k = 0; k < c.components.size(); ++k) {
        const Component& comp = c.components[k];
        const TypeInfo* t = findType(comp.type);
        if (t == nullptr || !t->digital.empty()) continue;   // a level does not move with a millionth of a threshold
        for (const ParamDef& pd : t->params) {
            if (pd.rule == ParamDef::Rule::Choice || pd.rule == ParamDef::Rule::Flag) continue;
            const double v = comp.get(pd.name);
            const bool source = (comp.type == "V" || comp.type == "I") && pd.name == "offset";
            if (v == 0 && !source) continue;
            out.push_back({ k, pd.name, comp.id + ":" + pd.name, pd.unit, v, v == 0 ? 1e-6 : 1e-6 * std::fabs(v) });
        }
    }
    return out;
}

/// The output of a change dx of the solution: v(out) - v(ref), or the change of the output source's current.
template <class T>
T outputOf(System& s, const Analysis& a, const std::vector<T>& dx) {
    auto at = [&](int u) { return u >= 0 ? dx[static_cast<size_t>(u)] : T(0); };
    if (a.outputCurrent) return at(s.devices[static_cast<size_t>(s.deviceIndex.at(a.output))]->branches.at(0));
    return at(s.nodeIndex.at(a.output)) - (a.outputRef.empty() ? T(0) : at(s.nodeIndex.at(a.outputRef)));
}

}  // namespace

Dataset runSens(const Circuit& c, System& s, const Analysis& a, const RunControl& control) {
    std::vector<double> x(static_cast<size_t>(s.dim()), 0.0);
    operatingPoint(s, x);
    const std::vector<Param> params = paramsOf(c);
    const std::string outUnit = a.outputCurrent ? "A" : "V";

    Dataset d;
    d.type = Analysis::Type::Sens;
    if (!a.sensAc) {
        // dx/dp = -J^-1 df/dp, J the Jacobian at the solution, df/dp by a central difference of the residuals
        d.x = { 0.0 };
        loadAt(s, x);
        if (!s.matrix().factor()) throw CircuitError("The operating point's matrix is singular");
        for (size_t k = 0; k < params.size(); ++k) {
            if (control.cancel && control.cancel->load()) throw Cancelled();
            if (control.progress) control.progress->store(static_cast<double>(k) / static_cast<double>(params.size()));
            const Param& p = params[k];
            std::unique_ptr<System> up = moved(c, p.part, p.name, p.value + p.delta, s.dim());
            std::unique_ptr<System> down = moved(c, p.part, p.name, p.value - p.delta, s.dim());
            if (!up && !down) continue;
            std::vector<double> df = residual(up ? *up : s, x);
            const std::vector<double> lo = residual(down ? *down : s, x);
            const double span = (up ? p.delta : 0.0) + (down ? p.delta : 0.0);
            for (size_t i = 0; i < df.size(); ++i) df[i] = -(df[i] - lo[i]) / span;
            loadAt(s, x);   // the nominal Jacobian is still factored; this only puts the state back
            s.matrix().solve(df);
            d.totals.emplace_back(p.label, outputOf(s, a, df));
        }
        return d;
    }

    // AC: dy/dp = -M^-1 (dM/dp) y at each frequency, y the response to the unit source
    const std::vector<double> freqs = sweepValues(a.sweep);
    const Device& src = *s.devices[static_cast<size_t>(s.deviceIndex.at(a.source))];
    d.xName = "frequency";
    d.xUnit = "Hz";
    d.x = freqs;
    std::vector<std::unique_ptr<System>> ups(params.size()), downs(params.size());
    for (size_t k = 0; k < params.size(); ++k) {
        ups[k] = moved(c, params[k].part, params[k].name, params[k].value + params[k].delta, s.dim());
        downs[k] = moved(c, params[k].part, params[k].name, params[k].value - params[k].delta, s.dim());
        Signal sg;
        sg.name = params[k].label;
        sg.unit = outUnit + "/" + (params[k].unit.empty() ? "1" : params[k].unit);
        d.signals.push_back(std::move(sg));
    }
    SparseLU<cd> lu(s.pattern());
    for (size_t j = 0; j < freqs.size(); ++j) {
        if (control.cancel && control.cancel->load()) throw Cancelled();
        if (control.progress) control.progress->store(static_cast<double>(j) / static_cast<double>(freqs.size()));
        loadAt(s, x);
        acFactor(s, lu, src, x, freqs[j]);
        std::vector<cd> y(static_cast<size_t>(s.dim()), cd(0.0, 0.0));
        src.exciteAC(y.data());
        lu.solve(y);
        for (size_t k = 0; k < params.size(); ++k) {
            cd v(0.0, 0.0);
            if (ups[k] || downs[k]) {
                std::vector<cd> dm = acTimes(ups[k] ? *ups[k] : s, x, a.source, freqs[j], y);
                const std::vector<cd> lo = acTimes(downs[k] ? *downs[k] : s, x, a.source, freqs[j], y);
                const double span = (ups[k] ? params[k].delta : 0.0) + (downs[k] ? params[k].delta : 0.0);
                for (size_t i = 0; i < dm.size(); ++i) dm[i] = -(dm[i] - lo[i]) / span;
                lu.solve(dm);
                v = outputOf(s, a, dm);
            }
            d.signals[k].re.push_back(v.real());
            d.signals[k].im.push_back(v.imag());
        }
    }
    std::sort(d.signals.begin(), d.signals.end(), [](const Signal& p, const Signal& q) { return p.name < q.name; });
    return d;
}

}  // namespace sim
}  // namespace ohm
