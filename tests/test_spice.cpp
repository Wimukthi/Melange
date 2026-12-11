// Acceptance tests of the SPICE netlist reader (src/core/spice.h).  Read-only.
#include <cmath>
#include "../src/core/spice.h"
#include "check.h"
using namespace ohm;
static const Component* part(const SpiceDeck& d, const char* id) { for (auto& c : d.circuit.components) if (c.id == id) return &c; CHECK_MSG(false, std::string("no part ") + id); return nullptr; }
static bool fails(const std::string& deck, const char* what) {
    try { (void) readSpice(deck); } catch (const CircuitError& e) { const std::string m = e.what(); CHECK_MSG(m.rfind("line ", 0) == 0, std::string(what) + ": the message must start with the line number: " + m); return true; }
    CHECK_MSG(false, std::string(what) + " must be refused"); return false;
}

TEST(spice_elements) {
    const SpiceDeck d = readSpice("My Test Circuit\n* a comment\nR1 IN Out 4.7K ; trailing comment\nc1 out 0 10uF ic=2.5\nL1 out x 1M IC=0.1\n\nVcc vcc 0 DC 12\nV2 in 0 SIN(0.5 2 1KHZ 0 0 90) AC 1\nI1 0 x 3MA\n"
                                 "D1 x 0 dmod\nQ1 vcc in out qn\nQ2 0 in out QP\nM1 vcc in out out nm W=20u L=10U\n+ \n.model dmod D(IS=2e-15 N=1.5)\n.MODEL qn NPN(IS=1e-15 BF=200\n+ BR=2)\n.model qp pnp(bf=50)\n.model nm NMOS(LEVEL=1 VTO=1.2 KP=50u)\n.end\nR9 a b 1\n");
    EQ(d.title, "My Test Circuit"); CHECK(d.circuit.components.size() == 10); CHECK(d.warnings.empty());
    const Component* r = part(d, "r1"); EQ(r->type, "R"); CHECK((r->nodes == std::vector<std::string>{"in", "out"})); NEAR(r->get("value"), 4700, 1e-9);
    NEAR(part(d, "c1")->get("value"), 1e-5, 1e-18); NEAR(part(d, "c1")->get("ic"), 2.5, 0); NEAR(part(d, "l1")->get("value"), 1e-3, 1e-15); NEAR(part(d, "l1")->get("ic"), 0.1, 1e-15);   // M is milli
    const Wave dc = part(d, "vcc")->wave(); CHECK(dc.type == Wave::Type::DC); NEAR(dc.offset, 12, 0);
    const Wave s = part(d, "v2")->wave(); CHECK(s.type == Wave::Type::Sine); NEAR(s.offset, 0.5, 0); NEAR(s.amplitude, 2, 0); NEAR(s.freq, 1000, 1e-9); NEAR(s.phaseDeg, 90, 0);
    EQ(part(d, "i1")->type, "I"); NEAR(part(d, "i1")->wave().offset, 3e-3, 1e-15); CHECK((part(d, "i1")->nodes == std::vector<std::string>{"0", "x"}));
    NEAR(part(d, "d1")->get("is"), 2e-15, 1e-25); NEAR(part(d, "d1")->get("n"), 1.5, 0);
    EQ(part(d, "q1")->type, "NPN"); NEAR(part(d, "q1")->get("beta"), 200, 0); NEAR(part(d, "q1")->get("betaR"), 2, 0); NEAR(part(d, "q1")->get("is"), 1e-15, 1e-25);
    EQ(part(d, "q2")->type, "PNP"); NEAR(part(d, "q2")->get("beta"), 50, 0); NEAR(part(d, "q2")->get("is"), 1e-14, 1e-24);   // not given: the type's default
    const Component* m = part(d, "m1"); EQ(m->type, "NMOS"); CHECK((m->nodes == std::vector<std::string>{"vcc", "in", "out"})); NEAR(m->get("vth"), 1.2, 1e-12); NEAR(m->get("kp"), 50e-6, 1e-15); NEAR(m->get("w"), 20e-6, 1e-18); NEAR(m->get("l"), 10e-6, 1e-18);
    for (auto& c : d.circuit.components) EQ(checkComponent(c), "");
}
TEST(spice_diode_model) {
    const SpiceDeck d = readSpice("t\nD1 a 0 dz\nR1 a 0 1k\n.model dz D(IS=2e-14 N=1.5 RS=3 CJ0=4p VJ=0.6 M=0.4 FC=0.4 TT=5n BV=6.2 IBV=2m)\n.op\n.end\n");
    const Component* c = part(d, "d1"); if (c == nullptr) return;
    const char* keys[] = { "is", "n", "rs", "cjo", "vj", "m", "fc", "tt", "bv", "ibv" }; const double want[] = { 2e-14, 1.5, 3, 4e-12, 0.6, 0.4, 0.4, 5e-9, 6.2, 2e-3 };
    for (int k = 0; k < 10; ++k) NEAR(c->get(keys[k]), want[k], 1e-12 * want[k]);
}
TEST(spice_numbers) {
    struct { const char* t; double v; } ok[] = {{"1", 1}, {"1e3", 1e3}, {"2.2n", 2.2e-9}, {"1MEG", 1e6}, {"1meg", 1e6}, {"1M", 1e-3}, {"1m", 1e-3}, {"3mil", 3 * 25.4e-6}, {"5g", 5e9}, {"2T", 2e12}, {"7f", 7e-15}, {"4p7", 4e-12}, {"1kOhm", 1e3}, {"-2.5", -2.5}, {".5u", 0.5e-6}};
    for (auto& o : ok) { const SpiceDeck d = readSpice(std::string("t\nR1 a 0 1\nV1 a 0 ") + o.t + "\n"); NEAR(part(d, "v1")->wave().offset, o.v, std::abs(o.v) * 1e-12); }   // "4p7": letters after the suffix are ignored
}
TEST(spice_analyses) {
    const SpiceDeck d = readSpice("t\nV1 a 0 DC 0 AC 1\nR1 a b 1k\nC1 b 0 1u\n.op\n.dc V1 -1 1 0.5\n.ac dec 10 10 100k\n.ac lin 5 1k 2k\n.tran 1u 2m uic\n.tran 10u 1m 0 1u\n.options reltol=1e-4\n.control\nrun\nplot v(b)\n.endc\n.end\n");
    CHECK(d.analyses.size() == 6); CHECK(d.warnings.size() == 1); if (d.analyses.size() != 6) return;
    CHECK(d.analyses[0].type == Analysis::Type::OP);
    const Analysis& dc = d.analyses[1]; CHECK(dc.type == Analysis::Type::DC); EQ(dc.part, "v1"); EQ(dc.param, "offset"); CHECK(dc.sweep.scale == Sweep::Scale::Linear && dc.sweep.points == 5); NEAR(dc.sweep.start, -1, 0); NEAR(dc.sweep.stop, 1, 0);
    const Analysis& ac = d.analyses[2]; CHECK(ac.type == Analysis::Type::AC && ac.sweep.scale == Sweep::Scale::Decade && ac.sweep.points == 10); EQ(ac.source, "v1"); NEAR(ac.sweep.start, 10, 0); NEAR(ac.sweep.stop, 1e5, 1e-9);
    CHECK(d.analyses[3].sweep.scale == Sweep::Scale::Linear && d.analyses[3].sweep.points == 5); EQ(d.analyses[3].source, "v1");
    const Analysis& tr = d.analyses[4]; CHECK(tr.type == Analysis::Type::Tran && tr.uic); NEAR(tr.tstep, 1e-6, 1e-18); NEAR(tr.tstop, 2e-3, 1e-15); CHECK(!d.analyses[5].uic); NEAR(tr.tmax, 0, 0); NEAR(d.analyses[5].tmax, 1e-6, 1e-18);   // tmax: the fourth number
    const Dataset op = run(d.circuit, d.analyses[0]); NEAR(op.find("V(b)")->re[0], 0, 1e-9); const Dataset sw = run(d.circuit, dc); NEAR(sw.find("V(b)")->re[0], -1, 1e-9);
    const Dataset f = run(d.circuit, ac); NEAR(magnitudeDb(*f.find("V(b)"), 0), -0.0171, 0.001);
}
TEST(spice_refuses) {
    fails("t\nX1 a b sub\n", "a subcircuit instance"); fails("t\n.subckt foo a b\n.ends\n", ".subckt"); fails("t\n.include models.lib\n", ".include");
    fails("t\nD1 a 0 nomodel\n", "a missing model"); fails("t\nD1 a 0 dm\n.model dm D(IS=1e-14 ISR=1e-16)\n", "a model parameter not supported yet"); { const SpiceDeck sub = readSpice("t\nV1 c 0 1\nQ1 c b 0 s qn\nR1 c b 1k\n.model qn NPN\n"); CHECK(part(sub, "q1")->nodes.size() == 3); }   // the substrate node is dropped
    { const SpiceDeck b = readSpice("t\nM1 d g s 0 pm W=5u L=1u AD=10p\n.model pm PMOS(VTO=-1 TOX=20n)\nV1 s 0 1\n");   // own bulk: the four-pin type
      const Component* m4 = part(b, "m1"); if (m4) { EQ(m4->type, "PMOS4"); CHECK(m4->nodes.size() == 4); NEAR(m4->get("vth"), -1, 0); NEAR(m4->get("ad"), 10e-12, 1e-24);
      NEAR(m4->get("kp"), 600e-4 * 3.9 * 8.854214871e-12 / 20e-9, 1e-12); } }   // KP from U0 (600) and TOX
fails("t\nM1 d g s s nm\n.model nm NMOS(LEVEL=3)\n", "MOS level 3"); fails("t\nV1 a 0 SIN(0 1 1k -1m)\n", "a sine with a negative delay");
    fails("t\nV1 a 0 DC 1 SIN(0 1 1k)\n", "DC unlike the sine's offset"); fails("t\nV1 a 0 PULSE(0 1 0 1n 1n 3u 2u)\n", "a PULSE longer than its period"); fails("t\nV1 a 0 1 AC 1\nV2 b 0 1 AC 1\n.ac dec 1 1 10\n", "two AC sources");
    fails("t\n.ac dec 1 1 10\nV1 a 0 1\n", ".ac without an AC source"); fails("t\n.tran 1u 1m 0.5m\n", "tstart"); fails("t\nR1 a\n", "too few nodes"); fails("t\nR1 a 0 abc\n", "not a number"); fails("t\n.dc V9 0 1 0.1\nR1 a 0 1\n", ".dc of an unknown source");
    fails("", "an empty file"); fails("t\nR1 a 0 1\nR1 b 0 1\n", "duplicate names");
    for (std::string s = "t\nV1 a 0 SIN(0 1 1k) AC 1\nR1 a b 1k\nC1 b 0 1u ic=1\n.model dm D(IS=1e-14)\n.tran 1u 1m\n.end\n"; !s.empty(); s.pop_back()) { try { (void) readSpice(s); } catch (const CircuitError&) {} }   // anything else is a crash
}

