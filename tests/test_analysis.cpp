// Acceptance tests of run() (src/core/analysis.h): operating point, DC sweep, AC and transient.  Read-only.
#include <chrono>
#include <cmath>
#include <complex>
#include <numbers>
#include <thread>
#include "../src/core/spice.h"
#include "../src/core/analysis.h"
#include "check.h"
using namespace ohm;
static const double PI = std::numbers::pi;
static Component make(const char* id, const char* type, std::vector<std::string> nodes) { Component c; c.id = id; c.type = type; c.nodes = std::move(nodes); return c; }
static Component R(const char* id, const char* a, const char* b, double v) { return make(id, "R", {a, b}).set("value", v); }
static Component V(const char* id, const char* a, const char* b, double dc) { return make(id, "V", {a, b}).set("offset", dc); }
static Circuit divider() { return {{V("V1", "in", "0", 10), R("R1", "in", "out", 1000), R("R2", "out", "0", 3000)}}; }
static double at(const Dataset& d, const char* sig, size_t k) { const Signal* s = d.find(sig); if (!s || k >= s->re.size()) { CHECK_MSG(false, std::string("no ") + sig); return NAN; } return s->re[k]; }
static std::complex<double> cat(const Dataset& d, const char* sig, size_t k) { const Signal* s = d.find(sig); if (!s || k >= s->im.size()) { CHECK_MSG(false, std::string("no ") + sig); return NAN; } return {s->re[k], s->im[k]}; }

