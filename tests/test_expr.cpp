// tests/test_expr.cpp - B-source expressions (sim_expr.h) and the B source itself.
#include <cmath>
#include <string>
#include <vector>
#include "../src/core/analysis.h"
#include "../src/core/sim_expr.h"
#include "../src/core/spice.h"
#include "check.h"
using namespace ohm;
using sim::Expression;

static double value(const char* text, std::vector<double> vals = {}, double t = 0) {
    const Expression e(text);
    std::vector<double> g(e.vars().size());
    vals.resize(e.vars().size());
    return e.eval(vals.data(), t, g.data());
}

TEST(expr_values) {   // the numbers ngspice 47 gives for the same expressions
    NEAR(value("1k + 2meg/1e6 + 3m*1000 + 5u*1e6 + pi"), 1013.14159265, 1e-6);
    NEAR(value("-2^2"), -4, 0); NEAR(value("2^3^2"), 512, 0); NEAR(value("2**3"), 8, 0); NEAR(value("pwr(-2, 3)"), -8, 0);
    NEAR(value("u(-2) + 10*u(2) + 100*u(0)"), 60, 0); NEAR(value("u2(0.25) + u2(3) + uramp(-1) + uramp(2)"), 3.25, 1e-15);
    NEAR(value("2 > 1 && 0 || 0"), 0, 0); NEAR(value("!0 + (1 == 1) + (2 != 2) + (2 >= 2) + -2^2"), -1, 0);
    NEAR(value("log(100) + exp(1) + ln(10)"), 9.626037, 1e-6); NEAR(value("log10(100) + abs(-2) + min(1, 2) + max(1, 2)"), 7, 1e-15);
    NEAR(value("asinh(1) + acosh(2) + atanh(0.5) + asin(0.5) + acos(0.5) + atan(1)"), 5.103832, 1e-6);
    NEAR(value("nint(2.5) + nint(3.5) + floor(-2.5) + ceil(2.1) + sgn(-3)"), 2 + 4 - 3 + 3 - 1, 0);
    NEAR(value("v(a) < 0 ? 5 : 7", {-2}), 5, 0); NEAR(value("time * 2", {}, 0.25), 0.5, 0); NEAR(value("v(a, b)", {5, 2}), 3, 0);
    NEAR(value("1kohm + 2V"), 1002, 0);
}

TEST(expr_derivatives) {   // every derivative against a central difference
    const char* texts[] = { "v(a) * v(b) / (1 + v(a)^2)", "exp(v(a)) - ln(v(b)) + sqrt(v(a) * v(b))", "pwr(v(a), 2.5) + pow(v(b), v(a))",
                            "sin(v(a)) * cos(v(b)) + tan(v(a) / 3) + atan(v(b))", "tanh(v(a) - v(b)) + sinh(v(a) / 2) + cosh(v(b) / 3)",
                            "min(v(a), v(b)) + max(v(a), 2 * v(b)) + abs(v(a) - 3 * v(b))", "v(a) > 1 ? v(a)^3 : -v(b)", "i(v1) * 100 + log10(v(a))",
                            "asin(v(a) / 4) + acos(v(b) / 4) + asinh(v(a)) + acosh(v(b) + 1) + atanh(v(a) / 5)" };
    for (const char* t : texts) {
        const Expression e(t);
        const size_t n = e.vars().size();
        std::vector<double> x(n), g(n), gp(n);
        for (size_t k = 0; k < n; ++k) x[k] = 1.3 + 0.4 * static_cast<double>(k);
        (void) e.eval(x.data(), 0, g.data());
        for (size_t k = 0; k < n; ++k) {
            const double h = 1e-6;
            std::vector<double> xp = x, xm = x;
            xp[k] += h; xm[k] -= h;
            const double num = (e.eval(xp.data(), 0, gp.data()) - e.eval(xm.data(), 0, gp.data())) / (2 * h);
            CHECK_MSG(std::fabs(num - g[k]) < 1e-6 * (1 + std::fabs(num)), std::string(t) + " var " + e.vars()[k].name);
        }
    }
    // Shared parts (computed once) and a result that is an earlier node: the same values and slopes as written out.
    for (const char* t : { "v(a) * v(b) + sin(v(a) * v(b)) + (v(a) * v(b))^2", "mc(v(a), 0.1)", "if(v(a) > 1, v(b) * v(b), v(b) * v(b) + 1)" }) {
        const Expression e(t);
        std::vector<double> x{ 1.7, 0.9 }, g(e.vars().size());
        const double v = e.eval(x.data(), 0, g.data());
        for (size_t k = 0; k < g.size(); ++k) {
            std::vector<double> xp = x, xm = x, gp(g.size());
            xp[k] += 1e-6; xm[k] -= 1e-6;
            const double num = (e.eval(xp.data(), 0, gp.data()) - e.eval(xm.data(), 0, gp.data())) / 2e-6;
            CHECK_MSG(std::fabs(num - g[k]) < 1e-6 * (1 + std::fabs(num)), t);
        }
        CHECK_MSG(std::isfinite(v), t);
    }
    NEAR(Expression("v(a) * v(b) + sin(v(a) * v(b)) + (v(a) * v(b))^2").eval(std::vector<double>{ 1.7, 0.9 }.data(), 0, std::vector<double>(2).data()), 1.53 + std::sin(1.53) + 1.53 * 1.53, 1e-12);
    const Expression e("v(a) + v(a) * i(V1) - v(a)");   // a repeated name is one var
    CHECK(e.vars().size() == 2 && !e.vars()[0].current && e.vars()[1].current && e.vars()[1].name == "V1");
}

