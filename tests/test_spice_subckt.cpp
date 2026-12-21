// tests/test_spice_subckt.cpp - the SPICE reader's subcircuits, parameters, files and POLY sources (sim_spice_subckt.cpp).
#include <cstdio>
#include <filesystem>
#include <fstream>
#include "check.h"
#include "../src/core/sim_spice.h"

using namespace ohm;

namespace {

const Component* part(const SpiceDeck& d, const std::string& id) {
    for (const Component& c : d.circuit.components)
        if (c.id == id) return &c;
    return nullptr;
}

}  // namespace

TEST(spice_poly_order) {   // SPICE's coefficient order: p0, the linear terms, then x1^2 x1x2 ... x2^2 ..., degree by degree
    CHECK(spicePoly({ "a" }, { 3 }) == "3*a");
    CHECK(spicePoly({ "a", "b" }, { 0, 1, 2, 3, 4, 5 }) == "0+(1)*a+(2)*b+(3)*a*a+(4)*a*b+(5)*b*b");
    CHECK(spicePoly({ "a", "b", "c" }, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 }) == "0+(1)*a+(2)*b+(3)*c+(4)*a*a+(5)*a*b+(6)*a*c+(7)*b*b+(8)*b*c+(9)*c*c");
    CHECK(spicePoly({ "a" }, { 1, 2, 3, 4 }) == "1+(2)*a+(3)*a*a+(4)*a*a*a");
}

TEST(spice_subckt_names_and_params) {   // renamed as ngspice does; parameters: instance, then defaults, then global
    const std::string deck = "t\n.param big=10k\n"
                             ".subckt inner a b params: r=1k\nR1 a mid {r*2}\nD1 mid b dm\n.model dm D(IS=1e-14)\n.ends\n"
                             ".subckt outer p q params: rr=5\nX1 p n inner r={rr}\nR2 n q {big}\n.ends\n"
                             "V1 in 0 1\nX9 in 0 outer rr=7\nRL in 0 1k\n.op\n.end\n";
    const SpiceDeck d = readSpice(deck);
    const Component* r1 = part(d, "r.x9.x1.r1");
    CHECK(r1 != nullptr);
    if (r1) {
        NEAR(r1->get("value"), 14, 0);
        CHECK(r1->nodes == std::vector<std::string>({ "in", "x9.x1.mid" }));
    }
    const Component* r2 = part(d, "r.x9.r2");
    CHECK(r2 != nullptr && r2->get("value") == 10e3 && r2->nodes == std::vector<std::string>({ "x9.n", "0" }));
    CHECK(part(d, "d.x9.x1.d1") != nullptr);
}

TEST(spice_value_and_poly_make_b_sources) {
    const SpiceDeck d = readSpice("t\nV1 a 0 1\nR1 a 0 1k\nE1 b 0 POLY(2) (a,0) (b,0) 1 2 3\nR2 b 0 1k\n"
                                  "G1 0 c value={v(a)*2}\nR3 c 0 1k\nH1 e 0 poly(1) v1 0 5\nR4 e 0 1k\n.op\n.end\n");
    const Component* e1 = part(d, "e1");
    CHECK(e1 != nullptr && e1->type == "B" && e1->get("output") == 0 && e1->expr == "1+(2)*v(a,0)+(3)*v(b,0)");
    const Component* g1 = part(d, "g1");
    CHECK(g1 != nullptr && g1->type == "B" && g1->get("output") == 1 && g1->expr == "v(a)*2");
    const Component* h1 = part(d, "h1");
    CHECK(h1 != nullptr && h1->type == "B" && h1->expr == "0+(5)*i(v1)");
}

TEST(spice_include_and_lib_files) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "melange_spice_inc";
    std::filesystem::create_directories(dir);
    std::ofstream(dir / "parts.inc") << "* parts\n.subckt div a b\nR1 a b 1k\nR2 b 0 1k\n.ends\n";
    std::ofstream(dir / "models.lib") << ".lib fast\n.model dx D(IS=1e-12)\n.endl\n.lib slow\n.model dx D(IS=1e-15)\n.endl\n";
    const std::string text = "t\n.include parts.inc\n.lib models.lib slow\nV1 a 0 1\nX1 a b div\nD1 b 0 dx\n.op\n.end\n";
    const SpiceDeck d = readSpice(text, dir.string());
    CHECK(part(d, "r.x1.r2") != nullptr);
    const Component* d1 = part(d, "d1");
    CHECK(d1 != nullptr && std::abs(d1->get("is") - 1e-15) < 1e-27);
    THROWS(readSpice("t\n.include nothere.inc\n.end\n", dir.string()));
    THROWS(readSpice("t\n.lib models.lib medium\n.end\n", dir.string()));
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

TEST(spice_subckt_errors) {
    const std::string sub = ".subckt s a b\nR1 a b 1k\n.ends\n";
    THROWS(readSpice("t\n.subckt s a b\nR1 a b 1k\nV1 a 0 1\n.end\n"));             // no .ends
    THROWS(readSpice("t\n.ends\n.end\n"));                                            // .ends alone
    THROWS(readSpice("t\n" + sub + "V1 a 0 1\nX1 a 0 nosuch\n.op\n.end\n"));          // no such subcircuit
    THROWS(readSpice("t\n" + sub + "V1 a 0 1\nX1 a 0 0 s\n.op\n.end\n"));             // pin count
    THROWS(readSpice("t\n" + sub + sub + ".end\n"));                                  // defined twice
    THROWS(readSpice("t\n.subckt loop a\nX1 a loop\n.ends\nV1 a 0 1\nX1 a loop\n.op\n.end\n"));   // calls itself
    THROWS(readSpice("t\nV1 a 0 1\nR1 a 0 {nosuch*2}\n.op\n.end\n"));                // unknown parameter
    THROWS(readSpice("t\nV1 a 0 1\nR1 a 0 {1+\n.op\n.end\n"));                        // brace not closed
    THROWS(readSpice("t\n.param x\n.end\n"));                                         // not name=value
    THROWS(readSpice("t\n.subckt s a b\n.tran 1u 1m\n.ends\nV1 a 0 1\nX1 a 0 s\n.op\n.end\n"));   // analysis inside
}
TEST(spice_func) {   // functions of .func lines, global and of a subcircuit, one in another, before they are written
    const SpiceDeck d = readSpice("t\nV1 a 0 4\nB1 b 0 V=twice(V(a))+lim(v(a), 3)\nR1 b 0 1k\nX1 a c half\nR2 c 0 1k\n.func twice(x) {2*x}\n.FUNC Lim(p,q)=min(p,q)\n"
                             ".subckt half i o\nB1 o 0 V={twice(v(i))/part(1)}\n.func part(n) '4*n'\n.ends\n.op\n.end\n");
    const auto v = solveDC(d.circuit).voltages;
    CHECK(std::fabs(v.at("b") - 11) < 1e-6 && std::fabs(v.at("c") - 2) < 1e-6);
    for (const char* bad : { ".func f(x {x}", ".func (x) {x}", ".func f(x)" }) {
        bool threw = false;
        try { (void) readSpice(std::string("t\nR1 a 0 1\nV1 a 0 1\n") + bad + "\n.op\n.end\n"); } catch (const CircuitError&) { threw = true; }
        CHECK_MSG(threw, bad);
    }
}
