// tests/test_ai_hints.cpp - the drawing assistant's rules (sch_hints.h, lib/Hints.txt).  The name begins with test_ai_
// so that CMake finds it; no AI takes part.
#include <algorithm>
#include <cmath>
#include "../src/core/sch_hints.h"
#include "ai_person.h"

using namespace ohm;

namespace {

const HintBook& book() {
    static const HintBook b = [] { HintBook k; readHints(k, aitest::fileText(std::string(MELANGE_SOURCE) + "/lib/Hints.txt"), "Hints.txt"); return k; }();
    return b;
}
Schematic drawn(const std::string& lines) { return loadSchematic("Melange 2\ntitle t\ndt 1e-05\ndiv 0.002\n" + lines + "end\n"); }
std::vector<HintFound> all(const Schematic& s) { return findHints(book(), standardLibrary(), s); }
std::vector<HintFound> marks(const Schematic& s) { std::vector<HintFound> m; for (HintFound& f : all(s)) if (!f.mark.empty()) m.push_back(std::move(f)); return m; }
std::string keys(const std::vector<HintFound>& f) { std::string s; for (const HintFound& h : f) s += (s.empty() ? "" : " ") + h.rule->key; return s; }
const HintFound* with(const std::vector<HintFound>& f, const std::string& key) { for (const HintFound& h : f) if (h.rule->key == key) return &h; return nullptr; }
const std::string kBattery9 = "part V1 V 0 0 1 offset=9 wave=0\nground GND1 0 2 0\nwire 0 -2 10 -2\n";
const std::string kLed = "is=7.01e-18 n=2 rs=3 model=LED-RED";

}  // namespace

TEST(hints_file_reads_whole) {
    for (const std::string& w : book().warnings) CHECK_MSG(false, w);
    CHECK_MSG(book().rules.size() > 80, std::to_string(book().rules.size()));
}

TEST(hints_shop_values) {
    NEAR(e12Value(473), 470, 1e-9);
    NEAR(e12Value(473, 1), 560, 1e-9);
    NEAR(e12Value(473, -1), 470, 1e-9);
    NEAR(e12Value(9.5e-9), 1e-8, 1e-15);
    NEAR(e12Value(1000, 1), 1000, 1e-9);
    NEAR(e12Value(505, 0, true), 510, 1e-9);
    NEAR(e12Value(2020), 2200, 1e-9);
    NEAR(e12Value(2020, 0, true), 2000, 1e-9);
    CHECK(std::isnan(e12Value(-1)));
    const HintLookup none = [](const std::string& n) { return n == "r.value" ? 2000.0 : std::nan(""); };
    NEAR(hintValue("r.value * 2 + e12(0.9k)", none), 4000 + 820 + 0 * 0, 200);
    CHECK(std::isnan(hintValue("nobody + 1", none)));
    CHECK(!hintExpressionError("1 + (").empty());
    EQ(hintText("{r.value|Ohm} and {r.value|=}", none, [](const std::string&) { return std::string(); }).value_or("?"), "2 k\xCE\xA9 and 2k");
}

TEST(hints_say_what_is_wrong_in_a_file) {
    HintBook b;
    readHints(b, "kind: R = R\n[one]\nfind: LAMP x(a b)\nadvice: hm\n[two]\nfind: R r(a b)\nwhen: 1 +\nadvice: hm\n[three]\nfind: R r(a b)\n[four]\nfind: R r(a b)\nadvice: fine\n", "Mine.txt");
    CHECK(b.rules.size() == 1 && b.rules[0].key == "four");
    CHECK(b.warnings.size() == 3);
    CHECK_MSG(b.warnings.size() == 3 && b.warnings[0].find("line 3") != std::string::npos && b.warnings[0].find("LAMP") != std::string::npos, b.warnings.empty() ? "" : b.warnings[0]);
}

TEST(hints_led_without_resistor) {
    const auto m = marks(drawn(kBattery9 + "part D1 D 10 0 1 " + kLed + "\nground GND2 10 2 0\n"));
    EQ(keys(m), "led-no-resistor");
    if (m.size() != 1) return;
    EQ(m[0].on, "D1");
    CHECK(m[0].fixes.size() == 1 && m[0].fixes[0].lines.size() == 1);
    CHECK_MSG(m[0].fixes[0].lines[0] == "INSERT R 820 at D1.anode", m[0].fixes[0].lines[0]);
    CHECK(m[0].measure.current && m[0].measure.part == "D1");
    CHECK_MSG(m[0].formula.find("820 \xCE\xA9") != std::string::npos, m[0].formula);
}