TEST(spice_power_mosfets) {   // VDMOS models: three nodes or four, N or P, LTspice's spellings and notes
    const std::string models = ".model a VDMOS(Rg=6 Vto=3.5 Kp=35 Cgdmax=2.7n Vtotc=-6m Bex=-2 Vds=100 Ron=70m Qg=70n mfg=International_Rectifier)\n"
                               ".model b vdmos pchan VTO=-3.2 KP=14\n.model c VDMOSP(VTO=-2)\n";
    const SpiceDeck d = readSpice("t\nV1 d 0 10\nM1 d g 0 a m=2\nM2 d g s s b\nM3 d g s c\nX1 d g pair\nR1 g 0 1k\nR2 s 0 1\n.subckt pair x y\nM9 x y 0 a\n.ends\n" + models + ".op\n.end\n");
    const Component* m1 = part(d, "m1");
    EQ(m1->type, "NVDMOS"); CHECK(m1->nodes.size() == 3); NEAR(m1->get("vth"), 3.5, 0); NEAR(m1->get("parallel"), 2, 0); NEAR(m1->get("tcvth"), -6e-3, 0); NEAR(m1->get("mu"), -2, 0); NEAR(m1->get("cgdmax"), 2.7e-9, 0);
    EQ(part(d, "m2")->type, "PVDMOS"); EQ(part(d, "m3")->type, "PVDMOS"); NEAR(part(d, "m3")->get("vth"), -2, 0);
    const std::string text = writeSpice(d.circuit, d.analyses, "t");   // and back
    const SpiceDeck e = readSpice(text);
    EQ(part(e, "m1")->type, "NVDMOS"); EQ(part(e, "m2")->type, "PVDMOS");
    for (const char* id : { "m1", "m2", "m3" })
        for (const ParamDef& q : findType("NVDMOS")->params) CHECK_MSG(std::fabs(part(e, id)->get(q.name) - part(d, id)->get(q.name)) <= 1e-9 * std::fabs(part(d, id)->get(q.name)), std::string(id) + " " + q.name);
    CHECK(fails("t\nM1 d g 0 b a\nR1 d 0 1\n.model a VDMOS(VTO=3)\n.end\n", "a body of its own"));
    CHECK(fails("t\nM1 d g 0 a\nR1 d 0 1\n.model a VDMOS(nosuch=3)\n.end\n", "an unknown key"));
}
