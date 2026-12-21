// tests/test_ui_scope.cpp - the scope's channels: probe settings in the file, the view of a curve, the properties fields,
// and the channel bar, menu, wheel and marker drag as a person uses them.
#include "../src/app/app.h"
#include "../src/app/engine_channels.h"
#include "../src/core/sch_file.h"
#include "check.h"
#include <cmath>
using namespace ohm;
namespace {
struct Quiet : Host {
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc&, const std::string&) override {}
    void hideEdit() override {}
};
struct Person {
    Quiet h; App a{h};
    Person() { a.resize(1600, 1000); }
    void click(float x, float y, MouseButton b = MouseButton::Left) { a.mouseMove(x, y, {}); a.mouseDown(b, x, y, {}); a.mouseUp(b, x, y, {}); }
    const Button* button(Act act, const std::string& key) {
        static UiLayout l; l = a.layout();
        for (const Button& b : l.buttons) if (b.act == act && b.key == key) return &b;
        return nullptr;
    }
    bool menu(const std::string& label) {   // clicks the row of the open menu
        const MenuGeom g = menuGeom(a.ui);
        for (size_t i = 0; i < a.ui.menu.items.size() && i < g.rows.size(); ++i)
            if (a.ui.menu.items[i].label == label) { const Rc r = g.rows[i]; click((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2); return true; }
        return false;
    }
    Channel ch(const std::string& id) { return channelFor(a.ed.whole(), id); }
    double vpd(const std::string& id) {   // the volts per division the trace has now
        for (const Curve& c : a.eng.scope()) if (c.probe == id) return traceView(c, ch(id)).vpd;
        return 0;
    }
    float marker(const std::string& id) {   // where the trace's marker is drawn
        const UiLayout l = a.layout();
        for (const Curve& c : a.eng.scope())
            if (c.probe == id) return l.plot.y0 + l.plot.h() / 2 - static_cast<float>(traceView(c, ch(id)).zeroY() * (l.plot.h() / 8.0));
        return -1;
    }
};
Curve curve(double lo, double hi, double mean) { Curve c; c.probe = "P1"; c.points = { {0, lo, lo}, {5, hi, hi}, {10, lo, lo} }; c.m.min = lo; c.m.max = hi; c.m.mean = mean; c.voltsPerDiv = 1; return c; }
}  // namespace

TEST(scope_channel_file) {   // a probe's channel goes into its line and back; nonsense is refused with its line
    const std::string text = "Melange 2\ntitle t\ndt 1e-05\ndiv 0.001\nprobe P1 0 0 0 coupling=1 invert=1 pos=-1.5 show=0 vdiv=0.5\nprobe P2 4 0 0\nend\n";
    const Schematic s = loadSchematic(text);
    EQ(saveSchematic(s), text);
    const Channel c = channelOf(s.parts[0]);
    CHECK(!c.shown && c.invert && c.coupling == Coupling::AC);
    NEAR(c.vdiv, 0.5, 0); NEAR(c.pos, -1.5, 0);
    const Channel d = channelOf(s.parts[1]);
    CHECK(d.shown && !d.invert && d.coupling == Coupling::DC && d.vdiv == 0 && d.pos == 0);
    for (const char* bad : { "show=2", "pos=9", "coupling=3", "vdiv=-1", "colour=1", "pos" }) {
        bool threw = false;
        try { (void)loadSchematic("Melange 2\ntitle t\ndt 1e-05\ndiv 0.001\nprobe P1 0 0 0 " + std::string(bad) + "\nend\n"); } catch (const CircuitError&) { threw = true; }
        CHECK(threw);
    }
    bool threw = false;   // a ground takes no settings
    try { (void)loadSchematic("Melange 2\ntitle t\ndt 1e-05\ndiv 0.001\nground G1 0 0 0 show=0\nend\n"); } catch (const CircuitError&) { threw = true; }
    CHECK(threw);
    // A probe inside a sheet, named as the engine names it.
    const Schematic h = loadSchematic("Melange 2\ntitle t\ndt 1e-05\ndiv 0.001\npart X1 X 0 0 0 subckt=inner model=sheet\nsheet inner\nprobe P1 0 0 0 invert=1\nend\n");
    CHECK(findProbe(h, "X1.P1") != nullptr && channelFor(h, "X1.P1").invert);
    CHECK(findProbe(h, "P1") == nullptr && findProbe(h, "X2.P1") == nullptr);
}

