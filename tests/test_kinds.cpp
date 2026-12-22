// tests/test_kinds.cpp - the kinds of components of the folder kinds: each file reads, its typical values and those of
// real parts make a model that does in simulation what was entered, and the text gives the values back.
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include "../src/core/kind.h"
#include "check.h"
using namespace ohm;
namespace {
using Given = std::map<std::string, GivenValue>;
Given given(std::initializer_list<std::pair<const char*, const char*>> v) { Given g; for (const auto& [k, t] : v) g[k] = { t, "" }; return g; }
void checkPart(const std::string& kind, const std::string& name, const Given& g) {
    const ComponentKind* k = findKind(kind);
    CHECK_MSG(k != nullptr, "no kind " + kind); if (k == nullptr) return;
    ComponentDraft d; d.kind = kind; d.name = name; d.given = g;
    for (const auto& [key, v] : g) { double x = 0; CHECK_MSG(k->value(key) != nullptr, key); std::string s; if (k->value(key)) EQ(k->value(key)->text.empty() ? readKindValue(*k->value(key), v.text, x) : readKindWords(*k->value(key), v.text, s), ""); }
    d.text = kindText(*k, d);
    readComponent(d);
    CHECK_MSG(d.ready() && d.warnings.empty(), kind + " " + name + ": " + d.error + (d.warnings.empty() ? "" : d.warnings[0]) + "\n" + d.text);
    if (!d.ready()) return;
    const std::string file = writeComponent(d);   // as it is saved
    for (const KindCheck& c : k->checks) {
        const KindResult r = runKindCheck(*k, c, file, name, g);
        CHECK_MSG(r.ok, kind + " " + name + " " + c.key + ": " + kindNumber(r.value) + ", datasheet " + kindNumber(r.wanted) + " " + r.error + r.detail);
    }
    Given back; std::string which;
    CHECK(readKindText(file, which, back) && which == kind && back.size() == g.size());
    for (const auto& [key, v] : g) CHECK_MSG(back[key].text == v.text && back[key].page == v.page, key + ": " + back[key].text);
}
}  // namespace

