// Acceptance tests of the drawing, its file format and the built-in examples.  Read-only.
#include <filesystem>
#include <set>
#include <algorithm>
#include <cmath>
#include <set>
#include "../src/core/schematic.h"
#include "check.h"
using namespace ohm;

static Part part(const char* id, const char* type, int x, int y, int rot = 0, double v = 1000) { Part p; p.comp.id = id; p.comp.type = type; const std::string t = type; if (t == "R" || t == "C" || t == "L") p.comp.set("value", v); p.pos = {x, y}; p.rot = rot; return p; }
static Part mark(const char* id, Part::Type t, int x, int y) { Part p; p.type = t; p.comp.id = id; p.pos = {x, y}; return p; }
static Part gnd(int x, int y, const char* id = "GND1") { return mark(id, Part::Type::Ground, x, y); }

TEST(sch_pins) {
    auto is = [](std::vector<Pt> a, std::vector<Pt> b) { return a == b; };
    CHECK(is(pinPositions(part("R1", "R", 10, 10)), {{8, 10}, {12, 10}})); CHECK(is(pinPositions(part("R1", "R", 10, 10, 1)), {{10, 8}, {10, 12}})); CHECK(is(pinPositions(part("R1", "R", 10, 10, 2)), {{12, 10}, {8, 10}}));
    CHECK(is(pinPositions(part("Q1", "NPN", 10, 10)), {{11, 8}, {8, 10}, {11, 12}})); CHECK(is(pinPositions(part("U1", "OpAmp", 10, 10)), {{13, 10}, {7, 11}, {7, 9}})); CHECK(is(pinPositions(part("U1", "OpAmp", 10, 10, 3)), {{10, 7}, {11, 13}, {9, 13}}));
    CHECK(is(pinPositions(gnd(3, 4)), {{3, 4}}));
}
TEST(sch_connections) {
    Schematic s; s.parts = {part("V1", "V", 0, 2, 1), part("R1", "R", 4, 0), part("R2", "R", 8, 2, 1), gnd(0, 4), gnd(8, 4, "GND2"), mark("P1", Part::Type::Probe, 7, 0)};
    s.wires = {{{0, 0}, {2, 0}}, {{6, 0}, {8, 0}}};
    auto n = buildNetlist(s); auto& p = n.pinNodes;
    EQ(p["V1"][0], p["R1"][0]); EQ(p["R1"][1], p["R2"][0]); EQ(p["R2"][1], "0"); EQ(p["V1"][1], "0"); EQ(n.probes["P1"], p["R1"][1]); CHECK(p["R1"][0] != p["R1"][1]); CHECK(n.circuit.components.size() == 3); CHECK(n.warnings.empty());
    s.wires.push_back({{7, -3}, {7, 3}}); n = buildNetlist(s); EQ(n.pinNodes["R1"][1], n.pinNodes["R2"][0]);            // a probe's pin joins both wires it touches
    Schematic c; c.parts = {part("R1", "R", -2, 5), part("R2", "R", 5, -2, 1), part("R3", "R", 12, 5), part("R4", "R", 5, 12, 1), gnd(-4, 5)};
    c.wires = {{{0, 5}, {10, 5}}, {{5, 0}, {5, 10}}}; n = buildNetlist(c);
    EQ(n.pinNodes["R1"][1], n.pinNodes["R3"][0]); EQ(n.pinNodes["R2"][1], n.pinNodes["R4"][0]); CHECK(n.pinNodes["R1"][1] != n.pinNodes["R2"][1]);   // crossing wires
    c.wires[1].b = {5, 5}; c.wires.push_back({{5, 5}, {5, 10}}); n = buildNetlist(c); EQ(n.pinNodes["R1"][1], n.pinNodes["R2"][1]); EQ(n.pinNodes["R1"][1], n.pinNodes["R4"][0]);   // T joints
    CHECK(!n.warnings.empty());                                                                                         // R2, R3, R4 have open pins
    Schematic none; none.parts = {part("R1", "R", 0, 0)}; THROWS(buildNetlist(none)); none.parts = {part("R1", "R", 0, 0), part("R1", "R", 9, 0), gnd(0, 9)}; THROWS(buildNetlist(none));
}
static bool same(const Schematic& a, const Schematic& b) {
    if (a.title != b.title || a.description != b.description || a.dt != b.dt || a.secondsPerDiv != b.secondsPerDiv || a.parts.size() != b.parts.size() || a.wires.size() != b.wires.size()) return false;
    for (size_t i = 0; i < a.wires.size(); ++i) if (!(a.wires[i].a == b.wires[i].a && a.wires[i].b == b.wires[i].b)) return false;
    for (size_t i = 0; i < a.parts.size(); ++i) {
        const Part &p = a.parts[i], &q = b.parts[i];
        if (p.type != q.type || !(p.pos == q.pos) || p.rot != q.rot || p.comp.id != q.comp.id || p.comp.type != q.comp.type || p.comp.params != q.comp.params || p.comp.refs != q.comp.refs || p.comp.expr != q.comp.expr) return false;
    }
    return true;
}
TEST(sch_file_round_trip) {
    Schematic s; s.title = "A \"quoted\" title, with \\ and\nnew line \xC2\xB5"; s.dt = 1.0 / 3e6; s.secondsPerDiv = 0.1; Part p = part("V1", "V", -5, 7, 3); p.comp.setWave({Wave::Type::Triangle, 0.1, 1.0 / 3, 12345.678, -12.5, 0.3});
    Part q = part("Q1", "PNP", 20, 2, 1); q.comp.set("is", 2.5e-15).set("beta", 220).set("betaR", 3); Part u = part("U1", "OpAmp", 30, 2); u.comp.set("gain", 2e6).set("vmax", 4.9).set("vmin", 0.1);
    Part c = part("C1", "C", 40, 2, 0, 1e-7 / 3); c.comp.set("ic", -0.7); Part sw = part("S1", "Switch", 50, 2); sw.comp.set("closed", 1); Part d = part("D1", "D", 60, 2); d.comp.set("n", 1.7); Part m = part("M1", "NMOS", 1, 2, 2); m.comp.set("vth", 1.1).set("kp", 0.33);
    s.parts = {p, m, q, u, c, sw, d, part("R1", "R", 70, 2), gnd(9, 9), mark("P1", Part::Type::Probe, 4, 4)}; s.parts[7].comp.params.clear(); s.wires = {{{-1, 2}, {3, 2}}, {{0, 0}, {0, -8}}};
    const std::string text = saveSchematic(s); CHECK(text.rfind("Melange 2\n", 0) == 0); CHECK(text.find("phase") != std::string::npos && text.find("betaR") != std::string::npos);   // parameters by name
    CHECK(same(loadSchematic(text), s)); CHECK(same(loadSchematic(saveSchematic(Schematic{})), Schematic{}));
    for (auto& e : examples()) CHECK_MSG(same(loadSchematic(saveSchematic(e.schematic)), e.schematic), e.key);
    const std::string good = saveSchematic(s); THROWS(loadSchematic("")); THROWS(loadSchematic("hello")); THROWS(loadSchematic(good + "\nrubbish here"));
    for (size_t n = 1; n < good.size(); n += 3) { try { (void) loadSchematic(good.substr(0, n)); } catch (const CircuitError&) {} }   // anything else is a crash
}