TEST(hints_led_current_and_direction) {
    const auto circuit = [](const std::string& r, int rot) { return drawn(kBattery9 + "part R1 R 10 0 1 value=" + r + "\npart D1 D 10 4 " + std::to_string(rot) + " " + kLed + "\nground GND2 10 6 0\n"); };
    EQ(keys(marks(circuit("680", 1))), "");
    EQ(keys(marks(circuit("100", 1))), "led-too-much");
    EQ(keys(marks(circuit("1e+06", 1))), "led-too-little");
    EQ(keys(marks(circuit("680", 3))), "led-backwards");
    const auto f = all(circuit("680", 1));
    const HintFound* c = with(f, "led-current");
    CHECK(c != nullptr && c->aboutPart("R1") != nullptr && c->typingPart("R1") != nullptr);
    if (c != nullptr) CHECK_MSG(c->aboutPart("R1")->find("10.5 mA") != std::string::npos, *c->aboutPart("R1"));
}

TEST(hints_divider_and_filters_with_numbers) {
    const auto f = all(drawn(kBattery9 + "part R1 R 10 0 1 value=2000\npart R2 R 10 4 1 value=1000\nground GND2 10 6 0\n"));
    const HintFound* d = with(f, "divider");
    CHECK(d != nullptr);
    if (d != nullptr) CHECK_MSG(d->aboutPart("R1") != nullptr && *d->aboutPart("R1") == "R1 and R2 divide 9 V to 3 V, as long as little current is taken there", d->about.empty() ? "" : d->about[0].second);
    const auto g = all(drawn("part V1 V 0 0 1 amplitude=1 wave=1\nground GND1 0 2 0\nwire 0 -2 8 -2\npart R1 R 10 -2 0 value=1600\npart C1 C 12 0 1 value=1e-07\nground GND2 12 2 0\n"));
    const HintFound* r = with(g, "rc-lowpass");
    CHECK(r != nullptr);
    if (r != nullptr) CHECK_MSG(r->formula.find("995 Hz") != std::string::npos, r->formula);
}

TEST(hints_ground_and_open_inputs) {
    EQ(keys(marks(drawn("part V1 V 0 0 1 offset=9 wave=0\npart R1 R 6 0 1 value=1000\nwire 0 -2 6 -2\nwire 0 2 6 2\n"))), "no-ground");
    EQ(keys(marks(drawn("part V1 V 0 0 1 amplitude=1 wave=1\nground GND1 0 2 0\npart U1 OpAmp 9 -1 0\nwire 0 -2 0 -3\nwire 0 -3 4 -3\nwire 4 -3 4 0\nwire 4 0 6 0\n"))), "opamp-minus-open");
}

/// The built-in examples are right as they are: a tip there would be a wrong one.  The exceptions show a mistake on purpose.
TEST(hints_leave_good_circuits_alone) {
    int looked = 0;
    for (const Example& e : examples()) {
        ++looked;
        std::string said;
        for (const HintFound& m : marks(e.schematic)) said += (said.empty() ? "" : " ") + m.rule->key + ":" + m.on;
        EQ(e.key + " " + said, e.key + " " + (e.key == "magic-smoke" ? "led-too-much:D1" : ""));
    }
    CHECK_MSG(looked >= 30, std::to_string(looked));
}

/// Every resistor, capacitor, coil, diode and transistor of the examples is explained.
TEST(hints_explain_the_parts) {
    std::string none;
    for (const Example& e : examples()) {
        const auto f = all(e.schematic);
        for (const Part& p : e.schematic.parts) {
            if (p.type != Part::Type::Component || !(p.comp.type == "R" || p.comp.type == "C" || p.comp.type == "L" || p.comp.type == "D" || p.comp.type == "NPN")) continue;
            if (std::none_of(f.begin(), f.end(), [&](const HintFound& h) { return h.aboutPart(p.comp.id) != nullptr; })) none += e.key + ":" + p.comp.id + " ";
        }
    }
    EQ(none, "");
}

TEST(hints_next_part_at_a_wire) {
    const Schematic s = drawn(kBattery9 + "part D1 D 20 0 1 " + kLed + "\nground GND2 20 2 0\n");
    const HintPin anode{ "D1", 0 };
    const auto n = findHints(book(), standardLibrary(), s, "", &anode);
    CHECK(!n.empty());
    if (n.empty()) return;
    EQ(n[0].rule->key, "next-led-anode-supply");
    EQ(n[0].fixes[0].lines[0], "PUT R 820");
    CHECK_MSG(n[0].fixes[0].lines[1].rfind("END join V1.", 0) == 0, n[0].fixes[0].lines[1]);
}
