// Acceptance tests of the editor and the engine.  Read-only.
#include <thread>
#include <algorithm>
#include <chrono>
#include <cmath>
#include "../src/app/editor.h"
#include "../src/app/engine.h"
#include "check.h"
using namespace ohm;
static bool straight(const Schematic& s) { for (auto& w : s.wires) if ((w.a.x == w.b.x) == (w.a.y == w.b.y)) return false; return true; }
static const Schematic& ex(const char* k) { for (auto& e : examples()) if (e.key == k) return e.schematic; static Schematic none; return none; }
static std::map<std::string, std::vector<std::string>> nets(const Schematic& s) { return buildNetlist(s).pinNodes; }
static int idx(const Schematic& s, const std::string& id) { for (size_t i = 0; i < s.parts.size(); ++i) if (s.parts[i].comp.id == id) return (int) i; return -1; }

TEST(ed_place_and_ids) {
    Editor e; CHECK(!e.dirty()); const int a = e.place(Part::Type::Component, "R", {0, 0}, 0), b = e.place(Part::Type::Component, "R", {9, 0}, 1);
    EQ(e.doc().parts[a].comp.id, "R1"); EQ(e.doc().parts[b].comp.id, "R2"); CHECK(e.dirty()); CHECK(e.selectedParts() == std::vector<int>{b});
    e.place(Part::Type::Component, "NPN", {0, 9}, 0); EQ(e.doc().parts.back().comp.id, "Q1"); e.place(Part::Type::Component, "PNP", {9, 9}, 0); EQ(e.doc().parts.back().comp.id, "Q2");
    e.place(Part::Type::Ground, "R", {0, 20}, 0); EQ(e.doc().parts.back().comp.id, "GND1"); e.place(Part::Type::Probe, "R", {5, 20}, 0); EQ(e.doc().parts.back().comp.id, "P1");
    for (const char* k : {"C", "L", "V", "I", "D", "NMOS", "OpAmp", "Switch"}) e.place(Part::Type::Component, k, {20, 0}, 0);
    for (auto& p : e.doc().parts) if (p.type == Part::Type::Component) for (const ParamDef& pd : findType(p.comp.type)->params)   // every parameter but the advanced ones
        CHECK_MSG(p.comp.params.count(pd.name) == (pd.advanced ? 0u : 1u), p.comp.id + ": place() and " + pd.name);
    for (auto& p : e.doc().parts) if (p.comp.type == "V") { CHECK(p.comp.wave().type == Wave::Type::Sine); NEAR(p.comp.wave().amplitude, 1, 0); }
    for (auto& p : e.doc().parts) if (p.type == Part::Type::Component && (p.comp.type == "R" || p.comp.type == "C" || p.comp.type == "L")) CHECK(p.comp.get("value") > 0);
    e.click({0, 0.2}, false); e.deleteSelection(); e.place(Part::Type::Component, "R", {0, 0}, 0); EQ(e.doc().parts.back().comp.id, "R1");
}
TEST(ed_undo_redo_dirty) {
    Editor e; e.load(ex("ce-amp")); CHECK(!e.dirty() && !e.canUndo()); const std::string start = saveSchematic(e.doc()); e.selectAll(); e.deleteSelection(); CHECK(e.doc().parts.empty() && e.doc().wires.empty() && e.dirty()); e.undo(); EQ(saveSchematic(e.doc()), start); CHECK(!e.dirty() && e.canRedo());
    e.redo(); CHECK(e.doc().parts.empty()); e.undo(); e.addWire({50, 50}, {50, 50}, true); CHECK(e.canRedo());                                       // nothing happened
    e.addWire({50, 50}, {55, 58}, true); CHECK(!e.canRedo()); CHECK(straight(e.doc())); const size_t n = e.doc().wires.size(); CHECK(n == ex("ce-amp").wires.size() + 2); e.markSaved(); CHECK(!e.dirty()); e.undo(); CHECK(e.dirty());
    for (int i = 0; i < 300; ++i) e.addWire({60, i * 2}, {64, i * 2}, true); int u = 0; while (e.canUndo() && u < 1000) { e.undo(); ++u; } CHECK(u >= 200 && u <= 301);
}
TEST(ed_hit_and_select) {
    Editor e; e.load(ex("ce-amp")); const int q = idx(e.doc(), "Q1"); const Part& p = e.doc().parts[q]; const Pt pin = pinPositions(p)[1];
    Hit h = e.hit({p.pos.x + 0.1, p.pos.y - 0.2}); CHECK(h.type == Hit::Type::Part && h.index == q); h = e.hit({pin.x + 0.2, pin.y + 0.1}); CHECK(h.type == Hit::Type::Pin && h.pin == 1); CHECK(e.hit({500, 500}).type == Hit::Type::None);
    e.load({}); e.addWire({0, 0}, {10, 0}, true); h = e.hit({5, 0.2}); CHECK(h.type == Hit::Type::Wire && h.index == 0); CHECK(e.hit({5, 0.6}).type == Hit::Type::None);
    e.load(ex("ce-amp")); e.selectBox({-1000, -1000}, {1000, 1000}, false); CHECK(e.selectedParts().size() == e.doc().parts.size() && e.selectedWires().size() == e.doc().wires.size()); e.click({500, 500}, false); CHECK(e.selectedParts().empty() && e.selectedWires().empty());
}
TEST(ed_move_keeps_connections) {
    for (const char* k : {"ce-amp", "bridge", "astable", "buck"}) for (const char* id : {"R1", "D1", "Q1", "C1", "V1"}) {
        Editor e; e.load(ex(k)); const int i = idx(e.doc(), id); if (i < 0) continue; const auto before = nets(e.doc()); const Pt from = e.doc().parts[i].pos; const int s0 = e.structureRevision();
        e.clearSelection(); e.click({from.x + 0.0, from.y + 0.0}, false); CHECK_MSG(e.selectedParts() == std::vector<int>{i}, std::string(k) + " " + id);
        e.beginMove(); e.moveBy(0, -20); e.moveBy(1, -30); CHECK(straight(e.doc())); e.endMove(); CHECK(e.structureRevision() > s0); CHECK(e.doc().parts[i].pos == (Pt{from.x + 1, from.y - 30}));
        auto after = nets(e.doc()); std::map<std::string, std::string> m; for (auto& [part, n] : before) for (size_t p = 0; p < n.size(); ++p) { auto [it, fresh] = m.emplace(n[p], after[part][p]); CHECK_MSG(it->second == after[part][p], std::string(k) + ": " + part + " lost a connection when " + id + " moved"); }
        e.undo(); CHECK(nets(e.doc()) == before && !e.dirty()); e.beginMove(); e.moveBy(3, 3); e.cancelMove(); CHECK(!e.dirty()); e.beginMove(); e.moveBy(4, 0); e.moveBy(0, 0); e.endMove(); CHECK(!e.dirty());
    }
}
TEST(ed_rotate_copy_paste) {
    Editor e; const int r = e.place(Part::Type::Component, "R", {5, 5}, 0); e.rotateSelection(); CHECK(e.doc().parts[r].rot == 1 && e.doc().parts[r].pos == (Pt{5, 5})); for (int i = 0; i < 3; ++i) e.rotateSelection(); CHECK(e.doc().parts[r].rot == 0);
    e.load(ex("bridge")); const auto before = nets(e.doc()); e.selectAll(); e.rotateSelection(); CHECK(straight(e.doc())); CHECK(nets(e.doc()).size() == before.size()); CHECK(nets(e.doc()) == before);
    e.load(ex("half-wave")); const size_t n = e.doc().parts.size(), w = e.doc().wires.size(); e.selectAll(); e.copy(); e.paste({0, 60}); CHECK(e.doc().parts.size() == 2 * n && e.doc().wires.size() == 2 * w && e.selectedParts().size() == n); buildNetlist(e.doc());   // throws on duplicate ids
    e.undo(); CHECK(e.doc().parts.size() == n && !e.dirty());
}
TEST(ed_mirror) {
    Editor e; e.place(Part::Type::Component, "NPN", {5, 5}, 1); const auto p0 = pinPositions(e.doc().parts[0]); e.mirrorSelection(); const auto p1 = pinPositions(e.doc().parts[0]);
    for (size_t k = 0; k < 3; ++k) CHECK(p1[k] == (Pt{10 - p0[k].x, p0[k].y}));
    const Schematic back = loadSchematic(saveSchematic(e.whole())); CHECK(back.parts[0].rot == e.doc().parts[0].rot && back.parts[0].rot >= 4);
    e.rotateSelection(); CHECK(e.doc().parts[0].rot >= 4); e.undo(); e.selectAll(); e.mirrorSelection(); CHECK(pinPositions(e.doc().parts[0]) == p0); CHECK(e.doc().parts[0].rot == 1);
    for (const char* k : { "bridge", "half-wave" }) { e.load(ex(k)); const auto before = nets(e.doc()); e.selectAll(); e.mirrorSelection(); CHECK(straight(e.doc())); CHECK(nets(e.doc()) == before); e.mirrorSelection(); CHECK(nets(e.doc()) == before); }
}
TEST(ed_refs) {   // F and K start with references; renaming a part renames the references to it; a reference is a field
    Editor e; const int v = e.place(Part::Type::Component, "V", {0, 0}, 0); const int f = e.place(Part::Type::Component, "F", {10, 0}, 0);
    const int k = e.place(Part::Type::Component, "K", {20, 0}, 0); std::string err;
    CHECK(e.doc().parts[f].comp.refs.size() == 1 && e.doc().parts[k].comp.refs.size() == 2);
    CHECK(e.setField(v, "id", "VIN", err)); EQ(e.doc().parts[f].comp.refs[0], std::string("VIN"));
    const int s0 = e.structureRevision(); CHECK(e.setField(f, "ref1", "V7", err)); EQ(e.doc().parts[f].comp.refs[0], std::string("V7")); CHECK(e.structureRevision() > s0);
    CHECK(!e.setField(f, "ref1", "", err)); CHECK(!e.setField(f, "ref2", "V1", err)); e.undo(); EQ(e.doc().parts[f].comp.refs[0], std::string("VIN"));
}