struct Trace { double lo = 1e99, hi = -1e99, mean = 0; int rises = 0; };
static const Example* find(const char* key) { for (auto& e : examples()) if (e.key == key) return &e; return nullptr; }
/// the first voltage probe of an example over the last half of `seconds`
static Trace run(const Example& e, double seconds) {
    auto n = buildNetlist(e.schematic); Simulator s(n.circuit, e.schematic.dt); std::string node; for (const auto& [id, at] : n.probes) if (node.empty() && n.probeParts.count(id) == 0) node = at; const int N = (int) std::min(400000.0, seconds / e.schematic.dt); Trace t; std::vector<double> v;
    for (int i = 0; i < N; ++i) { s.step(); if (i >= N / 2) v.push_back(s.voltage(node)); }
    for (double x : v) { t.lo = std::min(t.lo, x); t.hi = std::max(t.hi, x); t.mean += x / (double) v.size(); } const double m = (t.lo + t.hi) / 2; for (size_t i = 1; i < v.size(); ++i) t.rises += v[i - 1] < m && v[i] >= m; return t;
}
TEST(sch_file_refs) {   // F H K name other parts: the names, with spaces too, come back in order
    Schematic s; Part f = part("F1", "F", 0, 0); f.comp.refs = {"V 1"}; Part bs = part("B1", "B", 20, 0); bs.comp.expr = "v(a) * 2 + (time > 1m ? 1 : 0)"; Part k = part("K1", "K", 10, 0); k.comp.refs = {"L1", "L2"}; k.comp.set("k", 0.9);
    s.parts = {f, k, bs}; const Schematic back = loadSchematic(saveSchematic(s)); CHECK(same(back, s));
    THROWS(loadSchematic("Melange 2\ntitle t\ndt 1e-6\ndiv 1e-3\npart K1 K 0 0 0 k=1 ref=L1\nend\n"));   // one inductor is not enough
}

