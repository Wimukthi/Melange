// tests/test_library.cpp - part libraries (library.h): the built-in one, models bound to parts, op-amp macromodels,
// and a person's .lib file with things it cannot read.
#include <cmath>
#include "check.h"
#include "../src/core/analysis.h"
#include "../src/core/library.h"

using namespace ohm;

namespace {

Component part(const char* id, const char* type, std::vector<std::string> nodes) {
    Component c;
    c.id = id;
    c.type = type;
    c.nodes = std::move(nodes);
    return c;
}

Component volts(const char* id, const char* a, const char* b, double v) {
    Component c = part(id, "V", { a, b });
    c.set("offset", v);
    return c;
}

/// An inverting amplifier, gain -rf/1k, with the library's op-amp `name` on +-15 V (or 0..+30 V for `single`).
Circuit inverting(const std::string& name, double vin, double rf) {
    Circuit c;
    c.subckts = { *standardLibrary().subckt(name) };
    Component r1 = part("R1", "R", { "in", "n" }), r2 = part("R2", "R", { "n", "out" }), rl = part("RL", "R", { "out", "0" });
    r1.set("value", 1e3);
    r2.set("value", rf);
    rl.set("value", 10e3);
    Component u = part("U1", "X", { "0", "n", "vp", "vn", "out" });
    u.subckt = name;
    c.components = { volts("VP", "vp", "0", 15), volts("VN", "vn", "0", -15), volts("VI", "in", "0", vin), r1, r2, rl, u };
    return c;
}

}  // namespace

TEST(library_builtin) {   // everything reads, and every model runs in a part of its type
    const Library& lib = standardLibrary();
    CHECK_MSG(lib.warnings.empty(), lib.warnings.empty() ? "" : lib.warnings[0]);
    for (const char* name : { "1N4148", "1N4007", "1N5819", "BZX55C5V1", "2N3904", "2N3906", "BC547B", "BC557B", "2N7000", "BS250", "J310", "2N5457" })
        CHECK_MSG(lib.model(name) != nullptr, name);
    for (const char* name : { "TL072", "NE5532", "LM358" }) CHECK_MSG(lib.subckt(name) != nullptr && lib.subckt(name)->pins.size() == 5, name);
    CHECK(lib.model("1n4148") == lib.model("1N4148") && lib.model("nosuch") == nullptr);
    CHECK(lib.model("2N3906")->type == "PNP" && lib.model("BS250")->type == "PVDMOS" && lib.model("J310")->type == "NJFET");
    EQ(subcktTitle(*lib.subckt("tl072")), "TL072");
    for (const LibraryModel& m : lib.models) {   // a diode or the transistor's junction, biased through 1k
        Circuit c;
        Component d = part("Q1", m.type.c_str(), m.type == "D" ? std::vector<std::string>{ "a", "0" } : std::vector<std::string>{ "a", "a", "0" });
        applyModel(d, m);
        EQ(d.model, m.name);
        const bool p = m.type == "PNP" || m.type == "PVDMOS";
        Component r = part("R1", "R", { "s", "a" });
        c.components = { volts("V1", "s", "0", p ? -5 : 5), r, d };
        if (m.type == "NJFET") c.components[0].set("offset", -5);
        const Solution s = solveDC(c);
        CHECK_MSG(std::isfinite(s.voltages.at("a")) && std::fabs(s.voltages.at("a")) < 5, m.name);
    }
    Circuit z;   // the zener: 5.1 V across it from 12 V through 1k
    Component d = part("D1", "D", { "0", "k" });
    applyModel(d, *lib.model("BZX55C5V1"));
    z.components = { volts("V1", "s", "0", 12), part("R1", "R", { "s", "k" }), d };
    NEAR(solveDC(z).voltages.at("k"), 5.1, 0.15);
}

TEST(library_opamps) {   // gain, output swing, and the slew rate of the datasheet
    for (const char* name : { "TL072", "NE5532", "LM358" }) {
        NEAR(solveDC(inverting(name, 0.1, 10e3)).voltages.at("out"), -1.0, 2e-3);
        const double sat = solveDC(inverting(name, 2, 10e3)).voltages.at("out");
        CHECK_MSG(sat < -12.9 && sat > (std::string(name) == "LM358" ? -15.0 : -14.6), name);   // the rail less its drop
    }
    Circuit c = inverting("TL072", 0, 1e3);   // a 4 V step into a unity-gain inverter: 13 V/us on the way to -4 V
    c.components[2].setWave({ Wave::Type::Square, 2, 2, 50e3, 0, 0.5 });
    Analysis a;
    a.type = Analysis::Type::Tran;
    a.tstop = 2e-6;
    a.tstep = 10e-9;
    a.uic = true;
    const Dataset d = run(c, a);
    const Signal* out = d.find("V(out)");
    CHECK(out != nullptr);
    if (out) {
        double steepest = 0;
        for (size_t k = 1; k < out->re.size(); ++k)
            steepest = std::max(steepest, std::fabs(out->re[k] - out->re[k - 1]) / (d.x[k] - d.x[k - 1]));
        NEAR(steepest / 13e6, 1, 0.1);
    }
}

TEST(library_from_a_file) {   // models a part cannot take and definitions that do not run are warnings; the rest stays
    const Library lib = readLibrary("* my parts\n.model mydiode d(is=1n n=2)\n.model sw1 sw(ron=1)\n.model odd d(is=1n weird=3)\n"
                                    ".model qx npn(bf=50)\n.subckt good a b\nR1 a b 1k\nQ1 a b 0 qx\n.ends\n"
                                    ".subckt bad a b\nZ1 a b 1k\n.ends\n.subckt open a b\nR1 a b 1k\n");
    CHECK(lib.model("mydiode") != nullptr && lib.model("mydiode")->params.at("n") == 2 && lib.model("qx") != nullptr);
    CHECK(lib.model("sw1") == nullptr && lib.model("odd") != nullptr);   // odd: read without "weird"
    CHECK(lib.subckt("good") != nullptr && lib.subckt("bad") == nullptr && lib.subckt("open") == nullptr);
    CHECK(lib.subckt("good")->text.find(".model qx") != std::string::npos);   // the model it uses comes along
    CHECK(lib.warnings.size() == 4);
    Library both = standardLibrary();
    both.add(lib);
    CHECK(both.model("mydiode") != nullptr && both.model("1N4148") != nullptr && both.subckt("good") != nullptr);
}
