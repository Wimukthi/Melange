// tests/test_ai_fix_lines.cpp - the lines of a repair (ai_fix_lines.h): reading them out of an answer, and doing them on
// a drawing.  What a line does to the drawing is checked by the netlist, on every example and at many of its pins.
#include "ai_person.h"
#include "../src/app/ai_fix_lines.h"
#include <algorithm>
#include <set>
using namespace aitest;
using Kind = FixLine::Kind;

namespace {
using Pins = std::set<std::string>;
/// Which pins are joined: each net of two or more pins, and "0" in the one that is ground.
std::set<Pins> netsOf(const Schematic& s) {
    std::map<std::string, Pins> by;
    const Netlist n = buildNetlist(s);
    for (const Part& p : s.parts)
        if (p.type == Part::Type::Component) { const auto it = n.pinNodes.find(p.comp.id); if (it != n.pinNodes.end()) for (size_t k = 0; k < it->second.size(); ++k) by[it->second[k]].insert(p.comp.id + "#" + std::to_string(k)); }
    std::set<Pins> out;
    for (auto& [node, pins] : by) { if (node == "0") pins.insert("0"); if (pins.size() > 1) out.insert(pins); }
    return out;
}
std::set<Pins> without(std::set<Pins> nets, const std::string& pin) {
    std::set<Pins> out;
    for (Pins p : nets) { p.erase(pin); if (p.size() > 1) out.insert(p); }
    return out;
}
std::set<Pins> joined(std::set<Pins> nets, const Pins& all) {
    Pins sum = all; std::set<Pins> out;
    for (bool more = true; more;) { more = false; for (const Pins& p : nets) if (!std::includes(sum.begin(), sum.end(), p.begin(), p.end()) && std::any_of(p.begin(), p.end(), [&](const std::string& q) { return sum.count(q) != 0; })) sum.insert(p.begin(), p.end()), more = true; }
    for (const Pins& p : nets) if (std::none_of(p.begin(), p.end(), [&](const std::string& q) { return sum.count(q) != 0; })) out.insert(p);
    if (sum.size() > 1) out.insert(sum);
    return out;
}
/// A symbol without the thin leads of a part with two pins.
Box body(const Part& p) {
    Box b = partBox(p);
    if (pinPositions(p).size() == 2) { if (b.x1 - b.x0 > b.y1 - b.y0) b.x0 += 1, b.x1 -= 1; else b.y0 += 1, b.y1 -= 1; }
    return b;
}
/// Parts whose symbols lie on each other.
int overlaps(const Schematic& s) {
    int n = 0;
    for (size_t i = 0; i < s.parts.size(); ++i)
        for (size_t j = 0; j < i; ++j) {
            if (s.parts[i].type != Part::Type::Component || s.parts[j].type != Part::Type::Component) continue;
            const Box a = body(s.parts[i]), b = body(s.parts[j]);
            n += a.x0 + 0.6 < b.x1 && b.x0 + 0.6 < a.x1 && a.y0 + 0.6 < b.y1 && b.y0 + 0.6 < a.y1;
        }
    return n;
}
FixApplied done(const Schematic& s, const std::string& answer) { return fixApply(s, standardLibrary(), fixNames(s), fixLines(answer)); }
std::string pinText(const Part& p, size_t k) { const TypeInfo* t = findType(p.comp.type); return p.comp.id + "." + (p.comp.type == "X" ? p.comp.nodes[k] : t->pins[k]); }
}  // namespace