TEST(sch_examples_exist_and_run) {
    std::set<std::string> keys; for (auto& e : examples()) { CHECK_MSG(keys.insert(e.key).second, e.key); CHECK_MSG(!e.name.empty() && e.description.size() > 20, e.key); }
    for (const char* k : {"rc-charge", "rlc-ringing", "half-wave", "bridge", "inverting-amp", "ce-amp", "astable", "buck", "sallen-key", "diode-clipper"}) CHECK_MSG(keys.count(k), k);
    for (auto& e : examples()) {
        auto n = buildNetlist(e.schematic); CHECK_MSG(n.warnings.empty(), e.key + ": " + (n.warnings.empty() ? "" : n.warnings[0])); CHECK_MSG(!n.probes.empty(), e.key); if (n.probeParts.size() == n.probes.size()) continue;
        CHECK_MSG(e.schematic.secondsPerDiv / e.schematic.dt >= 20 && e.schematic.secondsPerDiv / e.schematic.dt <= 20000, e.key + ": dt does not suit the time base");
        auto t = run(e, e.schematic.secondsPerDiv * 10); CHECK_MSG(std::isfinite(t.lo) && std::isfinite(t.hi) && t.hi < 1000 && t.lo > -1000, e.key);
        std::vector<Pt> all; for (auto& p : e.schematic.parts) { for (auto& q : e.schematic.parts) if (&p < &q && p.type == Part::Type::Component && q.type == Part::Type::Component) CHECK_MSG(std::abs(p.pos.x - q.pos.x) >= 3 || std::abs(p.pos.y - q.pos.y) >= 3, e.key + ": " + p.comp.id + " overlaps " + q.comp.id); }
        for (auto& w : e.schematic.wires) CHECK_MSG((w.a.x == w.b.x) != (w.a.y == w.b.y), e.key + ": a wire must be horizontal or vertical, not a point");
        for (const Component& c : n.circuit.components) {   // a digital part's supply pins: both used or both open
            if (findType(c.type) == nullptr || findType(c.type)->digital.empty() || c.type == "Logic") continue;
            int used = 0;
            for (size_t k = c.nodes.size() - 2; k < c.nodes.size(); ++k) {
                bool other = c.nodes[k] == "0";
                for (const Component& d : n.circuit.components) other = other || (&d != &c && std::find(d.nodes.begin(), d.nodes.end(), c.nodes[k]) != d.nodes.end());
                used += other ? 1 : 0;
            }
            CHECK_MSG(used != 1, e.key + ": " + c.id + " has one supply pin connected");
        }
    }
}
TEST(sch_examples_have_names_of_their_own) {   // the browser finds them by it: of two with one name only one would show
    std::set<std::string> names;
    for (const auto& f : std::filesystem::recursive_directory_iterator(std::string(MELANGE_SOURCE) + "/examples"))
        if (f.path().extension() == ".ohm") {
            const std::string file = f.path().stem().string();
            CHECK_MSG(names.insert(file.substr(file.find('-') + 1)).second, "two examples are called " + file.substr(file.find('-') + 1));
        }
    CHECK(names.size() == examples().size() && names.size() > 100);
}
TEST(sch_examples_behave) {       // the first probe in id order must show the interesting output
    if (auto* e = find("astable")) { auto t = run(*e, e->schematic.secondsPerDiv * 20); CHECK_MSG(t.rises >= 3, "astable must oscillate by itself"); CHECK(t.hi - t.lo > 2); } else CHECK(false);
    if (auto* e = find("half-wave")) { auto t = run(*e, e->schematic.secondsPerDiv * 20); CHECK(t.hi > 1 && t.lo > -1); } else CHECK(false);
    if (auto* e = find("bridge")) { auto t = run(*e, e->schematic.secondsPerDiv * 20); CHECK(t.mean > 1 && t.lo > -1); } else CHECK(false);
    if (auto* e = find("inverting-amp")) { auto t = run(*e, e->schematic.secondsPerDiv * 10); CHECK(t.hi - t.lo > 1 && t.rises >= 2); } else CHECK(false);
    if (auto* e = find("ce-amp")) { auto t = run(*e, e->schematic.secondsPerDiv * 20); CHECK(t.hi - t.lo > 0.5 && t.rises >= 2); } else CHECK(false);
    if (auto* e = find("buck")) { double vin = 0; for (auto& p : e->schematic.parts) if (p.comp.type == "V" && p.comp.wave().type == Wave::Type::DC) vin = std::max(vin, p.comp.wave().offset); auto t = run(*e, e->schematic.secondsPerDiv * 40); CHECK(t.mean > 0.15 * vin && t.mean < 0.85 * vin); CHECK_MSG(t.hi - t.lo < 0.2 * t.mean, "the output must be smoothed"); } else CHECK(false);
}
/// Does the wire enter the inside of the part's symbol?  Pins lie on the edge, so ordinary connections do not count.
static bool crossesBody(const Part& p, const Wire& w) {
    double x0, y0, x1, y1;                                                  // the symbol at rot 0
    if (p.type == Part::Type::Probe || p.type == Part::Type::Note) return false;
    if (p.type == Part::Type::Label) {   // the tag starts at the pin and points the way rot says, unturned (render_marks.cpp)
        const double tw = 0.36 * static_cast<double>(p.comp.expr.size()) + 0.9;
        const double ax = std::min(w.a.x, w.b.x) - p.pos.x, bx = std::max(w.a.x, w.b.x) - p.pos.x, ay = std::min(w.a.y, w.b.y) - p.pos.y, by = std::max(w.a.y, w.b.y) - p.pos.y;
        const int r = p.rot & 3;
        const double lx = r == 0 ? 0 : r == 2 ? -tw : -tw / 2, hx = r == 0 ? tw : r == 2 ? 0 : tw / 2;
        const double ly = r == 1 ? 0 : r == 3 ? -1.6 : -0.6, hy = r == 1 ? 1.6 : r == 3 ? 0 : 0.6;
        return bx > lx && ax < hx && by > ly && ay < hy;
    }
    if (p.type == Part::Type::Ground) { x0 = -1; y0 = 0; x1 = 1; y1 = 1; }
    else if (p.comp.type == "OpAmp" || p.comp.type == "Gate" || p.comp.type == "DFF" || p.comp.type == "JKFF") { x0 = -3; y0 = -2; x1 = 3; y1 = 2; }
    else if (p.comp.type == "NPN" || p.comp.type == "PNP" || p.comp.type == "NMOS") { x0 = -2; y0 = -2; x1 = 1.5; y1 = 2; }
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
        double fastest = 0; for (auto& p : e.schematic.parts) if (p.type == Part::Type::Component && (p.comp.type == "V" || p.comp.type == "I") && p.comp.wave().type != Wave::Type::DC) fastest = std::max(fastest, p.comp.wave().freq);
        if (fastest > 0) CHECK_MSG(e.schematic.dt * fastest <= 0.0101, e.key + ": dt is coarser than 1/100 of a period");
        CHECK_MSG(e.schematic.secondsPerDiv * 10 / e.schematic.dt <= 60000, e.key + ": more than 60000 steps for one screen, too slow for a live scope");
    }
}
TEST(sch_old_formats) {           // files of the first format, also from before the rename, still open
    const std::string body = "\ntitle Old\ndt 1e-06\ndiv 0.001\n"
        "part R1 R 0 0 0 4700 0 0 1e-14 1 100 1 2 0.1 100000 15 -15 dc 0 0 1000 0 0.5\n"
        "part V1 V -4 0 1 1000 0 0 1e-14 1 100 1 2 0.1 100000 15 -15 sine 0.5 2 50 90 0.5\n"
        "part C1 C 4 0 1 2.2e-06 1.5 0 1e-14 1 100 1 2 0.1 100000 15 -15 dc 0 0 1000 0 0.5\n"
        "part S1 Switch 8 0 0 1000 0 1 1e-14 1 100 1 2 0.1 100000 15 -15 dc 0 0 1000 0 0.5\n"
        "part Q1 NPN 12 0 0 1000 0 0 2e-15 1 150 2 2 0.1 100000 15 -15 dc 0 0 1000 0 0.5\n"
        "ground GND1 0 4 0\nprobe P1 2 0 0\nwire 2 0 6 0\nend\n";
    for (const char* head : {"Melange 1", "OhmBench 1"}) {
        const Schematic s = loadSchematic(head + body); CHECK(s.parts.size() == 7 && s.wires.size() == 1); EQ(s.title, "Old"); if (s.parts.size() != 7) continue;
        CHECK((s.parts[0].comp.params == std::map<std::string, double>{{"value", 4700}}));
        CHECK((s.parts[1].comp.params == std::map<std::string, double>{{"wave", 1}, {"offset", 0.5}, {"amplitude", 2}, {"freq", 50}, {"phase", 90}, {"duty", 0.5}})); CHECK(s.parts[1].rot == 1);
        CHECK((s.parts[2].comp.params == std::map<std::string, double>{{"value", 2.2e-6}, {"ic", 1.5}})); CHECK((s.parts[3].comp.params == std::map<std::string, double>{{"closed", 1}}));
        CHECK((s.parts[4].comp.params == std::map<std::string, double>{{"is", 2e-15}, {"beta", 150}, {"betaR", 2}})); EQ(s.parts[5].comp.id, "GND1"); CHECK(s.parts[6].type == Part::Type::Probe);
        CHECK(saveSchematic(s).rfind("Melange 2\n", 0) == 0); CHECK(same(loadSchematic(saveSchematic(s)), s));
    }
    THROWS(loadSchematic("Other 1" + body)); THROWS(loadSchematic("Melange 3" + body));
    THROWS(loadSchematic("Melange 1\ntitle x\ndt 1e-06\ndiv 0.001\npart R1 R 0 0 0 4700 0 0\nend\n"));                 // a short old part line
    std::string now = saveSchematic(examples()[0].schematic); const size_t r = now.find(" R "); CHECK(r != std::string::npos);
    if (r != std::string::npos) THROWS(loadSchematic(now.replace(r, 3, " Nope ")));                                       // an unknown type
    now = saveSchematic(examples()[0].schematic); const size_t v = now.find(" value"); CHECK(v != std::string::npos);
    if (v != std::string::npos) THROWS(loadSchematic(now.replace(v, 6, " bogus")));                                       // a parameter its type does not have
}
TEST(sch_odd_input) {
    Schematic s; s.parts = {part("my part 1", "R", 0, 0), gnd(-2, 0), mark("P 1", Part::Type::Probe, 2, 0)}; s.parts[1].rot = 2; s.parts[2].rot = 3; CHECK(same(loadSchematic(saveSchematic(s)), s));
    s.parts[0].comp.nodes = {"old", "junk"}; auto n = buildNetlist(s); CHECK(n.circuit.components[0].nodes.size() == 2); CHECK(n.circuit.components[0].nodes == n.pinNodes["my part 1"]);
    for (const char* bad : {"0", "-1"}) { std::string t = saveSchematic(Schematic{}); const size_t a = t.find("\ndt "); CHECK(a != std::string::npos); if (a == std::string::npos) return; const size_t b = t.find('\n', a + 1); THROWS(loadSchematic(t.substr(0, a) + "\ndt " + bad + t.substr(b))); }
}
