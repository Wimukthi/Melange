// src/core/sim_dev_bsource.cpp - the behavioural source B: a voltage or a current given by an expression (sim_expr.h).
// Newton sees its linearisation f(x) ~ f(x0) + sum g_k (x_k - x0_k), the g_k from the expression's derivatives; the AC
// matrix is the DC Jacobian at the operating point, so the small-signal source needs nothing more.
#include "sim_devices.h"

namespace ohm::sim {

void BSourceDevice::link(System& s) {
    unk_.clear();
    for (const Expression::Var& v : expr_.vars()) {
        if (!v.current) {
            const auto it = s.nodeIndex.find(v.name);
            if (it == s.nodeIndex.end()) throw CircuitError(comp.id + ": the expression reads v(" + v.name + "), there is no such node");
            unk_.push_back(it->second);
            continue;
        }
        const auto it = s.deviceIndex.find(v.name);
        if (it == s.deviceIndex.end()) throw CircuitError(comp.id + ": the expression reads i(" + v.name + "), there is no such part");
        const Device& d = *s.devices[static_cast<size_t>(it->second)];
        if (d.branches.empty())
            throw CircuitError(comp.id + ": the expression reads i(" + v.name + "); only a part with a branch current (V, L, E, H, a B voltage source, an op-amp) can be read");
        unk_.push_back(d.branches[0]);
    }
    vals_.assign(unk_.size(), 0.0);
    grad_.assign(unk_.size(), 0.0);
}

void BSourceDevice::setup(Setup& s) {
    slots_.clear();
    if (!branches.empty()) {
        const int br = branches[0];
        s_[0] = s.slot(pins[0], br); s_[1] = s.slot(pins[1], br);
        s_[2] = s.slot(br, pins[0]); s_[3] = s.slot(br, pins[1]);
        for (int u : unk_) slots_.push_back(s.slot(br, u));
    } else {
        for (int u : unk_) slots_.push_back(s.slot(pins[0], u));
        for (int u : unk_) slots_.push_back(s.slot(pins[1], u));
    }
}

double BSourceDevice::evaluate(const double* x, double t) const {
    for (size_t k = 0; k < unk_.size(); ++k) vals_[k] = unk_[k] < 0 ? 0.0 : x[unk_[k]];
    return expr_.eval(vals_.data(), t, grad_.data());
}

void BSourceDevice::load(Load& l) {
    const double f = evaluate(l.x, l.pass->t);
    double c = f;   // the constant of the linearisation
    for (size_t k = 0; k < unk_.size(); ++k) c -= grad_[k] * vals_[k];
    const size_t n = unk_.size();
    if (!branches.empty()) {   // v+ - v- - sum g x = c
        l.add(s_[0], 1.0); l.add(s_[1], -1.0);
        l.add(s_[2], 1.0); l.add(s_[3], -1.0);
        for (size_t k = 0; k < n; ++k) l.add(slots_[k], -grad_[k]);
        l.rhsAdd(branches[0], c);
    } else {   // sum g x + c leaves + and enters -
        for (size_t k = 0; k < n; ++k) {
            l.add(slots_[k], grad_[k]);
            l.add(slots_[n + k], -grad_[k]);
        }
        l.rhsAdd(pins[0], -c);
        l.rhsAdd(pins[1], c);
    }
}

double BSourceDevice::current(const Load& l) const {
    if (!branches.empty()) return l.v(branches[0]);
    return evaluate(l.x, l.pass->t);
}

std::complex<double> BSourceDevice::currentAC(const AcLoad& l, const std::complex<double>* xac) const {
    if (!branches.empty()) return detail::acV(xac, branches[0]);
    (void) evaluate(l.x, 0.0);
    std::complex<double> i = 0;
    for (size_t k = 0; k < unk_.size(); ++k) i += grad_[k] * detail::acV(xac, unk_[k]);
    return i;
}

}  // namespace ohm::sim
