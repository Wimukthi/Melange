// src/core/sim_expr.cpp - parsing and evaluating B-source expressions (see sim_expr.h).
#include "sim_expr.h"

#include <cctype>
#include <cmath>
#include <cstring>
#include "circuit.h"
#include "sim_dev.h"

namespace ohm::sim {

/// Recursive descent, lowest precedence first: ?:  ||  &&  comparisons  + -  * /  unary  ^ **  primary.
class ExpressionParser {
public:
    ExpressionParser(Expression& e, const std::string& text) : e_(e), s_(text) {}

    void run() {
        if (s_.size() > 10000) throw CircuitError("the expression is longer than 10,000 characters");
        skip();
        if (p_ >= s_.size()) throw CircuitError("the expression is empty");
        const int r = ternary();
        skip();
        if (p_ < s_.size()) fail(std::string("'") + s_[p_] + "' is not expected");
        (void) r;
    }

private:
    using Op = Expression::Op;
    Expression& e_;
    const std::string& s_;
    size_t p_ = 0;
    int depth_ = 0;

    [[noreturn]] void fail(const std::string& what) const {
        throw CircuitError("the expression " + what + " at character " + std::to_string(p_ + 1));
    }
    void skip() {
        while (p_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[p_]))) ++p_;
    }
    bool eat(const char* tok) {
        skip();
        const size_t n = std::strlen(tok);
        if (s_.compare(p_, n, tok) != 0) return false;
        p_ += n;
        return true;
    }
    void expect(char ch) {
        skip();
        if (p_ >= s_.size() || s_[p_] != ch) fail(std::string("needs '") + ch + "'");
        ++p_;
    }
    int add(Op op, int a = -1, int b = -1, int c = -1, double k = 0) {
        if (e_.nodes_.size() >= 100000) fail("is too long");
        e_.nodes_.push_back({ op, a, b, c, k });
        return static_cast<int>(e_.nodes_.size()) - 1;
    }

    int number(double v) { return add(Op::Const, -1, -1, -1, v); }
    /// if(c,a,b)  limit(x,a,b)  uplim(x,y,z) dnlim(x,y,z): x no higher (lower) than y, the corner z wide ...
    int composed(const std::string& name, int a, int b, int c) {
        if (name == "mc") return a;   // a tolerance: the nominal value
        if (name == "gauss" || name == "flat") return number(0);
        if (name == "if") return add(Op::Cond, b, c, add(Op::Gt, a, number(0.5)));
        if (name == "limit") return add(Op::Min, add(Op::Max, a, add(Op::Min, b, c)), add(Op::Max, b, c));
        if (name == "buf") return add(Op::Gt, a, number(0.5));
        if (name == "inv") return add(Op::Lt, a, number(0.5));
        if (name == "square") return add(Op::Mul, a, a);
        if (name == "hypot") return add(Op::Sqrt, add(Op::Add, add(Op::Mul, a, a), add(Op::Mul, b, b)));
        if (name == "atan2") {   // a = y, b = x: 2 atan(y / (sqrt(x^2 + y^2) + x)), but for the negative x axis
            const int r = add(Op::Sqrt, add(Op::Add, add(Op::Mul, a, a), add(Op::Mul, b, b)));
            return add(Op::Mul, number(2), add(Op::Atan, add(Op::Div, a, add(Op::Add, r, b))));
        }
        const bool up = name == "uplim";   // straight until z from y, then on to y as an exponential
        const int edge = add(up ? Op::Sub : Op::Add, b, c);
        const int over = up ? add(Op::Sub, a, edge) : add(Op::Sub, edge, a);   // how far past the edge
        const int tail = add(Op::Mul, c, add(Op::Exp, add(Op::Neg, add(Op::Div, over, c))));
        return add(Op::Cond, add(up ? Op::Sub : Op::Add, b, tail), a, add(Op::Gt, over, number(0)));
    }

    int ternary() {
        if (++depth_ > 200) fail("is nested too deeply");
        const int c = orExpr();
        int r = c;
        if (eat("?")) {
            const int a = ternary();
            expect(':');
            const int b = ternary();
            r = add(Op::Cond, a, b, c);
        }
        --depth_;
        return r;
    }
    int orExpr() {
        int a = andExpr();
        while (eat("||")) a = add(Op::Or, a, andExpr());
        return a;
    }
    int andExpr() {
        int a = compare();
        while (eat("&&")) a = add(Op::And, a, compare());
        return a;
    }
    int compare() {
        const int a = sum();
        static const struct { const char* tok; Op op; } ops[] = {
            { "==", Op::Eq }, { "!=", Op::Ne }, { "<=", Op::Le }, { ">=", Op::Ge }, { "<", Op::Lt }, { ">", Op::Gt } };
        for (const auto& o : ops)
            if (eat(o.tok)) return add(o.op, a, sum());
        return a;
    }
    int sum() {
        int a = product();
        for (;;) {
            if (eat("+")) a = add(Op::Add, a, product());
            else if (eat("-")) a = add(Op::Sub, a, product());
            else return a;
        }
    }
    int product() {
        int a = unary();
        for (;;) {
            skip();
            if (s_.compare(p_, 2, "**") == 0) return a;   // a power belongs to the unary below; never here
            if (eat("*")) a = add(Op::Mul, a, unary());
            else if (eat("/")) a = add(Op::Div, a, unary());
            else return a;
        }
    }
    int unary() {
        if (++depth_ > 200) fail("is nested too deeply");
        int r;
        skip();
        if (s_.compare(p_, 2, "**") != 0 && eat("-")) r = add(Op::Neg, unary());
        else if (s_.compare(p_, 2, "!=") != 0 && eat("!")) r = add(Op::Not, unary());
        else if (eat("+")) r = unary();
        else r = power();
        --depth_;
        return r;
    }
    int power() {
        const int a = primary();
        if (eat("**") || eat("^")) return add(Op::Pow, a, unary());   // right to left: 2^3^2 = 2^9
        return a;
    }

    int number() {
        const char* begin = s_.c_str() + p_;
        char* end = nullptr;
        double v = std::strtod(begin, &end);
        if (end == begin) fail("needs a number");
        p_ += static_cast<size_t>(end - begin);
        std::string word;
        while (p_ < s_.size() && std::isalpha(static_cast<unsigned char>(s_[p_])))
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(s_[p_++])));
        if (word.rfind("meg", 0) == 0) v *= 1e6;
        else if (word.rfind("mil", 0) == 0) v *= 25.4e-6;
        else if (!word.empty()) {
            switch (word[0]) {
                case 't': v *= 1e12; break;
                case 'g': v *= 1e9; break;
                case 'k': v *= 1e3; break;
                case 'm': v *= 1e-3; break;
                case 'u': v *= 1e-6; break;
                case 'n': v *= 1e-9; break;
                case 'p': v *= 1e-12; break;
                case 'f': v *= 1e-15; break;
                default: break;   // a unit
            }
        }
        return add(Op::Const, -1, -1, -1, v);
    }
    /// The name inside v(...) or i(...): everything up to ',' or ')', without the spaces around it.
    std::string argName() {
        skip();
        const size_t b = p_;
        while (p_ < s_.size() && s_[p_] != ',' && s_[p_] != ')' && s_[p_] != '(') ++p_;
        size_t e = p_;
        while (e > b && std::isspace(static_cast<unsigned char>(s_[e - 1]))) --e;
        if (e == b) fail("needs a name");
        return s_.substr(b, e - b);
    }
    int var(bool current, const std::string& name) {
        auto& vars = e_.vars_;
        for (size_t k = 0; k < vars.size(); ++k)
            if (vars[k].current == current && vars[k].name == name) return add(Op::Var, static_cast<int>(k));
        vars.push_back({ current, name });
        return add(Op::Var, static_cast<int>(vars.size()) - 1);
    }

    int primary() {
        skip();
        if (p_ >= s_.size()) fail("ends too early");
        const char ch = s_[p_];
        if (std::isdigit(static_cast<unsigned char>(ch)) || ch == '.') return number();
        if (ch == '(') {
            ++p_;
            const int r = ternary();
            expect(')');
            return r;
        }
        if (!std::isalpha(static_cast<unsigned char>(ch)) && ch != '_') fail(std::string("does not expect '") + ch + "'");
        const size_t start = p_;
        std::string name;
        while (p_ < s_.size() && (std::isalnum(static_cast<unsigned char>(s_[p_])) || s_[p_] == '_'))
            name += static_cast<char>(std::tolower(static_cast<unsigned char>(s_[p_++])));
        skip();
        const bool call = p_ < s_.size() && s_[p_] == '(';
        if (!call) {
            if (name == "time") return add(Op::Time);
            if (name == "temper" || name == "temp") return add(Op::Temper);
            if (name == "pi") return add(Op::Const, -1, -1, -1, 3.14159265358979323846);
            p_ = start;
            fail("does not know the name " + name);
        }
        ++p_;
        if (name == "v") {
            const int a = var(false, argName());
            if (eat(",")) {
                const int b = var(false, argName());
                expect(')');
                return add(Op::Sub, a, b);
            }
            expect(')');
            return a;
        }
        if (name == "i") {
            const int a = var(true, argName());
            expect(')');
            return a;
        }
        if (name == "table") {   // table(x, x1, y1, x2, y2 ...): straight lines
            const int x = ternary();
            std::vector<int> at;
            while (eat(",") || (skip(), p_ < s_.size() && s_[p_] != ')')) at.push_back(ternary());
            expect(')');
            if (at.size() < 2 || at.size() % 2 != 0) fail("has a table without pairs of values");
            int r = at[at.size() - 1];
            for (size_t k = at.size() - 2; k >= 2; k -= 2) {
                const int part = add(Op::Div, add(Op::Sub, x, at[k - 2]), add(Op::Sub, at[k], at[k - 2]));
                const int y = add(Op::Add, at[k - 1], add(Op::Mul, part, add(Op::Sub, at[k + 1], at[k - 1])));
                r = add(Op::Cond, y, r, add(Op::Lt, x, at[k]));
            }
            return add(Op::Cond, at[1], r, add(Op::Lt, x, at[0]));
        }
        static const struct { const char* name; int args; } more[] = {   // LTspice's, made of the others
            { "if", 3 }, { "mc", 2 }, { "gauss", 1 }, { "flat", 1 }, { "limit", 3 }, { "uplim", 3 }, { "dnlim", 3 }, { "buf", 1 }, { "inv", 1 }, { "square", 1 }, { "hypot", 2 }, { "atan2", 2 } };
        for (const auto& f : more) {
            if (name != f.name) continue;
            int x[3] = { -1, -1, -1 };
            for (int k = 0; k < f.args; ++k) {
                if (k > 0) expect(',');
                x[k] = ternary();
            }
            expect(')');
            return composed(name, x[0], x[1], x[2]);
        }
        static const struct { const char* name; Op op; int args; } fns[] = {
            { "abs", Op::Abs, 1 }, { "sqrt", Op::Sqrt, 1 }, { "exp", Op::Exp, 1 }, { "ln", Op::Ln, 1 }, { "log", Op::Ln, 1 },
            { "log10", Op::Log10, 1 }, { "sin", Op::Sin, 1 }, { "cos", Op::Cos, 1 }, { "tan", Op::Tan, 1 },
            { "asin", Op::Asin, 1 }, { "acos", Op::Acos, 1 }, { "atan", Op::Atan, 1 }, { "sinh", Op::Sinh, 1 },
            { "cosh", Op::Cosh, 1 }, { "tanh", Op::Tanh, 1 }, { "asinh", Op::Asinh, 1 }, { "acosh", Op::Acosh, 1 },
            { "atanh", Op::Atanh, 1 }, { "u", Op::U, 1 }, { "u2", Op::U2, 1 }, { "uramp", Op::Uramp, 1 },
            { "sgn", Op::Sgn, 1 }, { "floor", Op::Floor, 1 }, { "ceil", Op::Ceil, 1 }, { "nint", Op::Nint, 1 },
            { "min", Op::Min, 2 }, { "max", Op::Max, 2 }, { "pow", Op::Pow, 2 }, { "pwr", Op::Pwr, 2 } };
        for (const auto& f : fns) {
            if (name != f.name) continue;
            const int a = ternary();
            int b = -1;
            if (f.args == 2) {
                expect(',');
                b = ternary();
            }
            expect(')');
            return add(f.op, a, b);
        }
        p_ = start;
        fail("does not know the function " + name);
    }
};