TEST(an_sweep_values) {
    auto v = sweepValues({Sweep::Scale::Linear, 0, 1, 11}); CHECK(v.size() == 11); NEAR(v[3], 0.3, 1e-15); NEAR(v.back(), 1, 0); CHECK(sweepValues({Sweep::Scale::Linear, 2, 2, 1}) == std::vector<double>{2});
    v = sweepValues({Sweep::Scale::Decade, 10, 1000, 2}); CHECK(v.size() == 5); NEAR(v[1], std::sqrt(1000.0), 1e-9); NEAR(v.back(), 1000, 1e-9);
    v = sweepValues({Sweep::Scale::Octave, 1, 8, 1}); CHECK(v.size() == 4); NEAR(v[3], 8, 1e-12); v = sweepValues({Sweep::Scale::Decade, 10, 50, 1}); CHECK(v.size() == 1);
    THROWS(sweepValues({Sweep::Scale::Decade, 0, 10, 5})); THROWS(sweepValues({Sweep::Scale::Decade, 10, 1, 5})); THROWS(sweepValues({Sweep::Scale::Linear, 0, 1, 0})); THROWS(sweepValues({Sweep::Scale::Linear, 0, 1, 1}));
    THROWS(sweepValues({Sweep::Scale::Linear, 0, 1, 2000000})); THROWS(sweepValues({Sweep::Scale::Linear, 0, NAN, 3}));
}
TEST(an_operating_point) {
    Analysis a; const Dataset d = run(divider(), a); CHECK(d.type == Analysis::Type::OP && d.x == std::vector<double>{0}); EQ(d.xName, "");
    std::vector<std::string> names; for (auto& s : d.signals) names.push_back(s.name); CHECK((names == std::vector<std::string>{"I(R1)", "I(R2)", "I(V1)", "V(in)", "V(out)"}));
    NEAR(at(d, "V(out)", 0), 7.5, 1e-6); NEAR(at(d, "I(V1)", 0), -2.5e-3, 1e-9); EQ(d.find("V(out)")->unit, "V"); EQ(d.find("I(R1)")->unit, "A"); CHECK(d.find("V(0)") == nullptr && d.find("V(nope)") == nullptr); CHECK(d.find("V(in)")->im.empty());
    a.save = {"V(out)"}; const Dataset one = run(divider(), a); CHECK(one.signals.size() == 1); a.save = {"V(nope)"}; THROWS(run(divider(), a)); a.save = {"I(R9)"}; THROWS(run(divider(), a)); a.save = {"out"}; THROWS(run(divider(), a));
}
TEST(an_dc_sweep) {
    Analysis a; a.type = Analysis::Type::DC; a.part = "V1"; a.param = "offset"; a.sweep = {Sweep::Scale::Linear, -10, 10, 21}; Dataset d = run(divider(), a);
    EQ(d.xName, "V1.offset"); EQ(d.xUnit, "V"); CHECK(d.x.size() == 21); for (size_t k = 0; k < d.x.size(); ++k) NEAR(at(d, "V(out)", k), 0.75 * d.x[k], 1e-6);
    a.part = "R2"; a.param = "value"; a.sweep = {Sweep::Scale::Decade, 100, 1e5, 5}; d = run(divider(), a); EQ(d.xUnit, "Ohm"); for (size_t k = 0; k < d.x.size(); ++k) NEAR(at(d, "V(out)", k), 10 * d.x[k] / (1000 + d.x[k]), 1e-6);
    Circuit dio{{V("V1", "in", "0", 0), R("R1", "in", "d", 1000), make("D1", "D", {"d", "0"})}}; a.part = "V1"; a.param = "offset"; a.sweep = {Sweep::Scale::Linear, -5, 5, 101}; d = run(dio, a);
    bool rising = true; for (size_t k = 1; k < d.x.size(); ++k) rising = rising && at(d, "I(D1)", k) >= at(d, "I(D1)", k - 1); CHECK(rising); CHECK(at(d, "V(d)", 100) > 0.6 && at(d, "V(d)", 100) < 0.75); NEAR(at(d, "V(d)", 0), -5, 1e-3);
    a.part = "R9"; THROWS(run(divider(), a)); a.part = "R1"; a.param = "beta"; THROWS(run(divider(), a)); a.param = "value"; a.sweep = {Sweep::Scale::Linear, -100, 100, 3}; THROWS(run(divider(), a));   // R1 = -100 is not a resistor
}
TEST(an_ac) {
    const double fc = 1 / (2 * PI * 1e-3); Circuit c{{V("V1", "in", "0", 0), R("R1", "in", "o", 1000), make("C1", "C", {"o", "0"}).set("value", 1e-6)}};
    Analysis a; a.type = Analysis::Type::AC; a.source = "V1"; a.sweep = {Sweep::Scale::Decade, fc / 100, fc * 100, 10}; const Dataset d = run(c, a);
    EQ(d.xName, "frequency"); EQ(d.xUnit, "Hz"); CHECK(d.x.size() == 41); const size_t k = 20; NEAR(d.x[k], fc, fc * 1e-9);
    NEAR(magnitudeDb(*d.find("V(o)"), k), -3.0103, 1e-3); NEAR(phaseDeg(*d.find("V(o)"), k), -45, 1e-3); NEAR(magnitudeDb(*d.find("V(o)"), 0), 0, 1e-3); NEAR(magnitudeDb(*d.find("V(o)"), 40), -40, 0.01);
    for (size_t i = 0; i < d.x.size(); ++i) { const auto ir = cat(d, "I(R1)", i), ic = cat(d, "I(C1)", i), iv = cat(d, "I(V1)", i); NEAR(std::abs(ir - ic), 0, 1e-11); NEAR(std::abs(iv + ir), 0, 1e-11); }   // gmin leaks 1e-12 A per volt at every node
    NEAR(std::abs(cat(d, "I(C1)", k)), 2 * PI * fc * 1e-6 / std::sqrt(2.0), 1e-9); NEAR(std::abs(cat(d, "V(in)", k) - std::complex<double>(1, 0)), 0, 1e-12);
    Component ib = make("IB", "I", {"0", "b"}).set("offset", 10e-6); Circuit amp{{V("VCC", "vcc", "0", 12), R("RC", "vcc", "c", 5000), ib, make("Q1", "NPN", {"c", "b", "0"})}};
    a.source = "IB"; a.sweep = {Sweep::Scale::Linear, 1000, 1000, 1}; const Dataset q = run(amp, a); NEAR(std::abs(cat(q, "I(Q1)", 0)), 100, 0.5);   // small-signal current gain beta
    NEAR(std::abs(cat(q, "V(c)", 0)), 100 * 5000, 2500); a.source = "RC"; THROWS(run(amp, a)); a.source = "nope"; THROWS(run(amp, a));
}
TEST(an_tran_start) {
    Circuit rc{{V("V1", "in", "0", 5), R("R1", "in", "c", 1000), make("C1", "C", {"c", "0"}).set("value", 1e-6)}};
    Analysis a; a.type = Analysis::Type::Tran; a.tstop = 1e-3; a.tstep = 1e-6; Dataset d = run(rc, a); EQ(d.xName, "time"); EQ(d.xUnit, "s"); CHECK(d.x.size() == 1001); NEAR(d.x.back(), 1e-3, 1e-15); NEAR(d.x[0], 0, 0);
    for (size_t k = 0; k < d.x.size(); k += 100) { NEAR(at(d, "V(c)", k), 5, 1e-6); NEAR(at(d, "I(C1)", k), 0, 1e-9); }                       // from the operating point: nothing happens
    a.uic = true; d = run(rc, a); NEAR(at(d, "V(c)", 0), 0, 1e-9); NEAR(at(d, "V(c)", 1000), 5 * (1 - std::exp(-1.0)), 5e-3);
    Simulator s(rc, 1e-6); for (size_t k = 1; k <= 1000; ++k) { s.step(); if (k % 97 == 0) {                                                   // uic starts like the live simulator,
        const double exact = 5 * (1 - std::exp(-(double) k * 1e-6 / 1e-3)); NEAR(at(d, "V(c)", k), exact, 5e-7); NEAR(s.voltage("c"), exact, 5e-6); } } // the step control makes it more exact
    Circuit rl{{V("V1", "in", "0", 10), R("R1", "in", "x", 100), make("L1", "L", {"x", "0"}).set("value", 0.01)}}; a.uic = false; a.tstop = 1e-4; a.tstep = 1e-7; d = run(rl, a); NEAR(at(d, "I(L1)", 0), 0.1, 1e-9); NEAR(at(d, "I(L1)", 1000), 0.1, 1e-9);
    Circuit bias{{V("V1", "vcc", "0", 12), R("R1", "vcc", "b", 47e3), R("R2", "b", "0", 10e3), R("RC", "vcc", "c", 4700), R("RE", "e", "0", 1000), make("Q1", "NPN", {"c", "b", "e"}), make("CE", "C", {"e", "0"}).set("value", 100e-6)}};
    const Solution op = solveDC(bias); a.tstop = 1e-3; a.tstep = 1e-5; d = run(bias, a); NEAR(at(d, "V(c)", 0), op.voltages.at("c"), 1e-6); NEAR(at(d, "V(c)", 100), op.voltages.at("c"), 1e-5);
    a.tstep = 0; THROWS(run(rc, a)); a.tstep = 1e-6; a.tstop = -1; THROWS(run(rc, a));
}
TEST(an_tran_step_control) {
    // A square wave into an RC, its edges between the output points (every 3e-4 s, edges every 5e-3 s): the steps land on
    // each edge, so after it the curve follows the exponential (to the per-step tolerance of 1e-4 V/V, added up over the
    // decay).  A fixed step of 3e-4 s would see the edge up to 0.1 ms late: about 0.19 V off.
    Wave sq; sq.type = Wave::Type::Square; sq.amplitude = 1; sq.freq = 100; const double tau = 1e-3;
    Circuit rc{{make("V1", "V", {"in", "0"}).setWave(sq), R("R1", "in", "c", 1000), make("C1", "C", {"c", "0"}).set("value", 1e-6)}};
    Analysis a; a.type = Analysis::Type::Tran; a.tstop = 15e-3; a.tstep = 3e-4; Dataset d = run(rc, a); double worst = 0;
    for (size_t k = 0; k < d.x.size(); ++k) {   // from the operating point at +1 V: down at 5 ms, up at 10 ms
        const double t = d.x[k], exact = t < 5e-3 ? 1 : (t < 10e-3 ? -1 + 2 * std::exp(-(t - 5e-3) / tau) : 1 - 2 * (1 - std::exp(-5)) * std::exp(-(t - 10e-3) / tau));
        worst = std::max(worst, std::abs(at(d, "V(c)", k) - exact));
    }
    CHECK_MSG(worst < 1e-3, "the RC differs from the exponential by " + std::to_string(worst) + " V");
    a.tmax = 3e-5; const Dataset fine = run(rc, a); CHECK(fine.x.size() == d.x.size()); worst = 0;       // a smaller largest step: the same curve
    for (size_t k = 0; k < d.x.size(); ++k) worst = std::max(worst, std::abs(at(fine, "V(c)", k) - at(d, "V(c)", k))); CHECK_MSG(worst < 1e-3, std::to_string(worst));
    a.tmax = -1; THROWS(run(rc, a));
    // A lossless LC tank, 20 output points per period: the steps between them follow the truncation error, so after 10 periods
    // the phase is still close.  Trapezoidal at the output step alone would be 0.5 rad behind.  The error allowed is per step:
    // in a tank that never damps it adds up, about 2.5e-3 V per period here.
    const double w = 1 / std::sqrt(1e-3 * 1e-6), period = 2 * PI / w;
    Circuit lc{{make("L1", "L", {"a", "0"}).set("value", 1e-3), make("C1", "C", {"a", "0"}).set("value", 1e-6).set("ic", 1)}};
    Analysis b; b.type = Analysis::Type::Tran; b.uic = true; b.tstep = period / 20; b.tstop = 10 * period; const Dataset t = run(lc, b); worst = 0;
    for (size_t k = 0; k < t.x.size(); ++k) worst = std::max(worst, std::abs(at(t, "V(a)", k) - std::cos(w * t.x[k])));
    CHECK_MSG(worst < 0.03, "the LC tank differs from cos(wt) by " + std::to_string(worst) + " V");
}
TEST(an_diode_model) {
    // RS puts an internal node between the resistance and the junction: it is not a signal of its own, and the diode's
    // current is the one through RS (the same as through R1).
    Circuit c{{V("V1", "in", "0", 5), R("R1", "in", "a", 1000), make("D1", "D", {"a", "0"}).set("rs", 50)}};
    Analysis op; op.type = Analysis::Type::OP; const Dataset d = run(c, op);
    CHECK(d.signals.size() == 5);   // V(in) V(a) I(V1) I(R1) I(D1)
    NEAR(at(d, "I(D1)", 0), at(d, "I(R1)", 0), 1e-12);
    NEAR(at(d, "V(a)", 0) - at(d, "I(D1)", 0) * 50, 0.0258649 * std::log(at(d, "I(D1)", 0) / 1e-14 + 1), 1e-6);   // the junction behind RS
    // The live simulator runs it, and refuses an update that would add or remove the internal node.
    Simulator s(c, 1e-6); s.step(); NEAR(s.current("D1"), at(d, "I(D1)", 0), 1e-9);
    Component bigger = c.components[2]; bigger.set("rs", 80); s.update(bigger); s.step();
    Component none = c.components[2]; none.set("rs", 0); THROWS(s.update(none));
    // The coefficients that 1 - m and 1 - fc divide by, and the non-negative model parameters.
    Circuit bad = c; bad.components[2].set("m", 0.95); THROWS(run(bad, op));
    bad = c; bad.components[2].set("fc", 0.97); THROWS(run(bad, op));
    bad = c; bad.components[2].set("tt", -1e-9); THROWS(run(bad, op));
    bad = c; bad.components[2].set("bv", 0).set("cjo", 0); (void) run(bad, op);   // 0: no breakdown, no capacitance
}

