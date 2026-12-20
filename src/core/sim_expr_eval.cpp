// src/core/sim_expr_eval.cpp - Expression::eval: the value and, in reverse mode, the gradient of a parsed expression.
#include "sim_expr.h"

#include <cmath>

#include "sim_dev.h"

namespace ohm::sim {
namespace {

/// The derivative of a one-operand function at x (0 where it has none).
double slope(Expression::Op op, double x, double v) {
    using Op = Expression::Op;
    switch (op) {
        case Op::Abs: return x > 0 ? 1.0 : x < 0 ? -1.0 : 0.0;   // ngspice: sgn(x)
        case Op::Sqrt: return v > 0 ? 0.5 / v : 0.0;            // none at 0, where it would be infinite
        case Op::Exp: return detail::safeExpSlope(x);
        case Op::Ln: return 1.0 / x;
        case Op::Log10: return 1.0 / (x * std::log(10.0));
        case Op::Sin: return std::cos(x);
        case Op::Cos: return -std::sin(x);
        case Op::Tan: return 1.0 + v * v;
        case Op::Asin: return 1.0 / std::sqrt(1.0 - x * x);
        case Op::Acos: return -1.0 / std::sqrt(1.0 - x * x);
        case Op::Atan: return 1.0 / (1.0 + x * x);
        case Op::Sinh: return std::cosh(x);
        case Op::Cosh: return std::sinh(x);
        case Op::Tanh: return 1.0 - v * v;
        case Op::Asinh: return 1.0 / std::sqrt(x * x + 1.0);
        case Op::Acosh: return 1.0 / std::sqrt(x * x - 1.0);
        case Op::Atanh: return 1.0 / (1.0 - x * x);
        case Op::U2: return x > 0 && x < 1 ? 1.0 : 0.0;
        case Op::Uramp: return x > 0 ? 1.0 : 0.0;
        default: return 0.0;   // U Sgn Floor Ceil Nint
    }
}

double apply(Expression::Op op, double x) {
    using Op = Expression::Op;
    switch (op) {
        case Op::Abs: return std::fabs(x);
        case Op::Sqrt: return std::sqrt(x);
        case Op::Exp: return detail::safeExp(x);   // linear above e^80, like the junctions: no overflow in Newton
        case Op::Ln: return std::log(x);
        case Op::Log10: return std::log10(x);
        case Op::Sin: return std::sin(x);
        case Op::Cos: return std::cos(x);
        case Op::Tan: return std::tan(x);
        case Op::Asin: return std::asin(x);
        case Op::Acos: return std::acos(x);
        case Op::Atan: return std::atan(x);
        case Op::Sinh: return std::sinh(x);
        case Op::Cosh: return std::cosh(x);
        case Op::Tanh: return std::tanh(x);
        case Op::Asinh: return std::asinh(x);
        case Op::Acosh: return std::acosh(x);
        case Op::Atanh: return std::atanh(x);
        case Op::U: return x > 0 ? 1.0 : x < 0 ? 0.0 : 0.5;
        case Op::U2: return x <= 0 ? 0.0 : x >= 1 ? 1.0 : x;
        case Op::Uramp: return x > 0 ? x : 0.0;
        case Op::Sgn: return x > 0 ? 1.0 : x < 0 ? -1.0 : 0.0;
        case Op::Floor: return std::floor(x);
        case Op::Ceil: return std::ceil(x);
        case Op::Nint: return std::nearbyint(x);
        default: return 0.0;
    }
}

}  // namespace

double Expression::eval(const double* values, double time, double* grad) const {
    // Forward: each node's value and its two local slopes (d node / d a, d node / d b).  Then backward (reverse
    // mode): the adjoint of the result is 1 and flows down to the operands, so the gradient costs one pass over the
    // nodes whatever the number of vars.  A slope of 0 or an adjoint of 0 adds nothing (no 0 * inf).
    const size_t count = nodes_.size();
    for (size_t i = 0; i < count; ++i) {
        const Node& n = nodes_[i];
        const double a = n.a >= 0 && n.op != Op::Var ? val_[static_cast<size_t>(n.a)] : 0.0;
        const double b = n.b >= 0 ? val_[static_cast<size_t>(n.b)] : 0.0;
        double v = 0, ca = 0, cb = 0;
        switch (n.op) {
            case Op::Const: v = n.k; break;
            case Op::Time: v = time; break;
            case Op::Temper: v = temper_; break;
            case Op::Var: v = values[n.a]; break;
            case Op::Neg: v = -a; ca = -1; break;
            case Op::Add: v = a + b; ca = 1; cb = 1; break;
            case Op::Sub: v = a - b; ca = 1; cb = -1; break;
            case Op::Mul: v = a * b; ca = b; cb = a; break;
            case Op::Div: v = a / b; ca = 1 / b; cb = -v / b; break;
            case Op::Pow:
                v = std::pow(a, b);
                ca = b * std::pow(a, b - 1);
                cb = a > 0 ? v * std::log(a) : 0.0;
                break;
            case Op::Pwr: {
                const double sg = a > 0 ? 1.0 : a < 0 ? -1.0 : 0.0, m = std::fabs(a);
                v = sg * std::pow(m, b);
                ca = b * std::pow(m, b - 1);
                cb = m > 0 ? v * std::log(m) : 0.0;
                break;
            }
            case Op::Min: v = a <= b ? a : b; ca = a <= b ? 1 : 0; cb = a <= b ? 0 : 1; break;
            case Op::Max: v = a >= b ? a : b; ca = a >= b ? 1 : 0; cb = a >= b ? 0 : 1; break;
            case Op::Not: v = a == 0 ? 1 : 0; break;
            case Op::Lt: v = a < b; break;
            case Op::Gt: v = a > b; break;
            case Op::Le: v = a <= b; break;
            case Op::Ge: v = a >= b; break;
            case Op::Eq: v = a == b; break;
            case Op::Ne: v = a != b; break;
            case Op::And: v = a != 0 && b != 0; break;
            case Op::Or: v = a != 0 || b != 0; break;
            case Op::Cond: {
                const bool c = val_[static_cast<size_t>(n.c)] != 0;
                v = c ? a : b;
                ca = c ? 1 : 0;
                cb = c ? 0 : 1;
                break;
            }
            default:
                v = apply(n.op, a);
                ca = slope(n.op, a, v);
                break;
        }
        val_[i] = v;
        slopeA_[i] = ca;
        slopeB_[i] = cb;
    }
    for (size_t k = 0; k < vars_.size(); ++k) grad[k] = 0;
    for (size_t i = 0; i < count; ++i) der_[i] = 0;
    der_[count - 1] = 1;
    for (size_t i = count; i-- > 0;) {
        const double adj = der_[i];
        if (adj == 0) continue;
        const Node& n = nodes_[i];
        if (n.op == Op::Var) {
            grad[n.a] += adj;
            continue;
        }
        if (n.a >= 0 && slopeA_[i] != 0) der_[static_cast<size_t>(n.a)] += slopeA_[i] * adj;
        if (n.b >= 0 && slopeB_[i] != 0) der_[static_cast<size_t>(n.b)] += slopeB_[i] * adj;
    }
    return val_[count - 1];
}

}  // namespace ohm::sim
