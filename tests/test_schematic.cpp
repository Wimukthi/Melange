// Acceptance tests of the drawing, its file format and the built-in examples.  Read-only.
#include <algorithm>
#include <cmath>
#include <set>
#include "../src/core/schematic.h"
#include "check.h"
using namespace ohm;

static Part part(const char* id, Kind k, int x, int y, int rot = 0, double v = 1000) { Part p; p.comp.id = id; p.comp.kind = k; p.comp.value = v; p.pos = {x, y}; p.rot = rot; return p; }
static Part mark(const char* id, Part::Type t, int x, int y) { Part p; p.type = t; p.comp.id = id; p.pos = {x, y}; return p; }
static Part gnd(int x, int y, const char* id = "GND1") { return mark(id, Part::Type::Ground, x, y); }

TEST(sch_pins) {
    auto is = [](std::vector<Pt> a, std::vector<Pt> b) { return a == b; };
    CHECK(is(pinPositions(part("R1", Kind::R, 10, 10)), {{8, 10}, {12, 10}})); CHECK(is(pinPositions(part("R1", Kind::R, 10, 10, 1)), {{10, 8}, {10, 12}})); CHECK(is(pinPositions(part("R1", Kind::R, 10, 10, 2)), {{12, 10}, {8, 10}}));
    CHECK(is(pinPositions(part("Q1", Kind::NPN, 10, 10)), {{11, 8}, {8, 10}, {11, 12}})); CHECK(is(pinPositions(part("U1", Kind::OpAmp, 10, 10)), {{13, 10}, {7, 11}, {7, 9}})); CHECK(is(pinPositions(part("U1", Kind::OpAmp, 10, 10, 3)), {{10, 7}, {11, 13}, {9, 13}}));
    CHECK(is(pinPositions(gnd(3, 4)), {{3, 4}}));
}
TEST(sch_connections) {
    Schematic s; s.parts = {part("V1", Kind::V, 0, 2, 1), part("R1", Kind::R, 4, 0), part("R2", Kind::R, 8, 2, 1), gnd(0, 4), gnd(8, 4, "GND2"), mark("P1", Part::Type::Probe, 7, 0)};
    s.wires = {{{0, 0}, {2, 0}}, {{6, 0}, {8, 0}}};
    auto n = buildNetlist(s); auto& p = n.pinNodes;
    EQ(p["V1"][0], p["R1"][0]); EQ(p["R1"][1], p["R2"][0]); EQ(p["R2"][1], "0"); EQ(p["V1"][1], "0"); EQ(n.probes["P1"], p["R1"][1]); CHECK(p["R1"][0] != p["R1"][1]); CHECK(n.circuit.components.size() == 3); CHECK(n.warnings.empty());
    s.wires.push_back({{7, -3}, {7, 3}}); n = buildNetlist(s); EQ(n.pinNodes["R1"][1], n.pinNodes["R2"][0]);            // a probe's pin joins both wires it touches
    Schematic c; c.parts = {part("R1", Kind::R, -2, 5), part("R2", Kind::R, 5, -2, 1), part("R3", Kind::R, 12, 5), part("R4", Kind::R, 5, 12, 1), gnd(-4, 5)};
    c.wires = {{{0, 5}, {10, 5}}, {{5, 0}, {5, 10}}}; n = buildNetlist(c);
    EQ(n.pinNodes["R1"][1], n.pinNodes["R3"][0]); EQ(n.pinNodes["R2"][1], n.pinNodes["R4"][0]); CHECK(n.pinNodes["R1"][1] != n.pinNodes["R2"][1]);   // crossing wires
    c.wires[1].b = {5, 5}; c.wires.push_back({{5, 5}, {5, 10}}); n = buildNetlist(c); EQ(n.pinNodes["R1"][1], n.pinNodes["R2"][1]); EQ(n.pinNodes["R1"][1], n.pinNodes["R4"][0]);   // T joints
    CHECK(!n.warnings.empty());                                                                                         // R2, R3, R4 have open pins
    Schematic none; none.parts = {part("R1", Kind::R, 0, 0)}; THROWS(buildNetlist(none)); none.parts = {part("R1", Kind::R, 0, 0), part("R1", Kind::R, 9, 0), gnd(0, 9)}; THROWS(buildNetlist(none));
}
static bool same(const Schematic& a, const Schematic& b) {
    if (a.title != b.title || a.dt != b.dt || a.secondsPerDiv != b.secondsPerDiv || a.parts.size() != b.parts.size() || a.wires.size() != b.wires.size()) return false;
    for (size_t i = 0; i < a.wires.size(); ++i) if (!(a.wires[i].a == b.wires[i].a && a.wires[i].b == b.wires[i].b)) return false;
    for (size_t i = 0; i < a.parts.size(); ++i) {
        const Part &p = a.parts[i], &q = b.parts[i]; const Component &c = p.comp, &d = q.comp; const Wave &w = c.wave, &v = d.wave;
        if (p.type != q.type || !(p.pos == q.pos) || p.rot != q.rot || c.id != d.id || c.kind != d.kind || c.value != d.value || c.ic != d.ic || c.closed != d.closed || c.is != d.is || c.n != d.n || c.beta != d.beta ||
            c.betaR != d.betaR || c.vth != d.vth || c.kp != d.kp || c.gain != d.gain || c.vmax != d.vmax || c.vmin != d.vmin || w.type != v.type || w.offset != v.offset || w.amplitude != v.amplitude || w.freq != v.freq ||
            w.phaseDeg != v.phaseDeg || w.duty != v.duty) return false;
    }
    return true;
}
TEST(sch_file_round_trip) {
    Schematic s; s.title = "A \"quoted\" title, with \\ and\nnew line \xC2\xB5"; s.dt = 1.0 / 3e6; s.secondsPerDiv = 0.1; Part p = part("V1", Kind::V, -5, 7, 3); p.comp.wave = {Wave::Type::Triangle, 0.1, 1.0 / 3, 12345.678, -12.5, 0.3};
    p.comp.ic = -0.7; p.comp.closed = true; p.comp.is = 2.5e-15; p.comp.n = 1.7; p.comp.beta = 220; p.comp.betaR = 3; p.comp.vth = 1.1; p.comp.kp = 0.33; p.comp.gain = 2e6; p.comp.vmax = 4.9; p.comp.vmin = 0.1;
    s.parts = {p, part("M1", Kind::NMOS, 1, 2, 2), gnd(9, 9), mark("P1", Part::Type::Probe, 4, 4)}; s.wires = {{{-1, 2}, {3, 2}}, {{0, 0}, {0, -8}}};
    CHECK(same(loadSchematic(saveSchematic(s)), s)); CHECK(same(loadSchematic(saveSchematic(Schematic{})), Schematic{}));
    for (auto& e : examples()) CHECK_MSG(same(loadSchematic(saveSchematic(e.schematic)), e.schematic), e.key);
    const std::string good = saveSchematic(s); THROWS(loadSchematic("")); THROWS(loadSchematic("hello")); THROWS(loadSchematic(good + "\nrubbish here"));
    for (size_t n = 1; n < good.size(); n += 3) { try { (void) loadSchematic(good.substr(0, n)); } catch (const CircuitError&) {} }   // anything else is a crash
}