TEST(an_bjt_model) {
    // Early effect alone: Ic = Is (exp(vbe/Vt) - 1) (1 - vbc/VAF), and RB RC RE add internal nodes that are not signals.
    Circuit c{{V("VB", "b", "0", 0.65), V("VC", "c", "0", 5), make("Q1", "NPN", {"c", "b", "0"}).set("vaf", 50)}};
    Analysis op; op.type = Analysis::Type::OP; Dataset d = run(c, op);
    const double ifwd = 1e-14 * (std::exp(0.65 / 0.0258649) - 1);
    NEAR(-at(d, "I(VC)", 0), ifwd * (1 + 4.35 / 50), 1e-4 * ifwd);
    c.components[2].set("rb", 100).set("rc", 5).set("re", 2); d = run(c, op); CHECK(d.signals.size() == 5);   // V(b) V(c) I(VB) I(VC) I(Q1): no inside nodes
    NEAR(at(d, "I(Q1)", 0), -at(d, "I(VC)", 0), 1e-10);   // to the Newton tolerance
    // The live simulator refuses an update that adds or removes an internal node, takes one that keeps them.
    Simulator s(c, 1e-6); s.step(); Component q = c.components[2]; q.set("rb", 150); s.update(q); s.step();
    q.set("re", 0); THROWS(s.update(q));
    Circuit bad = c; bad.components[2].set("mjc", 0.96); THROWS(run(bad, op));
}

