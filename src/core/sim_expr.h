// src/core/sim_expr.h - the expressions of B sources, as ngspice reads them: parsed once, then evaluated with their
// derivatives (reverse mode: one backward pass, whatever the number of vars) at every Newton iteration, allocating nothing.
//
//   numbers with SPICE suffixes (1k 2meg 3m 4u 5n 6p 7f 1g 1t 1mil; letters after them are a unit and ignored)
//   v(node) v(node, node) i(part)   time   temper (the circuit temperature, C)   pi
//   ?: || && == != < > <= >= + - * / ^ ** (right to left; -2^2 = -4) unary - + !
//   abs sqrt exp (straight on above e^80, as the junctions) ln log (natural) log10 sin cos tan asin acos atan sinh cosh tanh asinh acosh atanh
//   u (0.5 at 0) u2 (0 1 ramp) uramp sgn floor ceil nint (half to even)   min max pow pwr (sign(x) |x|^y)
//   LTspice's: if(c,a,b) limit(x,a,b) uplim(x,y,z) dnlim(x,y,z) buf inv square hypot atan2
// Comparisons and logic give 0 or 1 and have no derivative; neither have u sgn floor ceil nint.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace ohm::sim {

class Expression {
public:
    /// A value the expression reads: v(name) a node voltage, i(name) the branch current of a part (a V, L, E, H, B
    /// voltage source or op-amp; SPICE's sign: from + through the part to -).  Distinct, in order of appearance.
    struct Var {
        bool current = false;
        std::string name;
    };

    Expression() = default;
    /// Throws CircuitError, a sentence naming the problem and where it is ("... at character 7").
    explicit Expression(const std::string& text);

    const std::vector<Var>& vars() const { return vars_; }
    bool empty() const { return nodes_.empty(); }
    /// What `temper` reads, in degrees C (the circuit's temperature; 27 until set).
    void setTemper(double celsius) { temper_ = celsius; }
    /// The value at these var values (by vars()) and this time; grad[k] = d value / d vars()[k].  Allocates nothing.
    double eval(const double* values, double time, double* grad) const;

    enum class Op : uint8_t {
        Const, Var, Time, Temper, Neg, Not, Add, Sub, Mul, Div, Pow, Pwr, Lt, Gt, Le, Ge, Eq, Ne, And, Or, Cond, Min, Max,
        Abs, Sqrt, Exp, Ln, Log10, Sin, Cos, Tan, Asin, Acos, Atan, Sinh, Cosh, Tanh, Asinh, Acosh, Atanh,
        U, U2, Uramp, Sgn, Floor, Ceil, Nint
    };
    struct Node {
        Op op = Op::Const;
        int a = -1, b = -1, c = -1;   ///< operands: earlier nodes (Var: the var)
        double k = 0;                 ///< Const
    };

private:
    friend class ExpressionParser;
    std::vector<Node> nodes_;         ///< operands before their users; the last is the result
    std::vector<Var> vars_;
    mutable std::vector<double> val_, der_;   ///< by node: the value and the adjoint (d result / d node)
    mutable std::vector<double> slopeA_, slopeB_;   ///< by node: d node / d its operand a, b
    double temper_ = 27;
};

}  // namespace ohm::sim