TEST(scope_channel_view) {   // 1-2-5 steps; invert, AC, ground and a fixed scale move the trace as on a bench scope
    NEAR(stepVdiv(1, 1), 2, 1e-12); NEAR(stepVdiv(2, 1), 5, 1e-12); NEAR(stepVdiv(5, 1), 10, 1e-12);
    NEAR(stepVdiv(1, -1), 0.5, 1e-12); NEAR(stepVdiv(0.5, -1), 0.2, 1e-12); NEAR(stepVdiv(0.2, -1), 0.1, 1e-12);
    NEAR(stepVdiv(0.003, 1), 0.005, 1e-15); NEAR(stepVdiv(1e6, 1), 1e6, 0); NEAR(stepVdiv(1e-9, -1), 1e-9, 0);
    const Curve c = curve(2, 6, 4);   // 2 V to 6 V
    Channel ch;
    TraceView v = traceView(c, ch);
    CHECK(v.automatic); NEAR(v.vpd, 1, 1e-12);   // a 4 V span: 1 V/div, too far from 0 to centre on it
    NEAR(v.y(4), 0, 1e-12);
    ch.vdiv = 2;
    v = traceView(c, ch);
    NEAR(v.vpd, 2, 0); NEAR(v.y(6), 3, 1e-12); NEAR(v.zeroY(), 0, 0);   // fixed: zero on the middle line
    ch.pos = 1.5;
    NEAR(traceView(c, ch).y(6), 4.5, 1e-12); NEAR(traceView(c, ch).zeroY(), 1.5, 1e-12);
    ch.invert = true;
    NEAR(traceView(c, ch).y(6), -1.5, 1e-12);
    const Measurement inv = shownMeasurement(c, traceView(c, ch));
    NEAR(inv.min, -6, 1e-12); NEAR(inv.max, -2, 1e-12); NEAR(inv.mean, -4, 1e-12);
    ch = {}; ch.coupling = Coupling::AC;
    v = traceView(c, ch);
    NEAR(v.shown(4), 0, 1e-12); NEAR(v.centre, 0, 0); NEAR(v.vpd, 1, 1e-12);   // the mean is gone: -2..2 V around 0
    const Measurement ac = shownMeasurement(c, v);
    NEAR(ac.min, -2, 1e-12); NEAR(ac.max, 2, 1e-12);
    ch.coupling = Coupling::Ground;
    v = traceView(c, ch);
    NEAR(v.y(6), v.zeroY(), 1e-12); CHECK(!shownMeasurement(c, v).hasFreq);
    EQ(vdivText(traceView(c, Channel{})), std::string("Auto 1 V/div"));
    ch = {}; ch.vdiv = 0.5;
    EQ(vdivText(traceView(c, ch)), std::string("500 mV/div"));
}