TEST(an_mos_model) {
    // A PMOS in saturation: Id = kp/2 (vgs - vth)^2 (1 + lambda |vds|), flowing out of its drain.
    Circuit c{{V("VS", "s", "0", 5), V("VG", "g", "0", 2), V("VD", "d", "0", 1),
               make("M1", "PMOS", {"d", "g", "s"}).set("vth", -1).set("kp", 2e-3).set("lambda", 0.02)}};
    Analysis op; op.type = Analysis::Type::OP; Dataset d = run(c, op);
    const double id = 2e-3 / 2 * (3 - 1) * (3 - 1) * (1 + 0.02 * 4);
    NEAR(at(d, "I(M1)", 0), -id, 1e-9 * id);   // into the drain: negative
    // Four pins: the bulk below the source raises the threshold (body effect) and the current falls.
    Circuit b{{V("VD", "d", "0", 5), V("VG", "g", "0", 3), V("VB", "b", "0", -3),
               make("M1", "NMOS4", {"d", "g", "0", "b"}).set("vth", 1).set("kp", 1e-3).set("gamma", 0.5)}};
    d = run(b, op);
    const double von = 1 + 0.5 * (std::sqrt(0.6 + 3) - std::sqrt(0.6));
    NEAR(at(d, "I(M1)", 0), 1e-3 / 2 * (3 - von) * (3 - von), 1e-9);
    // The live simulator runs it with RD and refuses an update that removes RD's internal node.
    b.components[3].set("rd", 10); Simulator s(b, 1e-7); s.step(); Component m = b.components[3]; m.set("rd", 0); THROWS(s.update(m));
    Circuit bad = c; bad.components[3].set("ld", 60e-6); THROWS(run(bad, op));   // L - 2 LD <= 0
}