TEST(expr_errors) {   // a sentence that says where
    const char* bad[] = { "", "  ", "1 +", "(1", "1)", "foo(1)", "v()", "v(a", "abc", "min(1)", "2 $ 3", "sin(1, 2)", "1 ? 2", "limit(5, 0)" };
    for (const char* t : bad) {
        bool threw = false;
        try { const Expression e(t); } catch (const CircuitError& err) { threw = std::string(err.what()).rfind("the expression", 0) == 0; }
        CHECK_MSG(threw, t);
    }
    std::string deep(300, '(');
    THROWS(Expression(deep + "1" + std::string(300, ')')));
}

static Component make(const char* id, const char* type, std::vector<std::string> nodes) { Component c; c.id = id; c.type = type; c.nodes = std::move(nodes); return c; }
static double opAt(const Circuit& c, const char* sig) {
    Analysis a; a.type = Analysis::Type::OP;
    const Dataset d = run(c, a); const Signal* s = d.find(sig);
    CHECK_MSG(s != nullptr, sig);
    return s ? s->re[0] : NAN;
}

TEST(b_source_op) {
    // A B voltage source that squares v(in) and a B current source that is a diode equation less 1 mA: Newton
    // must use the expression's derivatives to land on the solution.
    Circuit c{{make("V1", "V", {"in", "0"}).set("offset", 1.5), make("R1", "R", {"in", "0"}).set("value", 1e3)}};
    Component b1 = make("B1", "B", {"sq", "0"}); b1.expr = "v(in)^2 + i(V1) * 1000"; c.components.push_back(b1);
    c.components.push_back(make("R2", "R", {"sq", "0"}).set("value", 1e3));
    Component b2 = make("B2", "B", {"d", "0"}).set("output", 1); b2.expr = "1e-14 * (exp(v(d) / 0.025852) - 1) - 1m"; c.components.push_back(b2);
    c.components.push_back(make("R3", "R", {"d", "0"}).set("value", 1e9));
    // V1 supplies 1.5 mA, which by SPICE's sign is i(V1) = -1.5 mA.
    NEAR(opAt(c, "V(sq)"), 2.25 - 1.5, 1e-6);
    const double vd = opAt(c, "V(d)");   // a diode equation less 1 mA, leaving d: 1 mA flows through the "diode"
    NEAR(1e-14 * (std::exp(vd / 0.025852) - 1), 1e-3 - vd / 1e9, 1e-8); CHECK(vd > 0.5 && vd < 0.8);
    Circuit bad = c; bad.components[2].expr = "v(nowhere)"; THROWS(opAt(bad, "V(sq)"));
    bad.components[2].expr = "i(R1)"; THROWS(opAt(bad, "V(sq)"));
    bad.components[2].expr = "v(in) +"; THROWS(opAt(bad, "V(sq)"));
}

TEST(spice_options_method_and_temp) {   // .options method= picks the integration of every .tran; .temp the circuit temperature
    const std::string deck = "t\nV1 a 0 1\nR1 a 0 1k\n.temp 75\n.options method=gear reltol=1e-4\n.tran 1u 10u\n.end\n";
    const SpiceDeck d = readSpice(deck);
    CHECK(d.analyses.size() == 1 && d.analyses[0].gear); NEAR(d.circuit.temp, 75, 0);
    CHECK(!readSpice("t\nV1 a 0 1\nR1 a 0 1k\n.tran 1u 10u\n.end\n").analyses[0].gear);
    THROWS(readSpice("t\nV1 a 0 1\nR1 a 0 1k\n.options method=euler\n.tran 1u 10u\n.end\n"));
    THROWS(readSpice("t\nV1 a 0 1\nR1 a 0 1k\n.temp 25 x\n.end\n"));
    CHECK(readSpice("t\nV1 a 0 1\nR1 a 0 1k\n.temp 25 50\n.end\n").steps.size() == 1);   // a list: stepped
}