TEST(scope_channel_fields) {   // a selected probe shows its channel in the properties; each change is one undo step
    Person p;
    p.a.openExample("rc-charge");
    int probe = -1;
    for (size_t k = 0; k < p.a.ed.doc().parts.size(); ++k) if (p.a.ed.doc().parts[k].type == Part::Type::Probe) probe = static_cast<int>(k);
    CHECK(probe >= 0);
    std::vector<std::string> keys;
    for (const Field& f : p.a.ed.fields(probe)) keys.push_back(f.key);
    CHECK((keys == std::vector<std::string>{ "id", "of", "show", "vdiv", "pos", "coupling", "invert" }));
    EQ(p.a.ed.fields(probe)[3].text, std::string("Auto"));
    const int structure = p.a.ed.structureRevision();
    std::string err;
    CHECK(p.a.ed.setField(probe, "vdiv", "500m", err));
    NEAR(p.ch("P1").vdiv, 0.5, 1e-12);
    CHECK(p.a.ed.structureRevision() == structure);   // the simulation carries on
    CHECK(!p.a.ed.setField(probe, "vdiv", "lots", err) && !err.empty());
    CHECK(!p.a.ed.setField(probe, "pos", "12", err) && err.find("-8 to 8") != std::string::npos);
    CHECK(p.a.ed.setField(probe, "vdiv", "auto", err) && p.ch("P1").vdiv == 0);
    p.a.ed.stepField(probe, "coupling", 1);
    CHECK(p.ch("P1").coupling == Coupling::AC);
    p.a.ed.stepField(probe, "pos", 3);
    NEAR(p.ch("P1").pos, 0.6, 1e-12);
    p.a.ed.undo();
    NEAR(p.ch("P1").pos, 0, 0);
    CHECK(p.ch("P1").coupling == Coupling::AC);
    CHECK(p.a.ed.doc().parts[static_cast<size_t>(probe)].comp.params.size() == 1);   // defaults are not kept
}

TEST(scope_channel_bar) {   // a box per probe; the dot hides, the menu and the wheel set, the marker drags
    Person p;
    p.a.openExample("schmitt");
    for (int i = 0; i < 40; ++i) p.a.tick(0.03);
    const std::vector<std::string> ids = p.a.ed.probeIds();
    CHECK(ids.size() == 3);
    for (const std::string& id : ids) CHECK(p.button(Act::Channel, id) && p.button(Act::ChannelShow, id));
    const UiLayout l = p.a.layout();
    const Rc box = p.button(Act::Channel, ids[1])->r;
    CHECK(box.y0 > l.plot.y1 && box.y1 <= l.scope.y1);
    // The dot.
    const Rc dot = p.button(Act::ChannelShow, ids[1])->r;
    p.click((dot.x0 + dot.x1) / 2, (dot.y0 + dot.y1) / 2);
    CHECK(!p.ch(ids[1]).shown && p.ch(ids[0]).shown);
    p.click((dot.x0 + dot.x1) / 2, (dot.y0 + dot.y1) / 2);
    CHECK(p.ch(ids[1]).shown);
    // The menu: a right click on the box.
    p.click(box.x0 + 60, (box.y0 + box.y1) / 2, MouseButton::Right);
    CHECK(p.a.ui.menu.open);
    CHECK(p.menu("Invert") && p.ch(ids[1]).invert);
    p.click(box.x0 + 60, (box.y0 + box.y1) / 2, MouseButton::Right);
    CHECK(p.a.ui.menu.open && p.menu("AC coupling") && p.ch(ids[1]).coupling == Coupling::AC);
    p.click(box.x0 + 60, (box.y0 + box.y1) / 2, MouseButton::Right);
    const double vpd = p.vpd(ids[1]);
    CHECK(p.menu("More volts/div"));
    NEAR(p.ch(ids[1]).vdiv, stepVdiv(vpd, 1), 1e-15);
    p.click(box.x0 + 60, (box.y0 + box.y1) / 2, MouseButton::Right);
    CHECK(p.menu("Automatic volts/div") && p.ch(ids[1]).vdiv == 0);
    // The wheel over the box: away from the person makes the trace bigger.
    const double before = p.vpd(ids[1]);
    p.a.wheel(box.x0 + 60, (box.y0 + box.y1) / 2, 1, {});
    NEAR(p.ch(ids[1]).vdiv, stepVdiv(before, -1), 1e-15);
    // The marker of the first trace: dragged two divisions up, then a double click puts it back.
    const float my = p.marker(ids[0]);
    CHECK(my > l.plot.y0 + 2 * l.plot.h() / 8 && my < l.plot.y1);   // room to go up two divisions
    const float div = l.plot.h() / 8;
    p.a.mouseMove(l.plot.x0 + 4, my, {});
    p.a.mouseDown(MouseButton::Left, l.plot.x0 + 4, my, {});
    p.a.mouseMove(l.plot.x0 + 4, my - div, {});
    EQ(p.a.ui.chanDrag, ids[0]);
    p.a.mouseMove(l.plot.x0 + 4, my - 2 * div, {});
    p.a.mouseUp(MouseButton::Left, l.plot.x0 + 4, my - 2 * div, {});
    NEAR(p.ch(ids[0]).pos, 2, 1e-9);
    CHECK(p.a.ui.chanDrag.empty());
    p.a.ed.undo();
    NEAR(p.ch(ids[0]).pos, 0, 0);
    p.a.ed.redo();
    p.a.doubleClick(l.plot.x0 + 4, p.marker(ids[0]), {});
    NEAR(p.ch(ids[0]).pos, 0, 0);
}

