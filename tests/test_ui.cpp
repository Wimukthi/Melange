// tests/test_ui.cpp - uses the program the way a person does: mouse, keyboard, files.  Read-only.
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include "../src/app/app.h"
#include "../src/core/spice.h"
#include "check.h"
using namespace ohm;
namespace {
struct Fake : Host {
    std::string open, saveTo; Answer answer = Answer::Discard; int asked = 0, edits = 0; bool editing = false; std::string text; Rc at;
    std::string askOpen() override { return open; }
    std::string askSaveAs(const std::string&) override { return saveTo; }
    std::string exportTo; std::string askExport(const std::string&) override { return exportTo; }
    Answer askUnsaved(const std::string&) override { ++asked; return answer; }
    void showEdit(const Rc& r, const std::string& t) override { editing = true; ++edits; at = r; text = t; }
    void hideEdit() override { editing = false; }
};
struct Person {
    Fake h; App a{h};
    Person() { a.resize(1600, 1000); }
    void click(float x, float y, Mods m = {}) { a.mouseMove(x, y, m); a.mouseDown(MouseButton::Left, x, y, m); a.mouseUp(MouseButton::Left, x, y, m); }
    void clickGrid(double x, double y, Mods m = {}) { click(a.ui.sx(x), a.ui.sy(y), m); }
    /// Chooses an entry of the open context menu by its label, with the mouse.
    bool choose(const std::string& label) { const MenuGeom g = menuGeom(a.ui); for (size_t i = 0; i < g.rows.size(); ++i) if (a.ui.menu.items[i].label == label) { const Rc r = g.rows[i]; a.mouseMove((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, {}); a.mouseDown(MouseButton::Left, (r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, {}); a.mouseUp(MouseButton::Left, (r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, {}); return true; } return false; }
    void drag(float x0, float y0, float x1, float y1, MouseButton b = MouseButton::Left, Mods m = {}) { a.mouseMove(x0, y0, m); a.mouseDown(b, x0, y0, m); for (int i = 1; i <= 8; ++i) a.mouseMove(x0 + (x1 - x0) * i / 8, y0 + (y1 - y0) * i / 8, m); a.mouseUp(b, x1, y1, m); }
    void key(int k, Mods m = {}) { a.key(k, m, false); a.keyUp(k); }
    bool press(Act act, const std::string& k = "") { for (auto& b : a.layout().buttons) if (b.act == act && (k.empty() || b.key == k)) { click((b.r.x0 + b.r.x1) / 2, (b.r.y0 + b.r.y1) / 2); return true; } return false; }
    const Part* part(const std::string& id) { for (auto& p : a.ed.doc().parts) if (p.comp.id == id) return &p; return nullptr; }
};
const Mods ctrl{true, false, false};
std::string tmp(const char* n) { return (std::filesystem::temp_directory_path() / n).string(); }
}
TEST(ui_start) { Person p; CHECK(!p.a.ed.doc().parts.empty()); CHECK(p.a.eng.running() && p.a.eng.error().empty() && !p.a.ed.dirty()); CHECK(p.a.title().find("Melange") != std::string::npos); const double t = p.a.eng.time(); CHECK(p.a.tick(1 / 60.0)); CHECK(p.a.eng.time() > t); }
TEST(ui_draw_a_circuit) {       // a voltage divider, drawn by hand
    Person p; p.a.newFile(); CHECK(p.a.ed.doc().parts.empty());
    p.key('V'); p.key('R', ctrl); p.clickGrid(0, 0); p.key(App::kEscape); CHECK(p.part("V1") && p.part("V1")->rot == 1);
    p.key('R'); p.clickGrid(6, -2); p.clickGrid(12, -2); p.key(App::kEscape); CHECK(p.part("R1") && p.part("R2") && p.a.ui.mode == Mode::Select);
    p.key('G'); p.clickGrid(0, 2); p.clickGrid(14, -2); p.key('T'); p.clickGrid(9, -2); p.key(App::kEscape);
    p.key('W'); p.clickGrid(0, -2); p.clickGrid(4, -2); p.key(App::kEscape); p.key('W'); p.clickGrid(8, -2); p.clickGrid(10, -2); p.key(App::kEscape); p.key(App::kEscape);
    CHECK(p.a.ed.doc().wires.size() == 2); p.a.command(Act::Restart); EQ(p.a.eng.error(), ""); if (!p.a.eng.running()) p.a.command(Act::Run); for (int i = 0; i < 3; ++i) p.a.tick(0.02);
    const double v = p.a.eng.pinVoltage("V1", 0), m = p.a.eng.pinVoltage("R1", 1); CHECK(std::abs(v) > 0.01); NEAR(m, v / 2, std::abs(v) * 1e-6); CHECK(p.a.ed.dirty());
    for (int i = 0; i < 40; ++i) p.key('Z', ctrl); CHECK(p.a.ed.doc().parts.empty() && !p.a.ed.dirty()); for (int i = 0; i < 40; ++i) p.key('Y', ctrl); CHECK(p.a.ed.doc().parts.size() == 6 && p.a.ed.doc().wires.size() == 2);
}
TEST(ui_wire_ends_at_pins) { Person p; p.a.newFile(); p.key('R'); p.clickGrid(0, 0); p.clickGrid(10, 4); p.key(App::kEscape); p.key('W'); p.clickGrid(2, 0); p.clickGrid(8, 4); CHECK(p.a.ed.doc().wires.size() == 2); CHECK(!p.a.ui.wireStarted); CHECK(p.a.ui.mode == Mode::Wire);       // a pin ends the wire, the tool stays
    p.clickGrid(0, 10); CHECK(p.a.ui.wireStarted); p.clickGrid(5, 12); CHECK(p.a.ui.wireStarted && p.a.ui.wireStart == (Pt{5, 12})); p.key(App::kEscape); CHECK(!p.a.ui.wireStarted && p.a.ui.mode == Mode::Wire); p.key(App::kEscape); CHECK(p.a.ui.mode == Mode::Select); }
TEST(ui_move_select_rotate) {
    Person p; p.a.newFile(); p.key('R'); p.clickGrid(0, 0); p.clickGrid(8, 0); p.key(App::kEscape); auto& u = p.a.ui;
    p.drag(u.sx(0), u.sy(0), u.sx(3), u.sy(2)); CHECK(p.part("R1")->pos == (Pt{3, 2})); p.key('Z', ctrl); CHECK(p.part("R1")->pos == (Pt{0, 0}));
    p.drag(u.sx(-5), u.sy(-4), u.sx(12), u.sy(4)); CHECK(p.a.ed.selectedParts().size() == 2); p.key(App::kRight); CHECK(p.part("R1")->pos == (Pt{1, 0}) && p.part("R2")->pos == (Pt{9, 0})); p.clickGrid(4, 9); CHECK(p.a.ed.selectedParts().empty());
    p.clickGrid(1, 0); p.clickGrid(9, 0, ctrl); CHECK(p.a.ed.selectedParts().size() == 2); p.clickGrid(1, 0); CHECK(p.a.ed.selectedParts().size() == 1); p.key('R', ctrl); CHECK(p.part("R1")->rot == 1); p.a.mouseMove(u.sx(1), u.sy(0), {}); p.a.mouseDown(MouseButton::Right, u.sx(1), u.sy(0), {}); p.a.mouseUp(MouseButton::Right, u.sx(1), u.sy(0), {}); CHECK(p.a.ui.menu.open && p.choose("Rotate") && p.part("R1")->rot == 2);
    p.a.mouseDown(MouseButton::Left, u.sx(1), u.sy(0), {}); p.a.mouseMove(u.sx(5), u.sy(5), {}); p.key(App::kEscape); CHECK(p.part("R1")->pos == (Pt{1, 0})); p.a.mouseUp(MouseButton::Left, u.sx(5), u.sy(5), {}); CHECK(p.part("R1")->pos == (Pt{1, 0}));
    p.a.mouseDown(MouseButton::Left, u.sx(1), u.sy(0), {}); p.a.mouseMove(u.sx(5), u.sy(5), {}); p.a.captureLost(); CHECK(p.part("R1")->pos == (Pt{1, 0})); p.key(App::kDelete); CHECK(!p.part("R1") && p.part("R2"));
}
TEST(ui_everything_explains_itself) {   // every button has a tip; Tab goes from box to box; examples of every kind read
    Person p;
    for (Tab tab : { Tab::Scope, Tab::Bode, Tab::Results, Tab::Messages }) { p.a.ui.tab = tab; for (auto& b : p.a.layout().buttons) CHECK_MSG(!b.tip.empty(), b.label); }
    p.a.ui.tab = Tab::Scope;
    for (const Part& q : p.a.ed.doc().parts) for (const Field& f : p.a.ed.fields(static_cast<int>(&q - p.a.ed.doc().parts.data()))) {
        const EditHelp h = fieldHelp(f, q.comp.type, p.a.ed.doc()); CHECK_MSG(!h.hint.empty(), f.key);
        if (!f.unit.empty()) for (const auto& x : h.examples) { double v = 0; CHECK_MSG(parseValue(x.text, v), x.text); }
    }
    const Vec at{ static_cast<double>(p.part("R1")->pos.x), static_cast<double>(p.part("R1")->pos.y) };
    p.clickGrid(at.x, at.y); CHECK(p.press(Act::Field, "value") && p.a.ui.editKey == "value");
    p.a.editTab("47k", 1); CHECK(p.a.ui.editKey == "id" && p.h.editing); NEAR(p.part("R1")->comp.get("value"), 47e3, 1e-6);
    p.a.editTab("R1", -1); CHECK(p.a.ui.editKey == "value");
    p.a.editDone("nonsense", true); CHECK(p.h.editing && !p.a.ui.edit.error.empty()); p.a.editDone("nonsense"); CHECK(!p.h.editing);
}
TEST(ui_view) {
    Person p; for (int i = 0; i < 10; ++i) p.a.tick(0.02); auto& u = p.a.ui; const Vec g = u.toGrid(700, 300); const double z = u.zoom; p.a.wheel(700, 300, 2, {}); CHECK(u.zoom > z); NEAR(u.toGrid(700, 300).x, g.x, 1e-3); NEAR(u.toGrid(700, 300).y, g.y, 1e-3); for (int i = 0; i < 100; ++i) p.a.wheel(700, 300, 1, {}); CHECK(u.zoom <= 80); for (int i = 0; i < 200; ++i) p.a.wheel(700, 300, -1, {}); CHECK(u.zoom >= 4); p.key('F'); NEAR(u.zoom, z, 1e-6);
    const double ox = u.originX; p.drag(600, 300, 650, 320, MouseButton::Middle); NEAR(u.originX, ox + 50, 0.01); const bool paused = u.scopePaused; p.a.key(App::kSpace, {}, false); p.drag(600, 300, 650, 320, MouseButton::Left, {false, false, true}); p.a.keyUp(App::kSpace); NEAR(u.originX, ox + 100, 0.01); CHECK(u.scopePaused == paused); CHECK(!p.a.ed.dirty()); p.key(App::kSpace); CHECK(u.scopePaused != paused); CHECK(!u.frozen.empty()); p.key(App::kSpace); CHECK(u.scopePaused == paused);
    const Rc c = p.a.layout().canvas; for (auto& b : p.a.layout().buttons) if (b.act == Act::Splitter) { const float x = (b.r.x0 + b.r.x1) / 2, y = (b.r.y0 + b.r.y1) / 2; p.drag(x, y, x, y - 100); break; } NEAR(p.a.layout().canvas.y1, c.y1 - 100, 2); p.a.resize(900, 600); CHECK(p.a.layout().canvas.h() > 30); p.a.resize(0, 0); p.a.tick(0.01); p.a.resize(1600, 1000);
}
TEST(ui_properties) {
    Person p; p.a.openExample("rc-charge"); const Part* r = p.part("R1"); CHECK(r); p.clickGrid(r->pos.x, r->pos.y); CHECK(p.a.ed.selectedParts().size() == 1); for (int i = 0; i < 10; ++i) p.a.tick(0.02); const double t = p.a.eng.time(); CHECK(t > 0);
    CHECK(p.press(Act::Field, "value")); CHECK(p.h.editing); CHECK(p.h.text.find('1') != std::string::npos); CHECK(p.h.at.w() > 30 && p.h.at.x0 >= p.a.layout().props.x0); p.a.editDone("4k7"); CHECK(!p.h.editing); NEAR(p.part("R1")->comp.get("value"), 4700, 1e-6); CHECK(p.a.eng.time() >= t);      // the run carries on
    p.press(Act::Field, "value"); p.a.editDone("rubbish"); CHECK(p.a.ui.messageIsError && !p.a.ui.message.empty()); NEAR(p.part("R1")->comp.get("value"), 4700, 1e-6); p.press(Act::Field, "value"); p.a.editCancelled(); CHECK(!p.h.editing); NEAR(p.part("R1")->comp.get("value"), 4700, 1e-6);
    for (auto& b : p.a.layout().buttons) if (b.act == Act::Field && b.key == "value") { p.a.wheel((b.r.x0 + b.r.x1) / 2, (b.r.y0 + b.r.y1) / 2, 1, {}); break; } NEAR(p.part("R1")->comp.get("value"), 5600, 1e-6); const int n = p.h.edits; const Part* v = p.part("V1"); p.clickGrid(v->pos.x, v->pos.y); const auto w = v->comp.wave().type; p.press(Act::Field, "wave"); CHECK(p.part("V1")->comp.wave().type != w); CHECK(p.h.edits == n);
    p.clickGrid(p.part("R1")->pos.x, p.part("R1")->pos.y); p.press(Act::Field, "value"); CHECK(p.h.editing); p.clickGrid(p.part("C1")->pos.x, p.part("C1")->pos.y); CHECK(!p.h.editing);     // a click elsewhere closes the box
}
TEST(ui_scope_and_bode) { Person p; p.a.openExample("sallen-key"); const double s = p.a.eng.secondsPerDiv(); p.press(Act::Slower); NEAR(p.a.eng.secondsPerDiv() / s, 2.5, 0.6); p.press(Act::Faster); NEAR(p.a.eng.secondsPerDiv(), s, s * 1e-9); for (int i = 0; i < 60; ++i) p.press(Act::Faster); CHECK(p.a.eng.secondsPerDiv() >= 0.99e-7); for (int i = 0; i < 60; ++i) p.press(Act::Slower); CHECK(p.a.eng.secondsPerDiv() <= 1.01);
    p.press(Act::TabBode); p.a.waitForJobs(); CHECK(p.a.ui.tab == Tab::Bode && p.a.bode.freqs.size() == 200 && !p.a.bode.computing); const auto old = p.a.bode.db; p.clickGrid(p.part("R1")->pos.x, p.part("R1")->pos.y); p.press(Act::Field, "value"); p.a.editDone("100k"); p.a.waitForJobs(); CHECK(p.a.bode.db != old); p.press(Act::TabScope); CHECK(p.a.ui.tab == Tab::Scope); }
TEST(ui_switch) { Person p; p.a.newFile(); p.key('S'); p.clickGrid(0, 0); p.key(App::kEscape); const bool c = p.part("S1")->comp.get("closed") != 0; const float x = p.a.ui.sx(0), y = p.a.ui.sy(0); p.click(x, y); p.a.doubleClick(x, y, {}); p.a.mouseUp(MouseButton::Left, x, y, {}); CHECK((p.part("S1")->comp.get("closed") != 0) != c); }
TEST(ui_files) {
    Person p; const std::string f = tmp("melange \xC3\xBC test.ohm"), bad = tmp("melange-bad.ohm"); p.a.openExample("buck"); CHECK(!p.a.ed.dirty()); const std::string text = saveSchematic(p.a.ed.doc()); p.clickGrid(p.part("R1")->pos.x, p.part("R1")->pos.y); p.key(App::kDelete); CHECK(p.a.ed.dirty()); const std::string changed = saveSchematic(p.a.ed.doc()); CHECK(changed != text);
    p.h.answer = Host::Answer::Cancel; p.key('N', ctrl); CHECK(p.h.asked == 1 && saveSchematic(p.a.ed.doc()) == changed); CHECK(!p.a.mayClose()); p.h.saveTo = ""; CHECK(!p.a.save()); p.h.answer = Host::Answer::Save; CHECK(!p.a.mayClose()); CHECK(p.a.ed.dirty()); p.h.saveTo = f; p.key('S', ctrl); CHECK(!p.a.ed.dirty()); CHECK(p.a.title().find("test.ohm") != std::string::npos); p.h.asked = 0; p.h.saveTo = "";
    p.key('N', ctrl); CHECK(p.h.asked == 0 && p.a.ed.doc().parts.empty()); p.h.open = f; p.key('O', ctrl); EQ(saveSchematic(p.a.ed.doc()), changed); CHECK(!p.a.ed.dirty() && p.a.eng.running()); CHECK(p.a.save());
    std::ofstream(std::filesystem::path(bad)) << "this is not a circuit"; CHECK(!p.a.load(bad)); CHECK(p.a.ui.messageIsError); EQ(saveSchematic(p.a.ed.doc()), changed); CHECK(!p.a.load(tmp("melange-missing.ohm"))); CHECK(p.a.title().find("test.ohm") != std::string::npos); p.a.openExample("nope"); EQ(saveSchematic(p.a.ed.doc()), changed);
    p.h.saveTo = tmp("no-such-folder-ohm/x.ohm"); CHECK(!p.a.saveAs()); CHECK(p.a.ui.messageIsError); CHECK(p.a.title().find("test.ohm") != std::string::npos); std::error_code ec; std::filesystem::remove(std::filesystem::path(std::u8string(f.begin(), f.end())), ec); std::filesystem::remove(bad, ec);
}
TEST(ui_errors_stay_alive) { Person p; p.a.newFile(); p.a.tick(0.02); p.key('R'); p.clickGrid(0, 0); p.a.tick(0.02); CHECK(!p.a.ui.messageIsError || !p.a.ui.message.empty()); p.key('G'); p.clickGrid(-2, 0); p.a.tick(0.02); EQ(p.a.eng.error(), ""); CHECK(!p.a.ui.messageIsError); }
TEST(ui_monkey) {               // random input must never crash, hang, draw diagonals or lose the undo history
    for (unsigned seed = 1; seed <= 6; ++seed) { Person p; std::mt19937 r(seed); auto n = [&](int k) { return (int) (r() % (unsigned) k); }; std::vector<std::string> ex; for (auto& e : examples()) ex.push_back(e.key);
        for (int i = 0; i < 4000; ++i) { const float x = (float) n(1600), y = (float) n(1000); Mods m{n(6) == 0, n(6) == 0, n(20) == 0}; const auto b = (MouseButton) (n(8) ? 0 : n(3)); p.h.answer = (Host::Answer) n(3);
            switch (n(14)) { case 0: case 1: case 2: p.a.mouseDown(b, x, y, m); break; case 3: case 4: case 5: p.a.mouseMove(x, y, m); break; case 6: case 7: p.a.mouseUp(b, x, y, m); break; case 8: p.a.wheel(x, y, n(7) - 3, m); break; case 9: p.a.key('A' + n(26), m, n(2)); break; case 10: p.a.key(std::vector<int>{27, 13, 32, 127, 256, 257, 258, 259, 260, 261, 262}[n(11)], m, false); break;
                case 11: if (p.h.editing) p.a.editDone(n(2) ? "10k" : "?"); else p.a.keyUp(32); break; case 12: if (n(60) == 0) p.a.openExample(ex[n((int) ex.size())]); else if (n(9) == 0) p.a.doubleClick(x, y, m); else if (n(9) == 0) p.a.captureLost(); break; case 13: if (n(3) == 0) { p.a.character(n(2) ? 'a' + n(26) : '/'); break; } [[fallthrough]]; default: if (n(8) == 0) p.a.tick(0.016); else p.a.mouseLeave(); } 
            if (i % 50 == 0) for (auto& w : p.a.ed.doc().wires) if (w.a.x != w.b.x && w.a.y != w.b.y) { CHECK_MSG(false, "a diagonal wire, seed " + std::to_string(seed) + " step " + std::to_string(i)); return; } }
        p.a.captureLost(); const std::string now = saveSchematic(p.a.ed.doc()); int u = 0; while (p.a.ed.canUndo() && u < 500) { p.a.ed.undo(); ++u; } while (p.a.ed.canRedo()) p.a.ed.redo(); EQ(saveSchematic(p.a.ed.doc()), now); }
}
TEST(ui_review_findings) {
    { Person p; p.a.openExample("rc-charge"); p.clickGrid(p.part("R1")->pos.x, p.part("R1")->pos.y); for (int i = 0; i < 20; ++i) p.a.tick(0.02); const double t = p.a.eng.time(); auto ratio = [&] { return std::abs((p.a.eng.pinVoltage("R1", 0) - p.a.eng.pinVoltage("R1", 1)) / p.a.eng.current("R1")); };
      p.press(Act::Field, "value"); p.a.editDone("4k7"); p.a.tick(0.02); NEAR(ratio(), 4700, 1); p.press(Act::Field, "value"); p.a.editDone("1k"); p.a.tick(0.02); NEAR(ratio(), 1000, 1);       // there and back again
      p.key('Z', ctrl); p.a.tick(0.02); NEAR(ratio(), 4700, 1); CHECK(p.a.eng.time() > t); p.key('Y', ctrl); p.a.tick(0.02); NEAR(ratio(), 1000, 1); CHECK(p.a.eng.time() > t); }          // undo of a value does not restart
    { Person p; p.a.command(Act::Run); CHECK(!p.a.eng.running()); p.key('R'); p.clickGrid(0, 20); CHECK(!p.a.eng.running()); p.a.command(Act::Run); CHECK(p.a.eng.running()); }                  // stopped stays stopped
    { Person p; p.a.newFile(); CHECK(p.a.ui.message.empty()); p.a.tick(0.02); CHECK(p.a.ui.message.empty()); p.key('R'); p.clickGrid(0, 0); p.key(App::kEscape); p.clickGrid(0, 0); p.key('C', ctrl); p.a.mouseMove(p.a.ui.sx(7), p.a.ui.sy(5), {}); p.key('V', ctrl); CHECK(p.part("R2") && p.part("R2")->pos == (Pt{7, 5}));
      p.clickGrid(0, 0); p.clickGrid(7, 5, ctrl); CHECK(p.a.ed.selectedParts().size() == 2); p.clickGrid(7, 5, ctrl); CHECK(p.a.ed.selectedParts().size() == 1); p.key(App::kEscape); CHECK(p.a.ed.selectedParts().empty());
      auto& u = p.a.ui; p.a.mouseDown(MouseButton::Left, u.sx(0), u.sy(0), {}); p.a.mouseMove(u.sx(2), u.sy(2), {}); p.a.mouseDown(MouseButton::Right, u.sx(2), u.sy(2), {}); p.a.mouseUp(MouseButton::Right, u.sx(2), u.sy(2), {}); p.a.mouseMove(u.sx(3), u.sy(3), {}); p.a.mouseUp(MouseButton::Left, u.sx(3), u.sy(3), {}); CHECK(p.part("R1")->pos == (Pt{3, 3}) && p.part("R1")->rot == 0); p.key('Z', ctrl); CHECK(p.part("R1")->pos == (Pt{0, 0}));
      p.key('C'); const size_t n = p.a.ed.doc().parts.size(); p.a.key(App::kSpace, {}, false); p.drag(700, 300, 750, 300, MouseButton::Left, {false, false, true}); p.a.keyUp(App::kSpace); CHECK(p.a.ed.doc().parts.size() == n); CHECK(!u.scopePaused); p.a.doubleClick(u.sx(-6), u.sy(-6), {}); p.a.mouseUp(MouseButton::Left, u.sx(-6), u.sy(-6), {}); CHECK(p.a.ed.doc().parts.size() == n + 1);
      p.key('W'); const size_t w = p.a.ed.doc().wires.size(); p.drag(u.sx(-3), u.sy(8), u.sx(4), u.sy(8)); CHECK(p.a.ed.doc().wires.size() == w + 1); p.a.keyUp(App::kSpace); CHECK(!u.scopePaused); }
    { Person p; const double s = p.a.eng.secondsPerDiv(); for (auto& b : p.a.layout().buttons) if (b.act == Act::Slower) { const float x = b.r.x0 + 5, y = b.r.y0 + 5; p.click(x, y); p.a.doubleClick(x, y, {}); p.a.mouseUp(MouseButton::Left, x, y, {}); break; } CHECK(p.a.eng.secondsPerDiv() > s * 3.9); const Rc r = p.a.layout().plot; const double q = p.a.eng.secondsPerDiv(); for (int i = 0; i < 4; ++i) p.a.wheel(r.x0 + 50, r.y0 + 50, 0.25, {}); CHECK(p.a.eng.secondsPerDiv() < q * 0.6 && p.a.eng.secondsPerDiv() > q * 0.3); }
}

TEST(ui_export_netlist) {   // File > Export: the open circuit as a deck that reads back; cancelled writes nothing
    Person p; p.h.exportTo = tmp("melange_export.cir"); std::filesystem::remove(p.h.exportTo);
    CHECK(p.a.exportNetlist()); std::stringstream t; { std::ifstream in(p.h.exportTo, std::ios::binary); t << in.rdbuf(); }
    const SpiceDeck d = readSpice(t.str()); const size_t n = buildNetlist(p.a.ed.doc()).circuit.components.size();
    CHECK(n > 0 && d.circuit.components.size() == n && d.analyses.size() == 1 && d.analyses[0].uic);
    CHECK(p.a.ui.message.find("Exported") == 0 && !p.a.ui.messageIsError); std::filesystem::remove(p.h.exportTo);
    p.h.exportTo.clear(); CHECK(!p.a.exportNetlist());
}

TEST(ui_power_mosfet) {   // an NMOS takes a power MOSFET's model and becomes one; a level-1 model turns it back
    Person p; p.a.newFile(); p.key('M'); p.clickGrid(0, 0); p.key(App::kEscape); std::string e;
    CHECK(p.part("M1") && p.part("M1")->comp.type == "NMOS");
    const int k = 0; CHECK(p.a.ed.setField(k, "model", "IRF540N", e)); EQ(e, "");
    EQ(p.part("M1")->comp.type, "NVDMOS"); EQ(p.part("M1")->comp.model, "IRF540N"); NEAR(p.part("M1")->comp.get("bv"), 110, 1e-9);
    CHECK(!p.a.ed.setField(k, "model", "IRF9540N", e)); CHECK(!e.empty()); EQ(p.part("M1")->comp.type, "NVDMOS");   // a P-channel one does not fit
    p.a.ed.undo(); EQ(p.part("M1")->comp.type, "NMOS");
}