TEST(ed_fields) {
    Editor e; const int r = e.place(Part::Type::Component, "R", {0, 0}, 0); std::string err; const int s0 = e.structureRevision(), v0 = e.valueRevision(); CHECK(e.setField(r, "value", "4k7", err)); NEAR(e.doc().parts[r].comp.get("value"), 4700, 1e-9); CHECK(e.structureRevision() == s0 && e.valueRevision() > v0);
    CHECK(!e.setField(r, "value", "-5", err) && !err.empty()); CHECK(!e.setField(r, "value", "abc", err)); CHECK(!e.setField(r, "nope", "1", err)); NEAR(e.doc().parts[r].comp.get("value"), 4700, 1e-9); e.stepField(r, "value", 1); NEAR(e.doc().parts[r].comp.get("value"), 5600, 1e-6); e.stepField(r, "value", -2); NEAR(e.doc().parts[r].comp.get("value"), 3900, 1e-6);
    for (int i = 0; i < 40; ++i) e.stepField(r, "value", 1); CHECK(e.doc().parts[r].comp.get("value") > 4e6); const int c = e.place(Part::Type::Component, "R", {9, 0}, 0); CHECK(!e.setField(c, "id", "R1", err)); CHECK(!e.setField(c, "id", "", err)); CHECK(e.setField(c, "id", "RLoad", err)); EQ(e.doc().parts[c].comp.id, "RLoad");
    const int v = e.place(Part::Type::Component, "V", {0, 9}, 0); auto has = [&](const char* k) { for (auto& f : e.fields(v)) if (f.key == k) return true; return false; }; while (e.doc().parts[v].comp.wave().type != Wave::Type::DC) CHECK(e.setField(v, "wave", "", err)); CHECK(has("offset") && !has("freq") && !has("duty"));
    e.setField(v, "wave", "", err); CHECK(has("freq") && has("amplitude")); while (e.doc().parts[v].comp.wave().type != Wave::Type::Square) e.setField(v, "wave", "", err); CHECK(has("duty")); CHECK(e.setField(v, "duty", "25", err)); NEAR(e.doc().parts[v].comp.wave().duty, 0.25, 1e-12); CHECK(!e.setField(v, "duty", "150", err)); CHECK(!e.setField(v, "freq", "0", err));
    const int sw = e.place(Part::Type::Component, "Switch", {0, 19}, 0); e.toggleSwitch(sw); CHECK(e.doc().parts[sw].comp.get("closed") == 1); EQ(e.fields(sw)[0].key, "id"); for (const char* k : {"D", "NPN", "NMOS", "OpAmp", "C", "L", "I"}) { const int i = e.place(Part::Type::Component, k, {40, 0}, 0); CHECK(e.fields(i).size() >= 2); for (auto& f : e.fields(i)) CHECK(!f.label.empty() && !f.text.empty()); }
}
TEST(eng_scope) {
    Engine g; Schematic s = ex("inverting-amp"); g.restart(s); EQ(g.error(), ""); g.simulate(s.secondsPerDiv * 25); NEAR(g.time(), s.secondsPerDiv * 25, s.dt * 1.5); auto c = g.scope(); CHECK(!c.empty() && c[0].points.size() > 200 && c[0].points.size() <= 2000); if (c.empty() || c[0].points.empty()) return;
    double f = 0; for (auto& p : s.parts) if (p.comp.type == "V" && p.comp.wave().type != Wave::Type::DC) f = p.comp.wave().freq; CHECK(c[0].m.hasFreq); NEAR(c[0].m.freq, f, f * 0.01); CHECK(c[0].points.front().x >= 0 && c[0].points.back().x <= 10 && c[0].points.back().x > 9.8);
    const double mid = (c[0].m.min + c[0].m.max) / 2, span = c[0].m.max - c[0].m.min; NEAR((c[0].points[0].lo + c[0].points[0].hi) / 2, mid, span * 0.1); CHECK(c[0].points[c[0].points.size() / 400 + 3].hi > mid);       // rising at the left edge
    CHECK(span / c[0].voltsPerDiv <= 7 && span / c[0].voltsPerDiv > 2); const double e10 = std::pow(10, std::floor(std::log10(c[0].voltsPerDiv) + 1e-9)), lead = c[0].voltsPerDiv / e10; CHECK(std::abs(lead - 1) < 1e-6 || std::abs(lead - 2) < 1e-6 || std::abs(lead - 5) < 1e-6);
}
TEST(eng_runs_live) {
    for (auto& e : examples()) { Engine g; g.restart(e.schematic); g.setRunning(true); double worst = 0; for (int i = 0; i < 60; ++i) { const auto t = std::chrono::steady_clock::now(); g.advance(1 / 60.0); worst = std::max(worst, std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count()); } EQ(g.error(), ""); CHECK_MSG(worst < 0.030, e.key + " took " + std::to_string(worst * 1000) + " ms for one frame"); CHECK_MSG(g.time() > e.schematic.secondsPerDiv * 2.5 && g.time() < e.schematic.secondsPerDiv * 5.5, e.key + ": wrong speed, " + std::to_string(g.time() / e.schematic.secondsPerDiv) + " divisions in 1 s"); const double t = g.time(); g.setRunning(false); g.advance(1); NEAR(g.time(), t, 0); }
}
TEST(eng_update_and_errors) {
    Schematic s = ex("rc-charge"); Engine g; g.restart(s); g.simulate(s.secondsPerDiv * 5); const double t = g.time(); Component r; for (auto& p : s.parts) if (p.comp.id == "R1") r = p.comp; r.set("value", r.get("value") * 2); g.update(r); g.simulate(s.secondsPerDiv); EQ(g.error(), ""); CHECK(g.time() > t);
    g.setSecondsPerDiv(s.secondsPerDiv * 2); g.simulate(s.secondsPerDiv * 30); CHECK(!g.scope().empty()); g.restart({}); CHECK(!g.error().empty()); CHECK(g.scope().empty()); g.advance(0.1); NEAR(g.pinVoltage("R1", 0), 0, 0); NEAR(g.current("nope"), 0, 0); Component z; z.id = "nope"; g.update(z); g.restart(s); EQ(g.error(), "");
}
TEST(eng_bode) {
    auto b = computeBode(ex("sallen-key")); EQ(b.error, ""); CHECK(b.freqs.size() == 200); NEAR(b.freqs.front(), 10, 1e-6); NEAR(b.freqs.back(), 1e6, 1e-3); CHECK(!b.db.empty()); for (auto& [k, v] : b.db) CHECK(v.size() == 200); CHECK(!computeBode({}).error.empty()); CHECK(!computeBode(ex("astable")).error.empty());
}
TEST(ed_review_findings) {
    Editor e; e.addWire({0, 0}, {4, 0}, true); e.addWire({8, 0}, {20, 0}, true); const int r = e.place(Part::Type::Component, "R", {6, 0}, 0); e.click({6, 0}, false); CHECK(e.selectedParts() == std::vector<int>{r}); e.deleteSelection(); CHECK(e.doc().parts.empty() && e.doc().wires.size() == 2); e.undo();   // the wires stay
    e.load({}); e.addWire({100, 100}, {110, 100}, true); e.selectAll(); e.rotateSelection(); CHECK(e.doc().wires[0].a.x == 105 && e.doc().wires[0].b.x == 105);       // about its own centre, not the origin
    for (auto& x : examples()) { e.load(x.schematic); e.selectBox({-1000, -1000}, {12, 1000}, false); std::vector<Wire> sel; for (int i : e.selectedWires()) sel.push_back(e.doc().wires[i]); const auto net = nets(e.doc()); e.beginMove(); e.moveBy(3, 1); e.moveBy(-7, 2); e.endMove(); CHECK(straight(e.doc())); CHECK(e.selectedWires().size() == sel.size());
        for (size_t i = 0; i < sel.size() && i < e.selectedWires().size(); ++i) CHECK_MSG(e.doc().wires[e.selectedWires()[i]].a == (Pt{sel[i].a.x - 7, sel[i].a.y + 2}), x.key + ": another wire is selected after the move");
        auto after = nets(e.doc()); std::map<std::string, std::string> m; bool kept = true; for (auto& [part, n] : net) for (size_t p = 0; p < n.size(); ++p) kept = kept && m.emplace(n[p], after[part][p]).first->second == after[part][p]; CHECK_MSG(kept, x.key + ": a connection was lost"); }
    Engine g; Schematic s = examples()[0].schematic; for (double a : {0.9, 1.3, 2.6, 6.5, 30.0}) { for (auto& p : s.parts) if (p.comp.type == "V") p.comp.setWave({Wave::Type::Sine, 0, a, 0.5 / s.secondsPerDiv, 0, 0.5}); g.restart(s); g.simulate(s.secondsPerDiv * 30); for (auto& c : g.scope()) if (c.m.max - c.m.min > 1e-6) CHECK_MSG((c.m.max - c.m.min) / c.voltsPerDiv > 2.7, c.probe + " is drawn too small"); }
}
TEST(eng_fast_time_base) {      // slices shorter than a step used to be stored as 0 V, which drew a solid block
    for (auto& x : examples()) for (double f : {1.0, 0.05}) { if (x.schematic.real) continue;   // Real mode is noisy: a flat trace does jitter
        Engine g; Schematic s = x.schematic; s.secondsPerDiv *= f; g.restart(s); g.simulate(s.secondsPerDiv * 40 + x.schematic.secondsPerDiv * 10); g.setSecondsPerDiv(s.secondsPerDiv * 0.5); g.simulate(s.secondsPerDiv * 20);
        for (auto& c : g.scope()) { int flips = 0; const double span = c.m.max - c.m.min; if (span < 1e-6) continue; for (size_t i = 2; i < c.points.size(); ++i) flips += std::abs(c.points[i].hi - c.points[i - 2].hi) < 0.02 * span && std::abs(c.points[i].hi - c.points[i - 1].hi) > 0.2 * span; CHECK_MSG(flips < 5, x.key + ": the trace jumps to and fro"); } }
}
TEST(ed_undo_of_every_kind) {     // after each edit: undo gives exactly the document before it, redo the one after it
    Editor e; e.load(ex("rc-charge")); std::string err; auto now = [&] { return saveSchematic(e.doc()); };
    auto step = [&](const char* what, auto f) { const std::string a = now(); f(); const std::string b = now(); CHECK_MSG(a != b, what); e.undo(); CHECK_MSG(now() == a, what); e.redo(); CHECK_MSG(now() == b, what); };
    int r = -1, v = -1; for (size_t i = 0; i < e.doc().parts.size(); ++i) { if (e.doc().parts[i].comp.id == "R1") r = (int) i; if (e.doc().parts[i].comp.id == "V1") v = (int) i; }
    step("value", [&] { CHECK(e.setField(r, "value", "4k7", err)); }); step("name", [&] { CHECK(e.setField(r, "id", "Rx", err)); }); step("wave", [&] { CHECK(e.setField(v, "wave", "", err)); }); step("freq", [&] { CHECK(e.setField(v, "freq", "123", err)); }); step("step", [&] { e.stepField(r, "value", 2); }); step("step wave", [&] { e.stepField(v, "wave", 1); });
    step("place", [&] { e.place(Part::Type::Component, "Switch", {40, 0}, 0); }); step("switch", [&] { e.toggleSwitch((int) e.doc().parts.size() - 1); }); step("wire", [&] { e.addWire({50, 0}, {60, 5}, true); }); e.selectAll(); step("rotate", [&] { e.rotateSelection(); }); e.selectAll(); step("move", [&] { e.beginMove(); e.moveBy(3, 4); e.endMove(); }); e.selectAll(); step("duplicate", [&] { e.duplicate(); }); e.selectAll(); step("delete", [&] { e.deleteSelection(); });
    e.load(ex("rc-charge")); CHECK(e.setField(r, "value", "1234567", err)); const double x = e.doc().parts[r].comp.get("value"); for (auto& f : e.fields(r)) if (f.key == "value") CHECK(e.setField(r, "value", f.text, err)); CHECK(e.doc().parts[r].comp.get("value") == x);     // untouched text does not round
}