TEST(ai_fix_reads_lines) {
    const std::vector<FixLine> l = fixLines("The cause is R1.\n1. Do this:\n`GROUND V1.b`\n2. CONNECT R1.b to Q1.base\n- DISCONNECT C1.a from N3\nADD R 4.7 kOhm between U1.out and U1.in-\n"
                                            "**ADD D 1N4148 between R1.b and GROUND.**\nINSERT R 330 at D1.anode (limits the current)\nREMOVE V2\nSWAP D1\nSWAP U1.in+ and U1.in-\nPROBE Q1.collector\nSET R1 value = 4.7k\n"
                                            "ADD R\nCONNECT\nCONNECT R1.a\nReMOVE x\nADD R R7 10k between R1.a and N2\nGROUND V1.b\n");
    CHECK(l.size() == 14); if (l.size() != 14) return;
    CHECK(l[0].kind == Kind::Ground && l[0].a == "V1.b" && l[1].kind == Kind::Connect && l[1].a == "R1.b" && l[1].b == "Q1.base" && l[2].a == "C1.a" && l[2].error.empty());
    CHECK(l[3].kind == Kind::Add && l[3].type == "R" && l[3].value == "4.7 kOhm" && l[3].a == "U1.out" && l[3].b == "U1.in-");
    CHECK(l[4].value == "1N4148" && l[4].b == "GROUND" && l[5].kind == Kind::Insert && l[5].a == "D1.anode" && l[6].a == "V2" && l[7].b.empty() && l[8].b == "U1.in-" && l[9].kind == Kind::Probe && l[10].kind == Kind::Set);
    CHECK(!l[11].error.empty() && !l[12].error.empty() && l[13].name == "R7" && l[13].value == "10k");
    EQ(fixProse("Cause.\n1. Do it.\nGROUND V1.b\n```\nSET R1 value = 3\n```\nBye"), "Cause.\n1. Do it.\nBye");
    std::string many; for (int k = 0; k < 500; ++k) many += "REMOVE R" + std::to_string(k) + "\n"; CHECK(fixLines(many).size() == kMostFixLines);
    CHECK(!fixLines("CONNECT " + std::string(100000, 'x') + " to R1.a")[0].error.empty() && fixProse(std::string(100000, 'x')).size() < 7000);
}
TEST(ai_fix_names_nets) {
    Schematic s; for (const Example& e : examples()) if (e.key == "inverting-amp") s = e.schematic;
    const FixNames n = fixNames(s); CHECK_MSG(has(n.wiring, "0 (ground): V1.b U1.in+") && has(n.wiring, "; probe P1") && !n.toAi.empty(), n.wiring);
    for (const auto& [ai, node] : n.toNode) CHECK(n.toAi.at(node) == ai && ai[0] == 'N' && !n.toPerson.at(ai).empty());
    EQ(fixWords("N1 and N12, N1. xN1", { { "N1", "R1 pin 1" } }), "R1 pin 1 and N12, R1 pin 1. xN1");
    std::erase_if(s.parts, [](const Part& p) { return p.type == Part::Type::Ground; });
    CHECK(has(fixNames(s).wiring, "nothing is connected to ground") && has(fixNames(s).wiring, "V1.b")); CHECK(fixNames(Schematic{}).toAi.empty());
}
TEST(ai_fix_wiring_is_exact) {   // on every example without buses: the nets afterwards are just what the line says
    int cuts = 0, joins = 0, adds = 0, inserts = 0, removes = 0, swaps = 0; unsigned seed = 7;
    const auto pick = [&](size_t n) { seed = seed * 1103515245u + 12345u; return static_cast<size_t>((seed >> 16) % n); };
    for (const Example& e : examples()) {
        Schematic s = e.schematic; refreshBlocks(s);
        if (std::any_of(s.wires.begin(), s.wires.end(), [](const Wire& w) { return w.bus; })) continue;
        std::vector<std::pair<size_t, size_t>> pins;
        for (size_t i = 0; i < s.parts.size(); ++i) if (s.parts[i].type == Part::Type::Component && s.parts[i].comp.type != "K") for (size_t k = 0; k < pinPositions(s.parts[i]).size(); ++k) pins.emplace_back(i, k);
        const std::set<Pins> was = netsOf(s); const int before = overlaps(s);
        for (int round = 0; round < 10; ++round) {
            const auto [i, k] = pins[pick(pins.size())]; const auto [j, m] = pins[pick(pins.size())];
            const Part &p = s.parts[i], &q = s.parts[j]; const std::string a = pinText(p, k), b = pinText(q, m), ka = p.comp.id + "#" + std::to_string(k), kb = q.comp.id + "#" + std::to_string(m);
            const bool same = std::any_of(was.begin(), was.end(), [&](const Pins& n) { return n.count(ka) != 0 && n.count(kb) != 0; }) || ka == kb;
            const auto check = [&](const std::string& line, const std::set<Pins>& want, int& count) {
                if (std::none_of(want.begin(), want.end(), [](const Pins& n) { return n.count("0") != 0; })) return;   // it would take the only ground away
                const FixApplied r = done(s, line);
                if (r.lines.size() == 1 && !r.any) { CHECK_MSG(!r.lines[0].error.empty(), line); return; }
                ++count; CHECK_MSG(netsOf(r.after) == want, e.key + ": " + line); CHECK_MSG(overlaps(r.after) <= before, e.key + ": parts on each other: " + line);
            };
            check("DISCONNECT " + a, without(was, ka), cuts);
            if (!same) check("CONNECT " + a + " to " + b, joined(was, { ka, kb }), joins);
            check("GROUND " + a, joined(was, { ka, "0" }), joins);
            check("REMOVE " + p.comp.id, [&] { std::set<Pins> n = was; for (size_t x = 0; x < pinPositions(p).size(); ++x) n = without(n, p.comp.id + "#" + std::to_string(x)); return n; }(), removes);
            if (!same) check("ADD R Rnew1 10k between " + a + " and " + b, joined(joined(was, { ka, "Rnew1#0" }), { kb, "Rnew1#1" }), adds);
            Pins rest; for (const Pins& n : was) if (n.count(ka) != 0) rest = n; rest.erase(ka); rest.insert("Rnew1#1");
            check("INSERT R Rnew1 10 at " + a, joined(joined(without(was, ka), { ka, "Rnew1#0" }), rest), inserts);
            if (pinPositions(p).size() == 2) { std::set<Pins> n; for (Pins x : was) { const std::string u = p.comp.id + "#0", v = p.comp.id + "#1"; const bool hu = x.count(u) != 0, hv = x.count(v) != 0; if (hu != hv) { x.erase(hu ? u : v); x.insert(hu ? v : u); } n.insert(x); } check("SWAP " + p.comp.id, n, swaps); }
        }
    }
    CHECK_MSG(cuts > 100 && joins > 100 && adds > 80 && inserts > 100 && removes > 100 && swaps > 50, std::to_string(cuts) + " " + std::to_string(joins) + " " + std::to_string(adds) + " " + std::to_string(inserts) + " " + std::to_string(removes) + " " + std::to_string(swaps));
}
TEST(ai_fix_lines_in_a_row) {
    Schematic s; for (const Example& e : examples()) if (e.key == "inverting-amp") s = e.schematic;
    const FixApplied r = done(s, "REMOVE R2\nADD R 5k between U1.in- and NEW1\nADD C 1n between NEW1 and U1.out\nPROBE NEW1\nSET R1 value = 2k\nCONNECT N2 to N3\nSWAP U1.in+ U1.in-");
    for (const FixLine& l : r.lines) CHECK_MSG(l.error.empty() && !l.says.empty(), l.text + ": " + l.error);
    const std::set<Pins> n = netsOf(r.after); CHECK(n.count({ "R2#1", "C1#0" }) == 1 && overlaps(r.after) == 0); CHECK(buildNetlist(r.after).warnings.empty());
    EQ(saveSchematic(loadSchematic(saveSchematic(r.after))), saveSchematic(r.after));
}
TEST(ai_fix_lines_refused) {
    Schematic s; for (const Example& e : examples()) if (e.key == "inverting-amp") s = e.schematic;
    const char* bad[] = { "CONNECT R9.a to R1.a", "CONNECT R1.q to R2.a", "CONNECT R1 to R2.a", "CONNECT N77 to R2.a", "CONNECT R1.b to R2.a", "GROUND V1.b", "GROUND nowhere", "ADD Q 2N3904 between R1.a and R2.b", "ADD R lots between R1.a and R2.b",
                          "ADD R between R1.a and R2.b", "ADD R -5 between R1.a and R2.b", "ADD R 1k between R1.b and R2.a", "INSERT D 1N4148 at R1.a", "INSERT R 5 at N1", "REMOVE GND1", "REMOVE R1.a", "SWAP U1", "SWAP R1.b R2.a", "DISCONNECT 0",
                          "SET R1 value = ../../x", "SET R1 id = R2", "SET R77 value = 3", "PROBE ..", "CONNECT . to ....", "CONNECT \xF0\x9F\x98\x80 to \xFF\xFE", "ADD R 1k between NEW;rm and R1.a", "REMOVE X1.X1.X1.R1", "SET R1 value = 10k" };
    for (const char* b : bad) { const FixApplied r = done(s, b); CHECK_MSG(r.lines.size() == 1 && !r.any && !r.lines[0].error.empty() && r.lines[0].says.empty(), b); CHECK(netsOf(r.after) == netsOf(s)); }
    CHECK(!done(Schematic{}, "GROUND R1.a\nADD R 1k between 0 and NEW1").after.parts.empty());
    const FixApplied all = done(s, "REMOVE R1\nREMOVE R2\nREMOVE U1\nREMOVE V1\nREMOVE V1"); CHECK(all.any && all.lines.size() == 4 && std::none_of(all.after.parts.begin(), all.after.parts.end(), [](const Part& p) { return p.type == Part::Type::Component; }));
}
TEST(ai_fix_lines_in_sheets) {
    Person p("rc-charge"); std::string error; p.a.ed.selectAll();
    std::vector<int> two; for (size_t k = 0; k < p.a.ed.doc().parts.size(); ++k) if (p.a.ed.doc().parts[k].comp.id == "R1" || p.a.ed.doc().parts[k].comp.id == "C1") two.push_back(static_cast<int>(k));
    p.a.ed.selectThese(two, {}); CHECK_MSG(p.a.ed.makeSheet(error), error); const Schematic s = p.a.ed.whole();
    std::string block; for (const Part& q : s.parts) if (isBlock(q)) block = q.comp.id;
    const FixApplied r = done(s, "INSERT R 10 at " + block + ".C1.a\nSET " + block + ".R1 value = 2k\nADD R 1M between " + block + ".R1.a and 0\nCONNECT " + block + ".R1.a to V1.a");
    CHECK_MSG(r.lines.size() == 4 && r.lines[0].error.empty() && r.lines[1].error.empty() && r.lines[2].error.empty() && !r.lines[3].error.empty(), r.lines[0].error + "|" + r.lines[1].error + "|" + r.lines[2].error);
    const Netlist n = buildNetlist(r.after); CHECK(n.pinNodes.count(block + ".R2") == 1 && n.pinNodes.count(block + ".R3") == 1); CHECK(n.pinNodes.at(block + ".R3")[1] == "0" || n.pinNodes.at(block + ".R3")[0] == "0"); CHECK(r.after.parts.size() == s.parts.size());
}