TEST(an_jfet_model) {
    // Saturation: Id = beta (vgs - vto)^2 (1 + lambda vds); a P-channel the same with every sign turned round.
    Circuit n{{V("VD", "d", "0", 8), V("VG", "g", "0", -1), make("J1", "NJFET", {"d", "g", "0"}).set("vto", -3).set("beta", 1e-3).set("lambda", 0.01)}};
    Analysis op; op.type = Analysis::Type::OP; const Dataset dn = run(n, op);
    const double id = 1e-3 * 4 * (1 + 0.08);
    NEAR(at(dn, "I(J1)", 0), id, 1e-10);   // plus the gate-drain leakage and gmin: about 1e-11 A
    Circuit p{{V("VD", "d", "0", -8), V("VG", "g", "0", 1), make("J1", "PJFET", {"d", "g", "0"}).set("vto", -3).set("beta", 1e-3).set("lambda", 0.01)}};
    NEAR(at(run(p, op), "I(J1)", 0), -id, 1e-10);
    Circuit bad = n; bad.components[2].set("pb", -4); THROWS(run(bad, op));   // pb must be above vto
}

TEST(an_controlled_and_coupled) {
    // E doubles, H turns the current of VS into a voltage; a part that is not there, or of the wrong type, is named.
    Circuit c{{V("V1", "in", "0", 1.5), make("E1", "E", {"e", "0", "in", "0"}).set("gain", 2), R("RE", "e", "x", 1000), V("VS", "x", "0", 0)}};
    Component h = make("H1", "H", {"h", "0"}).set("r", 500); h.refs = {"VS"}; c.components.push_back(h); c.components.push_back(R("RH", "h", "0", 1e3));
    Analysis op; op.type = Analysis::Type::OP; const Dataset d = run(c, op);
    NEAR(at(d, "V(e)", 0), 3, 1e-9); NEAR(at(d, "V(h)", 0), 500 * 3e-3, 1e-9);
    Circuit bad = c; bad.components[4].refs = {"RE"}; THROWS(run(bad, op)); bad.components[4].refs = {"V9"}; THROWS(run(bad, op));
    // K: an ideal 1:2 transformer (k = 1, L2 = 4 L1) driving a resistor; in AC far above R/L the output is twice the input
    // (less the 1 mOhm source resistance, which a DC short across a source needs).
    Circuit t{{make("V1", "V", {"in", "0"}).set("offset", 0), R("RS", "in", "p", 1e-3), make("L1", "L", {"p", "0"}).set("value", 1e-3), make("L2", "L", {"s", "0"}).set("value", 4e-3), R("RL", "s", "0", 10)}};
    Component k = make("K1", "K", {}).set("k", 1); k.refs = {"L1", "L2"}; t.components.push_back(k);
    Analysis ac; ac.type = Analysis::Type::AC; ac.source = "V1"; ac.sweep.start = ac.sweep.stop = 1e5; ac.sweep.points = 1;
    const Dataset a = run(t, ac); const Signal* vs = a.find("V(s)"); CHECK(vs != nullptr);
    if (vs) NEAR(std::hypot(vs->re[0], vs->im[0]), 2, 2e-3);
    Circuit self = t; self.components[5].refs = {"L1", "L1"}; THROWS(run(self, op));
}