TEST(ed_subcircuit_fields) {   // an X part's fields are its definition's parameters; a change rebuilds the simulation
    Schematic s; s.subckts = {makeSubcircuit(".subckt amp in out params: gain=5 fc=1k\nE1 out 0 in 0 {gain}\n.ends\n")};
    Part x; x.comp.id = "X1"; x.comp.type = "X"; x.comp.subckt = "AMP"; x.comp.nodes = s.subckts[0].pins; x.comp.set("gain", 3); s.parts = {x};
    Editor ed; ed.load(s);
    const std::vector<Field> f = ed.fields(0);
    CHECK(f.size() == 4 && f[1].key == "model" && f[1].text == "AMP" && f[2].key == "fc" && f[2].text == "1k" && f[3].key == "gain" && f[3].text == "3");
    std::string err; const int sr = ed.structureRevision();
    CHECK(ed.setField(0, "fc", "2k", err) && ed.doc().parts[0].comp.get("fc") == 2000 && ed.structureRevision() > sr);
    CHECK(!ed.setField(0, "nosuch", "1", err) && !err.empty());
    ed.stepField(0, "gain", 1); NEAR(ed.doc().parts[0].comp.get("gain"), 3.3, 1e-12);
}
TEST(ed_source_waveforms) {   // Pulse shows its seven fields; PWL gets points, checks them and drops them when it stops being PWL
    Editor e; const int v = e.place(Part::Type::Component, "V", {0, 0}, 0); std::string err;
    auto has = [&](const char* k) { for (auto& f : e.fields(v)) if (f.key == k) return true; return false; };
    auto type = [&] { return static_cast<Wave::Type>(static_cast<int>(e.doc().parts[v].comp.get("wave"))); };
    CHECK(e.setField(v, "wave", "Pulse", err) && type() == Wave::Type::Pulse);
    CHECK(has("v1") && has("v2") && has("td") && has("tr") && has("tf") && has("pw") && has("per") && !has("offset") && !has("freq") && !has("expr"));
    CHECK(e.setField(v, "per", "2m", err) && e.doc().parts[v].comp.wave().per == 2e-3);
    CHECK(!e.setField(v, "pw", "5m", err) && !err.empty());   // longer than the period
    CHECK(e.setField(v, "wave", "PWL", err) && type() == Wave::Type::Pwl && has("expr") && has("repeat") && !has("v1"));
    CHECK(e.doc().parts[v].comp.wave().points.size() == 3);
    const int s0 = e.structureRevision();
    CHECK(e.setField(v, "expr", "0 0 1m 5 3m 5 4m 0", err) && e.doc().parts[v].comp.wave().points.size() == 4 && e.structureRevision() > s0);
    CHECK(!e.setField(v, "expr", "0 0 1m", err) && !err.empty() && e.doc().parts[v].comp.wave().points.size() == 4);
    CHECK(e.setField(v, "wave", "DC", err) && e.doc().parts[v].comp.expr.empty() && type() == Wave::Type::DC);
    e.undo(); CHECK(type() == Wave::Type::Pwl && e.doc().parts[v].comp.wave().points.size() == 4);
    e.stepField(v, "wave", 1); CHECK(type() == Wave::Type::DC && e.doc().parts[v].comp.expr.empty());   // the wheel past PWL wraps to DC
    // the live simulator runs a PWL source and shows its value
    Schematic s = ex("rc-charge"); std::string vid;
    for (Part& p : s.parts) if (p.type == Part::Type::Component && p.comp.type == "V") { p.comp.set("wave", 5); p.comp.expr = "0 0 1m 4"; vid = p.comp.id; }
    Engine g; g.restart(s); g.simulate(0.5e-3); EQ(g.error(), ""); NEAR(g.pinVoltage(vid, 0) - g.pinVoltage(vid, 1), 2.0, 0.05);
}
TEST(ed_mcu_program) {   // the program is a field of its own, checked before it is kept; the clock's duty is in percent
    Editor e; const int u = e.place(Part::Type::Component, "MCU", {0, 0}, 0); std::string err;
    const Field* program = nullptr; const std::vector<Field> f = e.fields(u);
    for (const Field& x : f) if (x.key == "expr") program = &x;
    CHECK(program != nullptr && program->label == "Program" && program->text.empty());
    CHECK(e.setField(u, "expr", "n = n + 1; out1 = n > 3", err) && e.doc().parts[u].comp.expr == "n = n + 1; out1 = n > 3");
    CHECK(!e.setField(u, "expr", "out1 = m", err) && err.rfind("The program reads m", 0) == 0 && e.doc().parts[u].comp.expr == "n = n + 1; out1 = n > 3");
    const int k = e.place(Part::Type::Component, "Clock", {10, 0}, 0);
    for (const Field& x : e.fields(k)) if (x.key == "duty") EQ(x.text, "50");
    CHECK(e.setField(k, "duty", "25", err)); NEAR(e.doc().parts[k].comp.get("duty"), 0.25, 1e-12);
}
TEST(eng_threaded_keeps_pace) {   // on its own thread: about 5 divisions per second of wall time, as on the caller's
    Engine g; g.setThreaded(true); const Schematic& s = ex("rc-charge"); g.restart(s); g.setRunning(true);
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 60; ++i) { g.advance(1 / 60.0); std::this_thread::sleep_until(t0 + std::chrono::microseconds(16667 * (i + 1))); }
    EQ(g.error(), ""); const double div = g.time() / s.secondsPerDiv; CHECK_MSG(div > 3.0 && div < 5.5, std::to_string(div) + " divisions in 1 s");
    { const Engine::Hold h(g); const double t = g.time(); std::this_thread::sleep_for(std::chrono::milliseconds(60)); NEAR(g.time(), t, 0); }   // held: it stands still
    g.setRunning(false); const double t = g.time(); g.advance(0.5); std::this_thread::sleep_for(std::chrono::milliseconds(50)); NEAR(g.time(), t, 0);   // stopped: it does not run
}
TEST(eng_threaded_same_run) {   // the thread steps the same steps: at the same time, the same voltages as one call of simulate()
    for (const char* key : {"rc-charge", "astable", "magic-smoke"}) {
        Engine a; a.setThreaded(true); a.restart(ex(key)); a.setRunning(true);
        for (int i = 0; i < 20; ++i) { a.advance(1 / 60.0); std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
        a.setRunning(false); std::this_thread::sleep_for(std::chrono::milliseconds(20));
        const double t = a.time(); CHECK_MSG(t > 0, key);
        Engine b; b.restart(ex(key)); b.simulate(t); NEAR(b.time(), t, 1e-12);
        for (const auto& pn : a.netlist().pinNodes) for (const std::string& n : pn.second) CHECK_MSG(a.nodeVoltage(n) == b.nodeVoltage(n), std::string(key) + " " + n);
        const auto ca = a.scope(), cb = b.scope(); CHECK(ca.size() == cb.size()); for (size_t k = 0; k < ca.size() && k < cb.size(); ++k) CHECK(ca[k].points.size() == cb[k].points.size());
    }
    { Engine c; c.setThreaded(true); c.restart(ex("buck")); c.setRunning(true); for (int i = 0; i < 5; ++i) c.advance(0.1); }   // destroyed while it runs: it stops
}
