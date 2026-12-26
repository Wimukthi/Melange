// tests/test_ui_finder.cpp - the part search, the model picker and the waveform editor, used the way a person does.
#include "../src/app/app.h"
#include "../src/app/dialogs.h"
#include "check.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
using namespace ohm;
namespace {
struct Fake : Host {
    std::string text; bool editing = false; Rc at;
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc& r, const std::string& t) override { at = r; text = t; editing = true; }
    void hideEdit() override { editing = false; }
};
struct Person {
    Fake h; App a{h};
    Person() { a.resize(1600, 1000); a.newFile(); }
    void click(float x, float y) { a.mouseMove(x, y, {}); a.mouseDown(MouseButton::Left, x, y, {}); a.mouseUp(MouseButton::Left, x, y, {}); }
    void clickGrid(double x, double y) { click(a.ui.sx(x), a.ui.sy(y)); }
    void twice(double x, double y) { clickGrid(x, y); a.doubleClick(a.ui.sx(x), a.ui.sy(y), {}); a.mouseUp(MouseButton::Left, a.ui.sx(x), a.ui.sy(y), {}); }
    void key(int k, Mods m = {}) { a.key(k, m, false); }
    void type(const char* s) { for (; *s; ++s) { a.key(std::toupper(*s), {}, false); a.character(static_cast<unsigned char>(*s)); } }
    const Part& part(size_t i) { return a.ed.doc().parts.at(i); }
    bool dialog(Act act, const std::string& k = "") { for (const Button& b : sourceGeom(a.ui, a.ed).buttons) if (b.act == act && (k.empty() || b.key == k)) { click((b.r.x0 + b.r.x1) / 2, (b.r.y0 + b.r.y1) / 2); return true; } return false; }
    bool panel(Act act, const std::string& k = "") { for (const Button& b : a.layout().buttons) if (b.act == act && (k.empty() || b.key == k)) { click((b.r.x0 + b.r.x1) / 2, (b.r.y0 + b.r.y1) / 2); return true; } return false; }
};
const Mods ctrl{true, false, false};
std::string first(const std::string& text) { const auto r = finderRows(standardLibrary(), nullptr, text); return r.empty() ? "" : r[0].label; }
}  // namespace

TEST(ui_finder_matches) {
    EQ(first("resistor"), "Resistor");
    EQ(first("2n3904"), "2N3904");
    EQ(first("tl0"), "TL072");
    EQ(first("ground"), "Ground");
    EQ(first("transformer"), findType("K")->title);
    EQ(first("battery"), "BATTERY-AA"); EQ(first("555 timer"), "NE555"); EQ(first("zener 5.1"), "BZX55C5V1");
    CHECK(finderRows(standardLibrary(), nullptr, "zzz").empty());
    const auto npn = finderRows(standardLibrary(), nullptr, "npn 39");   // every word, in any field
    CHECK(!npn.empty() && npn[0].model == "2N3904" && npn[0].type == "NPN");
    bool bulk = false;
    for (const FinderRow& r : finderRows(standardLibrary(), nullptr, "mosfet bulk")) bulk = bulk || r.type == "NMOS4";
    CHECK(bulk);   // the types that are not in the palette
    const size_t all = finderRows(standardLibrary(), nullptr, "  ").size();
    CHECK(all == partTypes().size() - 3 + 6 + standardLibrary().models.size() + standardLibrary().subckts.size());
}

