// tests/test_ui_explorer.cpp - the parts explorer, used the way a person does.
#include "../src/app/app.h"
#include "../src/app/app_internal.h"
#include "../src/app/dialogs.h"
#include "../src/app/explorer.h"
#include "check.h"
#include <algorithm>
#include <cctype>
#include <set>
using namespace ohm;
namespace {
struct Fake : Host {
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc&, const std::string&) override {}
    void hideEdit() override {}
};
struct Person {
    Fake h; App a{h};
    Person() { a.resize(1600, 1000); a.newFile(); }
    void click(float x, float y) { a.mouseMove(x, y, {}); a.mouseDown(MouseButton::Left, x, y, {}); a.mouseUp(MouseButton::Left, x, y, {}); }
    void click(const Rc& r) { click(r.x0 + 12, (r.y0 + r.y1) / 2); }
    void clickGrid(double x, double y) { click(a.ui.sx(x), a.ui.sy(y)); }
    void key(int k, Mods m = {}) { a.key(k, m, false); }
    void type(const char* s) { for (; *s; ++s) { a.key(std::toupper(*s), {}, false); a.character(static_cast<unsigned char>(*s)); } }
    Explorer& x() { return a.ui.explorer; }
    ExplorerGeom g() { return explorerGeom(a.ui, a.ed); }
    std::string hot() { return x().hot < 0 ? "" : x().found[static_cast<size_t>(x().hot)].part.label; }
    bool area(const std::string& group, const std::string& section = "") {
        for (size_t k = 0; k < x().areas.size(); ++k)
            if (x().areas[k].group == group && x().areas[k].section == section) return FrameDesk::explorerArea(a, static_cast<int>(k)), true;
        return false;
    }
};
const Mods ctrl{true, false, false};
bool has(const std::vector<ExplorerRow>& rows, const std::string& name) { return std::any_of(rows.begin(), rows.end(), [&](const ExplorerRow& r) { return r.part.label == name; }); }
}  // namespace

TEST(explorer_figures) {
    const auto f = figuresIn("NPN transistor, 40 V 0.2 A 300 MHz, 13 V/us, 28 mohm, 3 to 40 V in, 10 VA, 2N3904");
    CHECK(f.size() == 6);
    NEAR(f[0].first, 40, 1e-9); EQ(f[0].second, "V"); NEAR(f[1].first, 0.2, 1e-9); NEAR(f[2].first, 300e6, 1); NEAR(f[3].first, 28e-3, 1e-9); EQ(f[3].second, "ohm"); NEAR(f[4].first, 40, 1e-9); EQ(f[5].second, "VA");
}

TEST(explorer_places) {   // the headings of a library file, and nothing from inside a definition
    const Library l = readLibrary("* --- First: words\n* A diode\n.model D1X D(IS=1f)\n.subckt AA a b\n.model D9X D(IS=1f)\nR1 a b 1\n.ends\n* === Group\n* one\n.model D2X D(IS=1f)\n* --- Two\n.model D3X D(IS=1f)\n");
    CHECK(l.place("d1x").section == "First" && l.place("aa").section == "First" && l.place("D9X").section.empty() && l.place("d2x").group == "Group" && l.place("d2x").section.empty());
    CHECK(l.place("D3X").group == "Group" && l.place("D3X").section == "Two" && l.note("D1X") == "A diode" && l.note("d2x") == "one");
    for (const LibraryModel& m : standardLibrary().models) CHECK_MSG(!standardLibrary().place(m.name).group.empty(), m.name);
    for (const Subcircuit& s : standardLibrary().subckts) CHECK_MSG(!standardLibrary().place(s.name).group.empty() && !standardLibrary().place(s.name).own, s.name);
    EQ(standardLibrary().place("LM3886").group, "Op-amps");
}

TEST(explorer_finds) {
    const Library& lib = standardLibrary();
    const std::vector<ExplorerRow> all = explorerFind(lib, "");
    CHECK(all.size() == partTypes().size() - 4 + 5 + lib.models.size() + lib.subckts.size());   // the search's, without "New sheet" and "Subcircuit"
    CHECK(has(explorerFind(lib, "npn >60V"), "BD139") && !has(explorerFind(lib, "npn >60V"), "2N3904") && has(explorerFind(lib, "npn <=40V"), "2N3904"));
    for (const ExplorerRow& r : explorerFind(lib, "mosfet <30mohm")) CHECK_MSG(r.part.detail.find("ohm") != std::string::npos, r.part.label);
    CHECK(has(explorerFind(lib, "regulator 5V"), "LM7805") && !has(explorerFind(lib, "regulator 5V"), "LM7812"));
    CHECK(explorerFind(lib, "npn >").size() == explorerFind(lib, "npn").size() && explorerFind(lib, "npn >6").size() == explorerFind(lib, "npn").size());   // still typing
    Explorer x; explorerLook(x, lib);
    int sum = 0; std::set<std::string> groups;
    for (const ExplorerArea& a : x.areas) { CHECK(a.section.empty() && groups.insert(a.group).second); if (!a.group.empty()) sum += a.count; }
    CHECK(x.areas[0].count == static_cast<int>(all.size()) && sum == x.areas[0].count && groups.count(kBasicParts) && groups.count("Diodes") && !groups.count("Other"));
    x.group = "Diodes"; explorerLook(x, lib); sum = 0; int whole = 0;
    for (const ExplorerArea& a : x.areas) if (a.group == "Diodes") (a.section.empty() ? whole : sum) += a.count;
    CHECK(whole > 50 && sum == whole && static_cast<int>(x.found.size()) == whole);
}

