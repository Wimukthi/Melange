// tests/test_drawn.cpp - a component made from a drawing: it does what the drawing does, digital parts included; what
// cannot be a component is said.
#include <cmath>
#include "../src/core/component.h"
#include "../src/core/spice.h"
#include "check.h"
using namespace ohm;
namespace {
Part part(const char* type, const char* id, int x, int y, int rot = 0) { Part p; p.comp.type = type; p.comp.id = id; p.pos = { x, y }; p.rot = rot; return p; }
Part port(const char* name, int x, int y, int rot) { Part p; p.type = Part::Type::Label; p.comp.type = "port"; p.comp.expr = name; p.comp.id = std::string("L") + name; p.pos = { x, y }; p.rot = rot; return p; }
Part ground(const char* id, int x, int y) { Part p; p.type = Part::Type::Ground; p.comp.id = id; p.pos = { x, y }; return p; }
/// R1 from IN to OUT, C1 from OUT to GND, a port each.
Sheet filter() {
    Sheet s; s.name = "FILTER"; Part r = part("R", "R1", 10, 10); r.comp.set("value", 1000); Part c = part("C", "C1", 12, 12, 1); c.comp.set("value", 1e-6);
    s.parts = { r, c, port("IN+", 8, 10, 2), port("OUT", 12, 10, 0), port("GND", 12, 14, 1) };
    return s;
}
}  // namespace

TEST(drawn_filter) {
    Schematic s; s.title = "Test"; s.sheets = { filter() };
    CHECK(drawnPorts(s, "FILTER") == 3 && drawnPorts(s, "") == 0);
    std::string error; ComponentDraft d; d.text = drawnComponent(s, "FILTER", "LOW1", error); EQ(error, "");
    readComponent(d); CHECK_MSG(d.ready() && d.name == "LOW1" && d.pins.size() == 3, d.error + d.text); if (!d.ready()) return;
    CHECK(d.drawing.pins[0].label == "IN+" && d.drawing.pins[0].side == 'L' && d.drawing.pins[1].side == 'R' && d.drawing.pins[2].side == 'B');
    const SpiceDeck k = readSpice("t\n" + writeComponent(d) + "V1 a 0 AC 1\nX1 a b 0 LOW1\n.ac dec 1 159.155 159.155\n.end\n");
    const Dataset r = run(k.circuit, k.analyses[0]); const Signal* b = r.find("V(b)"); CHECK(b != nullptr); if (b) NEAR(std::hypot(b->re[0], b->im[0]), std::sqrt(0.5), 1e-4);
}
TEST(drawn_problems) {
    std::string e; Schematic s; s.sheets = { filter() };
    s.sheets[0].parts.push_back(ground("GND1", 12, 14)); CHECK(drawnComponent(s, "FILTER", "A", e).empty() && e.find("ground symbol") != std::string::npos);
    s.sheets = { filter() }; s.sheets[0].parts.push_back(port("OUT2", 12, 10, 0)); CHECK_MSG(drawnComponent(s, "FILTER", "A", e).empty() && e.find("same wire") != std::string::npos, e);
    CHECK(drawnComponent(s, "", "A", e).empty() && e.find("no ports") != std::string::npos); CHECK(drawnComponent(s, "NONE", "A", e).empty() && !e.empty());
    Schematic only; only.parts = { port("A", 0, 0, 2) }; CHECK(drawnComponent(only, "", "A", e).empty() && e.find("no parts") != std::string::npos);
}
TEST(drawn_digital_parts) {   // a flip-flop that divides by two, a gate, an MCU: they stay what they are
    Schematic s; Part ff = part("DFF", "U1", 10, 10); ff.comp.set("delay", 2e-8);
    s.parts = { ff, port("CLK", 7, 11, 2), port("Q", 13, 9, 0), port("VDD", 10 + 0, 0, 3) };
    s.wires = { { { 13, 11 }, { 13, 14 } }, { { 13, 14 }, { 5, 14 } }, { { 5, 14 }, { 5, 9 } }, { { 5, 9 }, { 7, 9 } } };   // qn to d
    s.parts.pop_back();
    Part m = part("MCU", "U2", 40, 10); m.comp.expr = "n = n + 1\nout1 = mod(n, 4) > 1"; s.parts.push_back(m); s.parts.push_back(port("BLINK", 44, 7, 0));
    std::string e; ComponentDraft d; d.text = drawnComponent(s, "", "DIV2", e); EQ(e, ""); readComponent(d); CHECK_MSG(d.ready(), d.error + d.text); if (!d.ready()) return;
    std::string nets; for (const std::string& p : d.pins) nets += " " + p;
    const SpiceDeck k = readSpice("t\n" + writeComponent(d) + "V1 clk 0 PULSE(0 5 1u 10n 10n 1u 2u)\nX1" + nets + " DIV2\nR1 q 0 10k\nR2 blink 0 10k\n.tran 50n 20u\n.meas tran p TRIG v(q) VAL=2.5 RISE=1 TARG v(q) VAL=2.5 RISE=2\n.end\n");
    const Dataset r = run(k.circuit, k.analyses[0]); const std::vector<MeasureResult> v = measureAll(k.measures, r);
    CHECK_MSG(!v.empty() && std::fabs(v[0].value - 4e-6) < 1e-8, v.empty() ? "" : std::to_string(v[0].value * 1e6) + v[0].error + d.text);
    bool high = false; if (const Signal* b = r.find("V(blink)")) for (const double x : b->re) high = high || x > 4; CHECK(high);
}
TEST(drawn_examples) {   // every example drawing with a port put on one of its nets, whatever parts it has, reads and runs as a component
    int n = 0;
    for (const Example& x : examples()) {
        Schematic s = x.schematic; const Part* at = nullptr; for (const Part& p : s.parts) if (p.type == Part::Type::Probe && p.comp.model.empty()) at = &p;
        if (at == nullptr) continue;
        s.parts.push_back(port("OUTX", at->pos.x, at->pos.y, 0));
        std::string e; ComponentDraft d; d.text = drawnComponent(s, "", "EX1", e);
        if (e.find("ground symbol") != std::string::npos) continue;
        CHECK_MSG(e.empty(), x.key + ": " + e); if (!e.empty()) continue;
        readComponent(d); CHECK_MSG(d.ready(), x.key + ": " + d.error); if (!d.ready()) continue;
        try { const SpiceDeck k = readSpice("t\n" + writeComponent(d) + "X1 o EX1\nRo o 0 1g\n.op\n.end\n"); const Dataset a = run(k.circuit, k.analyses[0]); 
            const Netlist net = buildNetlist(s); Analysis op; op.type = Analysis::Type::OP; const Dataset b = run(net.circuit, op); const Signal *p = a.find("V(o)"), *q = b.find("V(" + net.pinNodes.at("LOUTX")[0] + ")");
            CHECK_MSG(p && q, x.key); if (p && q) CHECK_MSG(std::fabs(p->re[0] - q->re[0]) < 1e-3 + 2e-3 * std::fabs(q->re[0]), x.key + ": " + std::to_string(p->re[0]) + " drawn " + std::to_string(q->re[0])); ++n; }
        catch (const std::exception& err) { CHECK_MSG(false, x.key + ": " + err.what()); }
    }
    CHECK_MSG(n > 25, std::to_string(n));
}