TEST(ui_finder_places) {
    Person p;
    p.key('F', ctrl); p.a.character(6);   // what Windows sends with Ctrl+F
    CHECK(p.a.ui.finder.open && p.a.ui.finder.text.empty());
    p.type("2n39x"); CHECK(p.a.ui.finder.rows.size() == 1 && p.a.ui.finder.rows[0].type == kNewComponentRow && p.a.ui.mode == Mode::Select);   // letters type, they place nothing
    p.key(App::kBackspace); CHECK(p.a.ui.finder.text == "2n39" && p.a.ui.finder.rows.size() == 3);   // and "New component"
    p.key(App::kDown); CHECK(p.a.ui.finder.hot == 1); p.key(App::kDown); p.key(App::kDown); CHECK(p.a.ui.finder.hot == 0);
    p.key(App::kEnter);
    CHECK(!p.a.ui.finder.open && p.a.ui.mode == Mode::Place);
    p.clickGrid(0, 0);
    CHECK(p.part(0).comp.type == "NPN" && p.part(0).comp.model == "2N3904" && p.part(0).comp.get("beta") > 400);
    p.a.ed.undo(); CHECK(p.a.ed.doc().parts.empty()); p.a.ed.redo();   // one undo step
    // '/' opens it too; a double click on a row only chooses it; the subcircuit brings its own definition alone
    p.key(App::kEscape); p.a.character('/');
    p.type("lm358");
    const Rc r = finderGeom(p.a.ui).rows.at(0);
    p.click(r.x0 + 50, r.y0 + 10); p.a.doubleClick(r.x0 + 50, r.y0 + 10, {}); p.a.mouseUp(MouseButton::Left, r.x0 + 50, r.y0 + 10, {});
    CHECK(p.a.ui.mode == Mode::Place && p.a.ed.doc().parts.size() == 1);
    p.clickGrid(10, 0);
    CHECK(p.part(1).comp.subckt == "LM358" && p.a.ed.doc().subckts.size() == 1);
    p.key('U'); p.clickGrid(20, 0); CHECK(p.part(2).comp.subckt == "TL072");   // the palette's is the first again
    // Escape closes it; the drawing works beside it, and has the keys once it is clicked
    p.key(App::kEscape); p.key('F', ctrl); p.key(App::kEscape); CHECK(!p.a.ui.finder.open);
    p.panel(Act::FindPart); CHECK(p.a.ui.finder.open);
    p.key('R'); p.clickGrid(0, 10); CHECK(p.a.ui.finder.open && p.a.ed.doc().parts.size() == 3 && p.a.ui.dialogs.active == Surface::Main);
    p.key('R'); p.clickGrid(0, 10); CHECK(p.a.ui.finder.open && p.a.ed.doc().parts.size() == 4);
}

TEST(ui_model_picker) {
    Person p;
    p.key('N'); p.clickGrid(0, 0); p.key(App::kEscape);
    p.twice(0, 0);
    CHECK(p.a.ui.finder.open && p.a.ui.finder.part == "Q1");
    for (const FinderRow& r : p.a.ui.finder.rows) CHECK(r.model.empty() || standardLibrary().model(r.model)->type == "NPN");
    p.type("bc547"); p.key(App::kEnter);
    CHECK(!p.a.ui.finder.open && p.part(0).comp.model == "BC547B");
    const double beta = p.part(0).comp.get("beta");
    CHECK(p.panel(Act::Field, "model") && p.a.ui.finder.open && !p.h.editing);   // from the properties; the present one highlighted
    CHECK(p.a.ui.finder.rows[static_cast<size_t>(p.a.ui.finder.hot)].model == "BC547B");
    p.type("no model"); p.key(App::kEnter);
    CHECK(p.part(0).comp.model.empty() && p.part(0).comp.get("beta") == beta);
    p.a.ed.undo(); CHECK(p.part(0).comp.model == "BC547B");
}

TEST(ui_wave_editor) {
    Person p;
    p.key('V'); p.clickGrid(0, 0); p.key(App::kEscape);
    p.twice(0, 0);
    CHECK(sourcePart(p.a.ui, p.a.ed) == 0);
    CHECK(p.dialog(Act::PickWave, "Pulse") && p.part(0).comp.get("wave") == 4);
    CHECK(p.dialog(Act::Field, "v2") && p.h.editing);
    const SourceGeom g = sourceGeom(p.a.ui, p.a.ed);
    CHECK(g.box.has(p.h.at.x0, p.h.at.y0) && g.box.has(p.h.at.x1, p.h.at.y1));   // typed in the dialog's row
    p.a.editDone("5"); CHECK(p.part(0).comp.get("v2") == 5 && sourcePart(p.a.ui, p.a.ed) == 0);
    for (const Button& b : g.buttons) if (b.act == Act::Field) CHECK(g.box.has(b.r.x0, b.r.y0) && g.box.has(b.r.x1, b.r.y1) && b.r.x1 < g.plot.x0 - 40);
    p.key('Z', ctrl); CHECK(p.part(0).comp.get("v2") == 1);
    p.key('R'); CHECK(p.a.ui.mode == Mode::Select);   // keys do not reach the sheet
    CHECK(p.dialog(Act::CloseDialog) && sourcePart(p.a.ui, p.a.ed) < 0 && p.a.ed.doc().parts.size() == 1);
    CHECK(p.panel(Act::EditSource) && sourcePart(p.a.ui, p.a.ed) == 0);
    p.key(App::kEnter); CHECK(sourcePart(p.a.ui, p.a.ed) < 0);
    p.a.command(Act::EditSource); p.a.newFile(); CHECK(sourcePart(p.a.ui, p.a.ed) < 0 && !p.a.ui.sourceOpen);
}