Expression::Expression(const std::string& text) {
    ExpressionParser(*this, text).run();
    val_.assign(nodes_.size(), 0.0);
    der_.assign(nodes_.size() * vars_.size(), 0.0);
}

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
    const size_t nv = vars_.size();
    for (size_t i = 0; i < nodes_.size(); ++i) {
        const Node& n = nodes_[i];
        double* d = der_.data() + i * nv;
        const double a = n.a >= 0 && n.op != Op::Var ? val_[static_cast<size_t>(n.a)] : 0.0;
        const double b = n.b >= 0 ? val_[static_cast<size_t>(n.b)] : 0.0;
        const double* da = n.a >= 0 && n.op != Op::Var ? der_.data() + static_cast<size_t>(n.a) * nv : nullptr;
        const double* db = n.b >= 0 ? der_.data() + static_cast<size_t>(n.b) * nv : nullptr;
        auto zero = [&] { for (size_t k = 0; k < nv; ++k) d[k] = 0; };
        auto lin = [&](double ca, double cb) {   // d = ca * da + cb * db, skipping zero terms (0 * inf)
            for (size_t k = 0; k < nv; ++k) {
                double s = 0;
                if (ca != 0 && da[k] != 0) s += ca * da[k];
                if (db != nullptr && cb != 0 && db[k] != 0) s += cb * db[k];
                d[k] = s;
            }
        };
        double v = 0;
        switch (n.op) {
            case Op::Const: v = n.k; zero(); break;
            case Op::Time: v = time; zero(); break;
            case Op::Temper: v = temper_; zero(); break;
            case Op::Var:
                v = values[n.a];
                zero();
                d[n.a] = 1;
                break;
            case Op::Neg: v = -a; lin(-1, 0); break;
            case Op::Add: v = a + b; lin(1, 1); break;
            case Op::Sub: v = a - b; lin(1, -1); break;
            case Op::Mul: v = a * b; lin(b, a); break;
            case Op::Div: v = a / b; lin(1 / b, -v / b); break;
            case Op::Pow:
                v = std::pow(a, b);
                lin(b * std::pow(a, b - 1), a > 0 ? v * std::log(a) : 0.0);
                break;
            case Op::Pwr: {
                const double s = a > 0 ? 1.0 : a < 0 ? -1.0 : 0.0, m = std::fabs(a);
                v = s * std::pow(m, b);
                lin(b * std::pow(m, b - 1), m > 0 ? v * std::log(m) : 0.0);
                break;
            }
            case Op::Min: v = a <= b ? a : b; lin(a <= b ? 1 : 0, a <= b ? 0 : 1); break;
            case Op::Max: v = a >= b ? a : b; lin(a >= b ? 1 : 0, a >= b ? 0 : 1); break;
            case Op::Not: v = a == 0 ? 1 : 0; zero(); break;
            case Op::Lt: v = a < b; zero(); break;
            case Op::Gt: v = a > b; zero(); break;
            case Op::Le: v = a <= b; zero(); break;
            case Op::Ge: v = a >= b; zero(); break;
            case Op::Eq: v = a == b; zero(); break;
            case Op::Ne: v = a != b; zero(); break;
            case Op::And: v = a != 0 && b != 0; zero(); break;
            case Op::Or: v = a != 0 || b != 0; zero(); break;
            case Op::Cond: {
                const bool c = val_[static_cast<size_t>(n.c)] != 0;
                v = c ? a : b;
                lin(c ? 1 : 0, c ? 0 : 1);
                break;
            }
            default:
                v = apply(n.op, a);
                lin(slope(n.op, a, v), 0);
                break;
        }
        val_[i] = v;
    }
    const size_t last = nodes_.size() - 1;
    for (size_t k = 0; k < nv; ++k) grad[k] = der_[last * nv + k];
    return val_[last];
}

}  // namespace ohm::sim