TEST(an_cancel_and_progress) {
    Circuit rc{{make("V1", "V", {"in", "0"}).setWave({Wave::Type::Sine, 0, 1, 1e3, 0, 0.5}), R("R1", "in", "c", 1000), make("C1", "C", {"c", "0"}).set("value", 1e-6)}};
    Analysis a; a.type = Analysis::Type::Tran; a.tstop = 1e-2; a.tstep = 1e-6; std::atomic<bool> stop{true}; std::atomic<double> progress{-1};
    bool cancelled = false; try { run(rc, a, {&stop, &progress}); } catch (const Cancelled&) { cancelled = true; } CHECK(cancelled);
    stop = false; run(rc, a, {&stop, &progress}); NEAR(progress.load(), 1, 0);
    a.tstop = 5; a.save = {"V(c)"}; stop = false; progress = 0; const auto t0 = std::chrono::steady_clock::now(); std::thread later([&] { std::this_thread::sleep_for(std::chrono::milliseconds(100)); stop = true; });
    cancelled = false; try { run(rc, a, {&stop, &progress}); } catch (const Cancelled& e) { cancelled = std::string(e.what()).size() > 0; } later.join();
    const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); CHECK(cancelled); CHECK_MSG(s < 0.5, std::to_string(s) + " s until the cancel was seen"); CHECK(progress.load() > 0 && progress.load() < 0.5);
}
TEST(an_threads_share_nothing) {
    Circuit c{{make("V1", "V", {"in", "0"}).setWave({Wave::Type::Square, 0, 5, 1e3, 0, 0.5}), R("R1", "in", "d", 1000), make("D1", "D", {"d", "o"}), make("C1", "C", {"o", "0"}).set("value", 1e-6), R("R2", "o", "0", 1e4)}};
    Analysis a; a.type = Analysis::Type::Tran; a.tstop = 5e-3; a.tstep = 1e-6; const Dataset alone = run(c, a); Dataset d[4];
    std::vector<std::thread> t; for (auto& x : d) t.emplace_back([&] { x = run(c, a); }); for (auto& x : t) x.join();
    for (auto& x : d) CHECK(x.find("V(o)") && x.find("V(o)")->re == alone.find("V(o)")->re);
}

// An ideal edge straight into a capacitor, as the gate drivers of a switching converter make: the current of the source is
// then C / h times rounding in the shortest steps, which once made the step control give up or crawl for ever.
TEST(tran_ideal_edges_into_capacitors) {
    for (const char* c : { "10n", "100n", "1u" })
        for (const char* r : { "1m", "10" }) {
            const SpiceDeck d = readSpice(std::string("edges\nVCK ck 0 PULSE(0 1 0 5n 5n 440n 6.556u)\nRQ ck q 1k\nCQ q 0 10p\nVB hb 0 40\nCB hb 0 2200u\n"
                "BG gx sw V={v(q)>0.5 ? 12 : 0}\nCX gx sw ") + c + "\nRS sw 0 " + r + "\nCS sw hb " + c + "\n.tran 1u 200u 0 100n\n.meas tran vavg avg v(gx) from=0 to=200u\n");
            const Dataset g = run(d.circuit, d.analyses[0]);
            CHECK(g.x.size() == 201);
            const std::vector<MeasureResult> m = measureAll(d.measures, g);
            CHECK_MSG(m.size() == 1 && m[0].error.empty() && std::abs(m[0].value - 0.84) < 0.01, std::string(c) + " " + r + ": " + std::to_string(m[0].value));
        }
}