TEST(scope_current_probe) {   // a probe with of=R1 shows R1's current in amps; the part's menu places one; a rename follows
    const std::string text = "Melange 2\ntitle t\ndt 1e-05\ndiv 0.001\nprobe P1 0 0 0 of=R1 vdiv=1e-04\nend\n";
    const Schematic s = loadSchematic(text);
    EQ(saveSchematic(s), text);
    EQ(channelOf(s.parts[0]).of, "R1");
    EQ(std::string(unitOf(channelOf(s.parts[0]))), "A");
    Person p;
    p.a.openExample("inverting-amp");   // 1 V at 1 kHz into R1 = 10k at the virtual ground: 100 uA peak
    int r1 = -1;
    for (size_t k = 0; k < p.a.ed.doc().parts.size(); ++k) if (p.a.ed.doc().parts[k].comp.id == "R1") r1 = static_cast<int>(k);
    CHECK(r1 >= 0);
    if (r1 < 0) return;
    const Pt at = p.a.ed.doc().parts[static_cast<size_t>(r1)].pos;
    p.click(p.a.ui.sx(at.x), p.a.ui.sy(at.y), MouseButton::Right);
    CHECK(p.a.ui.menu.open && p.menu("Probe its current on the scope"));
    const std::vector<std::string> ids = p.a.ed.probeIds();
    CHECK(ids.size() == 2);
    if (ids.size() != 2) return;
    const Schematic whole = p.a.ed.whole();
    const Part* probe = findProbe(whole, ids[1]);
    CHECK(probe != nullptr && probe->comp.model == "R1");
    p.a.eng.simulate(p.a.eng.secondsPerDiv() * 25);
    const std::vector<Curve> c = p.a.eng.scope();
    CHECK(c.size() == 2);
    if (c.size() == 2) { NEAR(c[1].m.max, 1e-4, 2e-6); NEAR(c[1].m.min, -1e-4, 2e-6); }
    EQ(traceName(ids[1], p.ch(ids[1])), ids[1] + " I(R1)");
    // The properties: Measures steps and types; a rename of R1 carries the probe along.
    int pi = -1;
    for (size_t k = 0; k < p.a.ed.doc().parts.size(); ++k) if (p.a.ed.doc().parts[k].comp.id == ids[1]) pi = static_cast<int>(k);
    std::string err;
    CHECK(p.a.ed.setField(pi, "of", "Voltage", err) && p.a.ed.doc().parts[static_cast<size_t>(pi)].comp.model.empty());
    CHECK(p.a.ed.setField(pi, "of", "I(r2)", err) && p.a.ed.doc().parts[static_cast<size_t>(pi)].comp.model == "R2");
    CHECK(!p.a.ed.setField(pi, "of", "R9", err) && !err.empty());
    CHECK(p.a.ed.setField(r1, "id", "Rin", err));
    CHECK(p.a.ed.setField(pi, "of", "Rin", err));
    CHECK(p.a.ed.setField(r1, "id", "R1", err) && p.a.ed.doc().parts[static_cast<size_t>(pi)].comp.model == "R1");
    p.a.ed.stepField(pi, "of", 1);
    CHECK(p.a.ed.doc().parts[static_cast<size_t>(pi)].comp.model != "R1");
}