TEST(explorer_places_parts) {
    Person p;
    p.key('L', ctrl); CHECK(p.x().open && p.a.ui.dialogs.active == Surface::Explorer);
    p.type("2n3904"); EQ(p.hot(), "2N3904"); CHECK(p.a.ui.mode == Mode::Select);
    p.key(App::kEnter);
    CHECK(p.x().open && p.a.ui.mode == Mode::Place && p.a.ui.dialogs.active == Surface::Main && p.a.ui.dialogs.toMain);   // the window stays
    p.clickGrid(0, 0); CHECK(p.a.ed.doc().parts.size() == 1 && p.a.ed.doc().parts[0].comp.model == "2N3904");
    p.key(App::kEscape); CHECK(p.x().open);   // it ends the placing
    // Another model for the marked transistor
    p.a.ed.selectPart(0);
    p.key('L', ctrl); p.key(App::kBackspace, ctrl); p.type("bc547b");
    EQ(p.hot(), "BC547B"); CHECK(p.g().use.w() > 0);
    p.click(p.g().use); EQ(p.a.ed.doc().parts[0].comp.model, "BC547B");
    p.key(App::kBackspace, ctrl); p.type("lm358"); CHECK(p.g().use.w() <= 0);   // not for a transistor
    // A double click on a row places it; a chip brings its definition
    const Rc row = p.g().rows.at(0);
    p.click(row); p.a.doubleClick(row.x0 + 12, row.y0 + 5, {}); p.a.mouseUp(MouseButton::Left, row.x0 + 12, row.y0 + 5, {});
    CHECK(p.a.ui.mode == Mode::Place); p.clickGrid(12, 0); CHECK(p.a.ed.doc().parts.back().comp.subckt == "LM358");
    p.key(App::kEscape); p.key('L', ctrl); p.key(App::kEscape); CHECK(!p.x().open);
    p.key('L', ctrl); EQ(p.x().text, "lm358");   // as it was left
}

TEST(explorer_areas_and_order) {
    Person p;
    p.key('L', ctrl);
    CHECK(p.area("MOSFETs") && p.area("MOSFETs", "P-channel") && !p.area("Diodes", "Switching"));   // only the chosen group is unfolded
    for (const ExplorerRow& r : p.x().found) CHECK(r.section == "P-channel" && r.part.type == "PVDMOS");
    p.area("Bipolar transistors");
    p.click(p.g().columns[1]); double last = 0;   // by voltage: up, then down, those without always last
    for (const ExplorerRow& r : p.x().found) if (r.volts > 0) { CHECK(r.volts >= last); last = r.volts; }
    p.click(p.g().columns[1]); CHECK(p.x().sort == -2 && p.x().found[0].volts == last);
    p.click(p.g().columns[1]); CHECK(p.x().sort == 0);
    p.key(App::kTab); CHECK(p.x().section == "Small signal, NPN");
    for (int k = 0; k < 200; ++k) p.key(App::kDown);
    CHECK(p.x().hot == static_cast<int>(p.x().found.size()) - 1 && p.x().hot < p.g().top + p.g().room);
    p.type("filter"); CHECK(p.x().group.empty());   // a search is over all parts
    p.key(App::kBackspace, ctrl); p.a.wheel(p.g().table.x0 + 9, 300, -5, {}); CHECK(p.g().top == 15);
    // From the part search, with what is typed there
    p.a.character('/'); p.key(App::kEscape); p.a.ui.dialogs.active = Surface::Main; p.a.character('/'); p.type("zener");
    p.click(finderGeom(p.a.ui).browse); CHECK(!p.a.ui.finder.open && p.x().open && p.x().text == "zener");
}

TEST(explorer_layout) {   // at any size nothing lies outside or over something else; every part has its facts
    Person p; p.key('L', ctrl);
    p.type("ne555"); CHECK(!p.x().uses.empty());
    for (const auto& [w, h] : { std::pair{ 980.0f, 480.0f }, { 1240.0f, 780.0f }, { 2500.0f, 1300.0f } }) {
        p.a.resizeSurface(Surface::Explorer, w, h);
        const ExplorerGeom g = p.g();
        CHECK(g.list.x1 < g.table.x0 && g.table.x1 < g.side.x0 && g.columns[3].w() > 100 && g.place.y1 <= g.foot.y0 && g.picture.y1 < g.uses.front().y0 && g.uses.back().y1 <= g.place.y0);
        for (const Rc& r : g.areas) CHECK(r.y1 <= g.foot.y0);
        for (const Rc& r : g.rows) CHECK(r.y1 <= g.foot.y0);
    }
    const Library& lib = standardLibrary();
    for (const ExplorerRow& r : explorerFind(lib, "")) {
        const ExplorerFacts f = explorerFacts(lib, r);
        CHECK_MSG(!f.title.empty() && !f.about.empty() && (r.part.what != Part::Type::Component || r.part.type == "K" || !f.pins.empty()), r.part.label);
    }
}

TEST(explorer_documented_searches) {   // the table of docs/parts.md
    for (const char* t : { "npn >60V", "mosfet <30mohm logic", "schottky >40V >3A", "op-amp >10MHz audio", "regulator 5V >1A" }) {
        const size_t n = explorerFind(standardLibrary(), t).size();
        CHECK_MSG(n > 0 && n < 60, std::string(t) + ": " + std::to_string(n));
    }
}