TEST(ui_dialogs_together) {   // each in a window of its own, over one coordinate space
    Person p;
    p.key('V'); p.clickGrid(0, 0); p.key(App::kEscape);
    p.a.command(Act::Settings); p.a.command(Act::EditSource); p.a.character('/');
    const auto open = [&](Surface d) { return dialogOpen(p.a.ui, p.a.ed, d); };
    CHECK(open(Surface::Settings) && open(Surface::Source) && !open(Surface::Find));   // the last had the keys: its '/' is not the sheet's
    p.key(App::kEscape); CHECK(open(Surface::Settings) && !open(Surface::Source) && p.a.ui.dialogs.active == Surface::Settings);
    p.a.command(Act::EditSource); p.clickGrid(12, 8);   // nothing selected any more: the waveform editor goes
    p.a.tick(0.01); CHECK(open(Surface::Settings) && !open(Surface::Source) && p.a.ui.dialogs.active == Surface::Main);
    p.a.newFile(); CHECK(open(Surface::Settings));       // the settings do not speak of a part
    for (const Surface d : kDialogs) {
        const Rc box = dialogBox(p.a.ui, d);
        CHECK(surfaceAt(p.a.ui, box.x0, 0) == d && surfaceAt(p.a.ui, box.x1 - 1, 0) == d && !std::string(dialogName(d)).empty());
        if (!open(d)) p.click(box.x0 + 60, 60);          // a click that comes after it closed does nothing
    }
    CHECK(p.a.ed.doc().parts.empty() && open(Surface::Settings));
    // where their windows are is kept; an older line and an unknown one do no harm
    SavedLayout l; l.dialogs[dialogIndex(Surface::Examples)] = { 10, 20, 900, 700 };
    SavedLayout back; CHECK(parseLayout(formatLayout(l), back) && back.dialogs[dialogIndex(Surface::Examples)].x == 10 && back.dialogs[dialogIndex(Surface::Examples)].h == 700);
    CHECK(!back.dialogs[dialogIndex(Surface::Find)].valid());
}

TEST(ui_wave_preview) {
    Wave w; w.type = Wave::Type::Sine; w.amplitude = 2; w.freq = 1000;
    WavePreview s = wavePreview(w);
    NEAR(s.t1, 2e-3, 1e-12); NEAR(s.max, 2, 1e-3); NEAR(s.mean, 0, 1e-6); NEAR(s.rms, std::sqrt(2.0), 1e-3);
    w.type = Wave::Type::Square; w.duty = 0.25; s = wavePreview(w);
    NEAR(s.mean, -1, 1e-3); NEAR(s.rms, 2, 1e-3);
    w = Wave{}; w.type = Wave::Type::Pulse; w.v2 = 10; w.td = 1e-3; w.pw = 1e-7; w.tr = w.tf = 1e-8; w.per = 1e-3; s = wavePreview(w);
    NEAR(s.max, 10, 1e-9); NEAR(s.t1, 3e-3, 1e-12);   // a pulse far narrower than a pixel is there
    w.per = 0; w.td = 0; s = wavePreview(w); CHECK(s.t1 > 0 && s.max == 10);
    w = Wave{}; w.offset = 5; s = wavePreview(w); CHECK(s.min == 5 && s.max == 5); NEAR(s.mean, 5, 1e-9);
    w.type = Wave::Type::Pwl; w.points = { {0, 0} }; s = wavePreview(w); CHECK(s.t1 > 0);   // a single point
    w.points = { {0, 0}, {1, 4} }; w.repeat = true; s = wavePreview(w); NEAR(s.t1, 2, 1e-9); NEAR(s.max, 4, 0.02);
}

TEST(ui_toolbar_fits) {   // with its icons, still inside the smallest window, no two overlapping
    Person p; p.a.resize(900, 600);
    const UiLayout l = p.a.layout(); float last = 0; int n = 0;
    for (const Button& b : l.buttons) if (l.toolbar.has(b.r.x0, b.r.y0)) { CHECK(b.r.x0 >= last && b.r.x1 <= 900); last = b.r.x1; ++n; }
    CHECK(n == 11);   // with Ideal or Real, and Analyze
}

TEST(ui_finder_keeps_up) {   // each letter searches the whole library: no pause may be felt
    Person p;
    p.a.character('/');
    p.type("m");
    double worst = 0;
    for (const char* c = "icrocontroller"; *c != 0; ++c) {
        const auto t = std::chrono::steady_clock::now();
        const char one[2] = { *c, 0 };
        p.type(one);
        worst = std::max(worst, std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count());
    }
    std::printf("  a letter took at most %.1f ms\n", worst * 1e3);
    CHECK_MSG(worst < 0.030, std::to_string(worst));
    CHECK(p.a.ui.finder.rows.size() > 30);
}