struct Trace { double lo = 1e99, hi = -1e99, mean = 0; int rises = 0; };
static const Example* find(const char* key) { for (auto& e : examples()) if (e.key == key) return &e; return nullptr; }
/// the first probe of an example over the last half of `seconds`
static Trace run(const Example& e, double seconds) {
    auto n = buildNetlist(e.schematic); Simulator s(n.circuit, e.schematic.dt); const std::string node = n.probes.begin()->second; const int N = (int) std::min(400000.0, seconds / e.schematic.dt); Trace t; std::vector<double> v;
    for (int i = 0; i < N; ++i) { s.step(); if (i >= N / 2) v.push_back(s.voltage(node)); }
    for (double x : v) { t.lo = std::min(t.lo, x); t.hi = std::max(t.hi, x); t.mean += x / (double) v.size(); } const double m = (t.lo + t.hi) / 2; for (size_t i = 1; i < v.size(); ++i) t.rises += v[i - 1] < m && v[i] >= m; return t;
}
TEST(sch_examples_exist_and_run) {
    std::set<std::string> keys; for (auto& e : examples()) { CHECK_MSG(keys.insert(e.key).second, e.key); CHECK_MSG(!e.name.empty() && e.description.size() > 20, e.key); }
    for (const char* k : {"rc-charge", "rlc-ringing", "half-wave", "bridge", "inverting-amp", "ce-amp", "astable", "buck", "sallen-key", "diode-clipper"}) CHECK_MSG(keys.count(k), k);
    for (auto& e : examples()) {
        auto n = buildNetlist(e.schematic); CHECK_MSG(n.warnings.empty(), e.key + ": " + (n.warnings.empty() ? "" : n.warnings[0])); CHECK_MSG(!n.probes.empty(), e.key);
        CHECK_MSG(e.schematic.secondsPerDiv / e.schematic.dt >= 20 && e.schematic.secondsPerDiv / e.schematic.dt <= 20000, e.key + ": dt does not suit the time base");
        auto t = run(e, e.schematic.secondsPerDiv * 10); CHECK_MSG(std::isfinite(t.lo) && std::isfinite(t.hi) && t.hi < 1000 && t.lo > -1000, e.key);
        std::vector<Pt> all; for (auto& p : e.schematic.parts) { for (auto& q : e.schematic.parts) if (&p < &q && p.type == Part::Type::Component && q.type == Part::Type::Component) CHECK_MSG(std::abs(p.pos.x - q.pos.x) >= 3 || std::abs(p.pos.y - q.pos.y) >= 3, e.key + ": " + p.comp.id + " overlaps " + q.comp.id); }
        for (auto& w : e.schematic.wires) CHECK_MSG((w.a.x == w.b.x) != (w.a.y == w.b.y), e.key + ": a wire must be horizontal or vertical, not a point");
    }
}
TEST(sch_examples_behave) {       // the first probe in id order must show the interesting output
    if (auto* e = find("astable")) { auto t = run(*e, e->schematic.secondsPerDiv * 20); CHECK_MSG(t.rises >= 3, "astable must oscillate by itself"); CHECK(t.hi - t.lo > 2); } else CHECK(false);
    if (auto* e = find("half-wave")) { auto t = run(*e, e->schematic.secondsPerDiv * 20); CHECK(t.hi > 1 && t.lo > -1); } else CHECK(false);
    if (auto* e = find("bridge")) { auto t = run(*e, e->schematic.secondsPerDiv * 20); CHECK(t.mean > 1 && t.lo > -1); } else CHECK(false);
    if (auto* e = find("inverting-amp")) { auto t = run(*e, e->schematic.secondsPerDiv * 10); CHECK(t.hi - t.lo > 1 && t.rises >= 2); } else CHECK(false);
    if (auto* e = find("ce-amp")) { auto t = run(*e, e->schematic.secondsPerDiv * 20); CHECK(t.hi - t.lo > 0.5 && t.rises >= 2); } else CHECK(false);
    if (auto* e = find("buck")) { double vin = 0; for (auto& p : e->schematic.parts) if (p.comp.kind == Kind::V && p.comp.wave.type == Wave::Type::DC) vin = std::max(vin, p.comp.wave.offset); auto t = run(*e, e->schematic.secondsPerDiv * 40); CHECK(t.mean > 0.15 * vin && t.mean < 0.85 * vin); CHECK_MSG(t.hi - t.lo < 0.2 * t.mean, "the output must be smoothed"); } else CHECK(false);
}
/// Does the wire enter the inside of the part's symbol?  Pins lie on the edge, so ordinary connections do not count.
static bool crossesBody(const Part& p, const Wire& w) {
    double x0, y0, x1, y1;                                                  // the symbol at rot 0
    if (p.type == Part::Type::Probe) return false;
    if (p.type == Part::Type::Ground) { x0 = -1; y0 = 0; x1 = 1; y1 = 1; }
    else if (p.comp.kind == Kind::OpAmp) { x0 = -3; y0 = -2; x1 = 3; y1 = 2; }
    else if (p.comp.kind == Kind::NPN || p.comp.kind == Kind::PNP || p.comp.kind == Kind::NMOS) { x0 = -2; y0 = -2; x1 = 1.5; y1 = 2; }
    else { x0 = -2; y0 = -1; x1 = 2; y1 = 1; }
    for (int r = 0; r < p.rot; ++r) { const double a = -y1, b = -y0, c = x0, d = x1; x0 = a; x1 = b; y0 = c; y1 = d; }
    const double ax = std::min(w.a.x, w.b.x) - p.pos.x, bx = std::max(w.a.x, w.b.x) - p.pos.x, ay = std::min(w.a.y, w.b.y) - p.pos.y, by = std::max(w.a.y, w.b.y) - p.pos.y;
    return bx > x0 && ax < x1 && by > y0 && ay < y1;
}
TEST(sch_examples_are_tidy) {
    auto at = [](Pt p) { return "(" + std::to_string(p.x) + "," + std::to_string(p.y) + ")"; };
    for (auto& e : examples()) {
        for (auto& p : e.schematic.parts) for (auto& w : e.schematic.wires) CHECK_MSG(!crossesBody(p, w), e.key + ": the wire " + at(w.a) + "-" + at(w.b) + " runs through the symbol of " + p.comp.id + " at " + at(p.pos));
        for (size_t i = 0; i < e.schematic.wires.size(); ++i) for (size_t j = i + 1; j < e.schematic.wires.size(); ++j) {
            const Wire &a = e.schematic.wires[i], &b = e.schematic.wires[j]; const bool ha = a.a.y == a.b.y, hb = b.a.y == b.b.y; if (ha != hb || (ha ? a.a.y != b.a.y : a.a.x != b.a.x)) continue;
            const int lo = std::max(ha ? std::min(a.a.x, a.b.x) : std::min(a.a.y, a.b.y), ha ? std::min(b.a.x, b.b.x) : std::min(b.a.y, b.b.y)), hi = std::min(ha ? std::max(a.a.x, a.b.x) : std::max(a.a.y, a.b.y), ha ? std::max(b.a.x, b.b.x) : std::max(b.a.y, b.b.y));
            CHECK_MSG(lo >= hi, e.key + ": the wires " + at(a.a) + "-" + at(a.b) + " and " + at(b.a) + "-" + at(b.b) + " lie on top of each other");
        }
        double fastest = 0; for (auto& p : e.schematic.parts) if (p.type == Part::Type::Component && (p.comp.kind == Kind::V || p.comp.kind == Kind::I) && p.comp.wave.type != Wave::Type::DC) fastest = std::max(fastest, p.comp.wave.freq);
        if (fastest > 0) CHECK_MSG(e.schematic.dt * fastest <= 0.0101, e.key + ": dt is coarser than 1/100 of a period");
        CHECK_MSG(e.schematic.secondsPerDiv * 10 / e.schematic.dt <= 60000, e.key + ": more than 60000 steps for one screen, too slow for a live scope");
    }
}
TEST(sch_old_header) {            // files from before the rename still open
    const std::string now = saveSchematic(examples()[0].schematic); CHECK(now.rfind("Melange 1\n", 0) == 0);
    EQ(saveSchematic(loadSchematic("OhmBench 1" + now.substr(9))), now); THROWS(loadSchematic("Other 1" + now.substr(9)));
}
TEST(sch_odd_input) {
    Schematic s; s.parts = {part("my part 1", Kind::R, 0, 0), gnd(-2, 0), mark("P 1", Part::Type::Probe, 2, 0)}; s.parts[1].rot = 2; s.parts[2].rot = 3; CHECK(same(loadSchematic(saveSchematic(s)), s));
    s.parts[0].comp.nodes = {"old", "junk"}; auto n = buildNetlist(s); CHECK(n.circuit.components[0].nodes.size() == 2); CHECK(n.circuit.components[0].nodes == n.pinNodes["my part 1"]);
    for (const char* bad : {"0", "-1"}) { std::string t = saveSchematic(Schematic{}); const size_t a = t.find("\ndt "); CHECK(a != std::string::npos); if (a == std::string::npos) return; const size_t b = t.find('\n', a + 1); THROWS(loadSchematic(t.substr(0, a) + "\ndt " + bad + t.substr(b))); }
}