TEST(kinds_read) {
    CHECK_MSG(componentKinds().size() >= 11, std::to_string(componentKinds().size()));
    for (const ComponentKind& k : componentKinds()) {
        CHECK_MSG(!k.about.empty() && !k.note.empty() && !k.missing.empty(), k.name);
        for (const KindValue& q : k.values) CHECK_MSG(!q.look.empty(), k.name + " " + q.key);
        for (const KindCheck& c : k.checks) CHECK_MSG(!c.how.empty() && (!c.deck.empty() || c.take == "table" || c.take == "delay" || c.take == "drop"), k.name + " " + c.key);
        EQ(kindWrong(k, {}), "");
        checkPart(k.name, "TYPICAL1", {});
        for (const KindExample& x : k.examples) { Given g; for (const auto& [key, t] : x.values) g[key].text = t; EQ(kindWrong(k, g), ""); checkPart(k.name, "EXAMPLE1", g); }
    }
}
TEST(kinds_opamps) {
    checkPart("Op-amp", "OPA1656", given({ { "gbw", "53" }, { "sr", "24" }, { "aol", "150" }, { "vos", "0.5" }, { "ib", "0.02" }, { "en", "4.3" }, { "vdh", "0.5" }, { "vdl", "0.5" }, { "iout", "100" }, { "iq", "3.9" }, { "vs", "36" } }));
    checkPart("Op-amp", "LM358", given({ { "gbw", "0.7" }, { "sr", "0.3" }, { "aol", "100" }, { "vos", "3" }, { "ib", "-20" }, { "en", "40" }, { "vdh", "1.5" }, { "vdl", "0.02" }, { "iout", "40" }, { "iq", "0.35" }, { "vs", "5" } }));
    checkPart("Op-amp", "THS3091", given({ { "gbw", "210" }, { "sr", "7300" }, { "aol", "60" }, { "iout", "250" }, { "iq", "9.5" } }));
    checkPart("Op-amp", "TLV8541", given({ { "gbw", "0.008" }, { "sr", "0.0035" }, { "aol", "120" }, { "en", "264" }, { "vdh", "0.01" }, { "vdl", "0.01" }, { "iout", "4" }, { "iq", "0.0005" }, { "vs", "3.3" } }));
}
TEST(kinds_comparators_and_regulators) {
    checkPart("Comparator", "TLV3501", given({ { "out", "Push-pull" }, { "tpd", "4.5" }, { "vos", "1" }, { "iq", "3.2" }, { "vol", "0.03" }, { "isink", "1" } }));
    checkPart("Comparator", "LM393", given({ { "ib", "-25" }, { "vs", "5" }, { "vol", "0.13" }, { "isink", "4" } }));
    checkPart("Voltage regulator", "LM7912", given({ { "pol", "Negative" }, { "vout", "12" }, { "vdo", "1.1" }, { "ilim", "2.1" }, { "iq", "2" } }));
    checkPart("Voltage regulator", "MCP1700-33", given({ { "vout", "3.3" }, { "imax", "0.25" }, { "vdo", "0.178" }, { "ilim", "0.408" }, { "iq", "0.0016" }, { "load", "30" }, { "line", "2" } }));
    checkPart("Adjustable regulator", "LM338", given({ { "vref", "1.24" }, { "iadj", "45" }, { "imax", "5" }, { "vdo", "2.5" }, { "ilim", "8" } }));
}
TEST(kinds_diodes) {
    checkPart("Diode", "1N4148", given({ { "vfb", "0.72" }, { "ifb", "10" }, { "vfa", "0.6" }, { "ifa", "1" }, { "vr", "100" }, { "cj", "4" }, { "trr", "4" } }));
    checkPart("Diode", "1N5819", given({ { "vfb", "0.34" }, { "ifb", "1000" }, { "vfa", "0.27" }, { "ifa", "100" }, { "vr", "40" }, { "cj", "250" }, { "trr", "0" } }));
    checkPart("Diode", "1N4007", given({ { "vfb", "0.93" }, { "ifb", "1000" }, { "vfa", "0.78" }, { "ifa", "100" }, { "vr", "1000" }, { "cj", "25" }, { "trr", "2000" } }));
    checkPart("Zener diode", "BZX79C12", given({ { "vz", "12" }, { "zz", "10" }, { "cj", "85" } }));
    checkPart("Zener diode", "1N4733", given({ { "vz", "5.1" }, { "izt", "49" }, { "zz", "7" } }));
    checkPart("LED", "BLUE5MM", given({ { "vf", "3.2" }, { "if", "20" } }));
}
TEST(kinds_transistors) {
    checkPart("Transistor", "2N3904", given({ { "hfe", "200" }, { "ic", "10" }, { "vbe", "0.7" }, { "vsat", "0.2" }, { "icsat", "50" }, { "ft", "300" }, { "cob", "3" } }));
    checkPart("Transistor", "BC557B", given({ { "type", "PNP" }, { "hfe", "290" }, { "ic", "2" }, { "vbe", "0.65" }, { "vsat", "0.25" }, { "icsat", "100" }, { "ft", "150" }, { "cob", "4.5" } }));
    checkPart("Transistor", "TIP41C", given({ { "hfe", "60" }, { "ic", "500" }, { "vbe", "0.7" }, { "vsat", "0.8" }, { "icsat", "4000" }, { "ihalf", "4000" }, { "ft", "6" }, { "icft", "500" }, { "cob", "80" } }));
    checkPart("MOSFET", "2N7002", given({ { "vth", "2.1" }, { "rds", "1200" }, { "id", "0.5" }, { "vds", "60" }, { "vsd", "0.9" }, { "ciss", "50" }, { "coss", "11" }, { "crss", "4" } }));
    checkPart("MOSFET", "IRF9540N", given({ { "chan", "P-channel" }, { "vth", "3" }, { "rds", "117" }, { "id", "11" }, { "vsd", "1.2" }, { "ciss", "1300" }, { "coss", "400" }, { "crss", "240" } }));
    checkPart("Optocoupler", "PC817C", given({ { "ctr", "300" }, { "if", "5" }, { "vsat", "0.1" }, { "tr", "4" } }));
}
TEST(kinds_logic_chip) {
    const ComponentKind* k = findKind("Logic chip"); if (k == nullptr) { CHECK(false); return; }
    // a 74HC138 from its function table, TTL levels, a slow old one, a chip at 1.8 V
    checkPart("Logic chip", "MY138", given({ { "in", "A B C G1 G2A G2B" }, { "out", "Y0 Y1 Y2 Y3 Y4 Y5 Y6 Y7" }, { "code", "n = A + 2*B + 4*C\ne = G1 && !G2A && !G2B\nY0 = !(e && n == 0)\nY1 = !(e && n == 1)\nY2 = !(e && n == 2)\nY3 = !(e && n == 3)\nY4 = !(e && n == 4)\nY5 = !(e && n == 5)\nY6 = !(e && n == 6)\nY7 = !(e && n == 7)" },
        { "table", "X X X 0 X X = 1 1 1 1 1 1 1 1\n0 0 0 1 0 0 = 0 1 1 1 1 1 1 1\n1 0 1 1 0 0 = 1 1 1 1 1 0 1 1\n1 1 1 1 1 X = 1 1 1 1 1 1 1 1" }, { "tpd", "15" } }));
    checkPart("Logic chip", "SLOW1", given({ { "level", "TTL (1.4 V at 5 V)" }, { "tpd", "250" }, { "drop", "0.4" }, { "io", "0.5" }, { "iq", "4000" } }));
    checkPart("Logic chip", "LOW18", given({ { "level", "Schmitt trigger" }, { "tpd", "1.1" }, { "vs", "1.8" }, { "drop", "0.45" } }));
    const auto table = [&](const Given& g) { ComponentDraft d; d.kind = k->name; d.name = "T1"; d.given = g; return runKindCheck(*k, *k->check("table"), kindText(*k, d), "T1", g); };
    EQ(table({}).detail, "0 0 = 1\n0 1 = 1\n1 0 = 1\n1 1 = 0");   // its own table
    const KindResult bad = table(given({ { "table", "0 0 = 1\n1 1 = 1" } })); CHECK_MSG(!bad.ok && bad.value == 1 && bad.wanted == 2 && bad.detail.find("row 2, 1 1 = 1: Y is 0") == 0, bad.detail);
    CHECK(!table(given({ { "code", "if (rise(A)) Y = B" } })).error.empty());
    const auto wrong = [&](std::initializer_list<std::pair<const char*, const char*>> v) { return kindWrong(*k, given(v)); };
    CHECK(wrong({ { "in", "A A" } }).find("two pins") != std::string::npos && wrong({ { "in", "A V" } }).find("V1") != std::string::npos && wrong({ { "out", "Z" } }).find("does not say") != std::string::npos);
    CHECK_MSG(wrong({ { "code", "Y = (A" } }).find("program") != std::string::npos, wrong({ { "code", "Y = (A" } })); CHECK_MSG(wrong({ { "table", "0 0 0 0" } }).find("signs") != std::string::npos, wrong({ { "table", "0 0 0 0" } }));
    std::string s; EQ(readKindWords(*k->value("table"), "L H | h\n\n00=1 \nx \xE2\x86\x91 : 0", s), ""); EQ(s, "0 1 = 1\n0 0 = 1\nX ^ = 0"); CHECK(!readKindWords(*k->value("table"), "0 0 = Q", s).empty());
    EQ(readKindWords(*k->value("in"), " CLK, D ;CLR ", s), ""); EQ(s, "CLK D CLR"); CHECK(!readKindWords(*k->value("in"), "/OE", s).empty());
}
TEST(kinds_values_that_contradict) {
    const ComponentKind* k = findKind("Op-amp"); if (k == nullptr) { CHECK(false); return; }
    const std::string e = kindWrong(*k, given({ { "vs", "2.5" } })); CHECK_MSG(e.find("supply") != std::string::npos && e.find("1.5 V is only a typical value") != std::string::npos, e);
    EQ(kindWrong(*k, given({ { "vs", "2.5" }, { "vdh", "0.05" }, { "vdl", "0.05" } })), "");
}
TEST(kinds_typed_values) {
    const ComponentKind* k = findKind("Op-amp"); if (k == nullptr) { CHECK(false); return; }
    const auto is = [&](const char* key, const char* t) { double v = -1e9; const std::string e = readKindValue(*k->value(key), t, v); return e.empty() ? v : std::nan(""); };
    CHECK(is("gbw", "3") == 3 && is("gbw", "3M") == 3 && is("gbw", "3 MHz") == 3 && std::fabs(is("gbw", "500k") - 0.5) < 1e-12 && std::fabs(is("gbw", "500 kHz") - 0.5) < 1e-12);
    CHECK(std::fabs(is("ib", "50p") - 0.05) < 1e-12 && std::fabs(is("ib", "1 \xC2\xB5""A") - 1000) < 1e-9 && is("aol", "106 dB") == 106 && is("sr", "13 V/us") == 13 && is("vos", "0,5") == 0.5);
    for (const char* bad : { "", "abc", "3 V", "-1", "1e9" }) CHECK_MSG(std::isnan(is("gbw", bad)), bad);
    std::string e;
    (void) readKind("[Kind]\nname=X\n[Value a]\nask=A\ntypical=1\n[Model]\n.model NAME D(IS={a})\n", e); EQ(e, "");
    (void) readKind("[Kind]\nname=X\n[Value a]\nask=A\ntypical=x\n[Model]\n.model NAME D(IS=1)\n", e); CHECK(!e.empty());
    (void) readKind("[Kind]\nname=X\nfoo=1\n", e); CHECK(e.find("line 3") == 0);
    (void) readKind("[Check b]\n", e); CHECK(!e.empty());
}
TEST(kinds_guide_example) {   // the one docs/components.md shows
    std::ifstream f(std::string(MELANGE_SOURCE) + "/docs/components.md", std::ios::binary); std::ostringstream all; all << f.rdbuf(); std::string t = all.str();
    const size_t a = t.find("```ini"); CHECK(a != std::string::npos); if (a == std::string::npos) return;
    t = t.substr(t.find('\n', a) + 1); t.resize(t.find("```"));
    std::string e; const ComponentKind k = readKind(t, e); EQ(e, ""); if (!e.empty()) return;
    const std::vector<ComponentKind> was = componentKinds(); setComponentKinds({ k });
    checkPart("Thermistor", "NTC1", {}); checkPart("Thermistor", "NTC2", given({ { "r25", "4.7" } }));
    setComponentKinds(was);
}
TEST(kinds_pages) {
    const ComponentKind* k = findKind("Diode"); if (k == nullptr) { CHECK(false); return; }
    ComponentDraft d; d.kind = "Diode"; d.name = "X1"; d.given["vr"] = { "75", "2" }; d.given["cj"] = { "5", "Fig. 3" };
    const std::string t = kindText(*k, d);
    CHECK_MSG(t.find("page 2") != std::string::npos && t.find("not given") != std::string::npos, t);
    std::map<std::string, GivenValue> back; std::string which;
    CHECK(readKindText(t, which, back) && back.size() == 2 && back["vr"].page == "2" && back["cj"].page == "Fig. 3");
    CHECK(kindWrong(*k, given({ { "vfb", "0.3" } })).find("smaller current") != std::string::npos && kindWrong(*k, given({ { "vfb", "0.3" }, { "vfa", "0.2" } })).empty());
    CHECK(!readKindText("* a maker's file\n.model A D(IS=1)\n", which, back));
}
