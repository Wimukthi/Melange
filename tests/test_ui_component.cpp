// tests/test_ui_component.cpp - the component editor used the way a person does: paste, name, move pins, save, place;
// a part of the library made one's own; what goes wrong is said.
#include "../src/app/app.h"
#include "../src/app/component_geom.h"
#include "../src/app/own_component.h"
#include "check.h"
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
using namespace ohm;
namespace {
const char kChip[] = "* Follower\n.SUBCKT FOLLOW IN GND OUT\nE1 x GND IN GND 1\nR1 x OUT 10\nR2 IN GND 1Meg\n.ENDS\n";
struct Fake : Host {
    std::string clip, example = kChip, refuse, text; bool editing = false, many = false;
    std::map<std::string, std::string> files;   // the person's Libraries folder
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc&, const std::string& t) override { text = t; editing = true; }
    void showText(const Rc&, const std::string& t) override { text = t; editing = many = true; }
    void hideEdit() override { editing = many = false; }
    std::string modelText(ModelFrom from, const std::string& name) override { return from == ModelFrom::Own ? (files.count(name) ? files[name] : "") : from == ModelFrom::Clipboard ? clip : from == ModelFrom::Example ? example : ""; }
    std::string saveComponent(const std::string& name, const std::string& t) override;
};
struct Person {
    Fake h; App a{h}; Library was = standardLibrary();
    Person() { me = this; a.resize(1600, 1000); a.newFile(); }
    ~Person() { setStandardLibrary(was); me = nullptr; }
    static inline Person* me = nullptr;
    void click(float x, float y) { a.mouseMove(x, y, {}); a.mouseDown(MouseButton::Left, x, y, {}); a.mouseUp(MouseButton::Left, x, y, {}); }
    void key(int k, Mods m = {}) { a.key(k, m, false); }
    void type(const char* s) { for (; *s; ++s) { a.key(std::toupper(*s), {}, false); a.character(static_cast<unsigned char>(*s)); } }
    bool form(const std::string& k) { for (const Button& b : componentGeom(a.ui).buttons) if (b.key == k) { click((b.r.x0 + b.r.x1) / 2, (b.r.y0 + b.r.y1) / 2); return true; } return false; }
    void write(const std::string& k, const std::string& t) { CHECK_MSG(form(k) && h.editing, k); a.editDone(t, false); }
    void edit(double x, double y) {   // a right click on the part there, then the menu's entry
        const float px = a.ui.sx(x), py = a.ui.sy(y);
        a.mouseMove(px, py, {}); a.mouseDown(MouseButton::Right, px, py, {}); a.mouseUp(MouseButton::Right, px, py, {});
        const MenuGeom g = menuGeom(a.ui);
        for (size_t i = 0; i < a.ui.menu.items.size(); ++i) if (a.ui.menu.items[i].cmd == "component") { click((g.rows[i].x0 + g.rows[i].x1) / 2, (g.rows[i].y0 + g.rows[i].y1) / 2); return; }
        CHECK_MSG(false, "no entry in the menu");
    }
    ComponentForm& f() { return a.ui.component; }
};
std::string Fake::saveComponent(const std::string& name, const std::string& t) {
    if (!refuse.empty()) return refuse;
    files[name] = t;
    Library lib = Person::me->was;   // as the window does: everything read again, the person's own last
    for (const auto& [n, text2] : files) { const Library own = readLibrary(text2); for (const auto& s : own.subckts) { std::erase_if(lib.subckts, [&](const Subcircuit& o) { return o.name == s.name; }); lib.subckts.push_back(s); } for (const auto& m : own.models) lib.models.push_back(m); for (const auto& [k, v] : own.notes) lib.notes[k] = v; }
    setStandardLibrary(lib);
    Person::me->a.ed.setLibrary(lib);
    return {};
}
const Mods ctrl{ true, false, false };
}  // namespace

TEST(ui_component_paste_and_place) {
    Person p;
    p.a.command(Act::NewComponent);
    CHECK(p.f().open);
    p.form("save"); CHECK(p.f().open && p.a.ui.messageIsError);   // nothing to save yet, and it says so
    p.key('V', ctrl); CHECK(p.a.ui.messageIsError && p.f().d.text.empty());   // nothing copied
    p.h.clip = kChip; p.key('V', ctrl);
    CHECK(p.f().d.ready() && p.f().d.name == "FOLLOW" && p.f().d.note == "Follower" && !p.a.ui.messageIsError);
    p.write("name", "two words"); CHECK(p.f().d.name == "FOLLOW" && p.a.ui.messageIsError);
    p.key(App::kEscape); if (!p.f().open) p.a.command(Act::NewComponent);
    p.write("name", "BUF1"); p.write("note", "My buffer"); p.write("label:0", "A"); p.write("number:0", "3");
    CHECK(p.f().d.name == "BUF1" && p.f().d.drawing.pins[0].label == "A" && p.f().d.drawing.pins[0].number == "3");
    p.form("side:0"); CHECK(p.f().d.drawing.pins[0].side == 'T');
    p.form("save");
    CHECK(!p.f().open && p.h.files.count("BUF1") == 1 && p.a.ui.mode == Mode::Place && p.a.ui.placeModel == "BUF1");
    p.click(p.a.ui.sx(5), p.a.ui.sy(5));
    CHECK(p.a.ed.doc().parts.size() == 1 && p.a.ed.doc().subckts.size() == 1);
    if (p.a.ed.doc().parts.empty()) return;
    const Part& q = p.a.ed.doc().parts[0];
    CHECK(p.a.ed.library().note("BUF1") == "My buffer" && q.drawing.pins.at(0).label == "A" && q.drawing.pins.at(0).side == 'T');
    // Opened again on that part it is the same, saved again the drawing follows, in one undo step
    p.key(App::kEscape); p.edit(5, 5);
    CHECK(p.f().open && p.f().d.name == "BUF1" && !p.f().says.empty());
    p.write("label:0", "IN9"); p.form("save");
    CHECK(p.a.ed.doc().parts[0].drawing.pins.at(0).label == "IN9");
    p.a.ed.undo(); CHECK(p.a.ed.doc().parts.size() == 1 && p.a.ed.doc().parts[0].drawing.pins.at(0).label == "A");
}
TEST(ui_component_own_version) {
    Person p;
    p.key('U'); p.click(p.a.ui.sx(5), p.a.ui.sy(5)); p.key(App::kEscape);
    CHECK(p.a.ed.doc().parts.size() == 1); if (p.a.ed.doc().parts.empty()) return;
    p.edit(5, 5);
    CHECK_MSG(p.f().open && p.f().d.ready() && p.f().d.name == "TL072_mine", p.f().d.name + p.f().d.error);
    p.form("save");
    CHECK(p.a.ed.doc().parts.size() == 1 && p.a.ui.mode == Mode::Select);
    EQ(p.a.ed.doc().parts[0].comp.subckt, "TL072_mine");
    // and a transistor's: its .model line
    p.key('N'); p.click(p.a.ui.sx(25), p.a.ui.sy(5)); p.key(App::kEscape);
    p.edit(25, 5);
    CHECK_MSG(p.f().open && p.f().d.ready() && p.f().d.type == "NPN", p.f().d.error + p.f().d.text);
}
TEST(ui_component_drag_and_text) {
    Person p;
    p.a.command(Act::NewComponent); p.form("spice"); p.form("example");
    CHECK(p.f().d.ready());
    ComponentGeom g = componentGeom(p.a.ui);
    const Pt at = chipPin(p.f().d.drawing, p.f().d.drawing.pins[0]);
    const float x = static_cast<float>(g.cx + at.x * g.scale), y = static_cast<float>(g.cy + at.y * g.scale);
    p.a.mouseMove(x, y, {}); p.a.mouseDown(MouseButton::Left, x, y, {});
    p.a.mouseMove(static_cast<float>(g.cx) + 5, g.preview.y0 + 4, {}); p.a.mouseUp(MouseButton::Left, static_cast<float>(g.cx) + 5, g.preview.y0 + 4, {});
    CHECK(p.f().d.drawing.pins[0].side == 'T' && p.f().drag < 0 && p.a.ui.settings.drag == 0);
    p.form("amp"); CHECK(p.f().d.drawing.shape == ChipDrawing::Shape::Amp);
    p.form("box"); CHECK(p.f().d.drawing.shape == ChipDrawing::Shape::Box);
    // the text is edited in a box of many lines
    p.click(g.text.x0 + 40, g.text.y0 + 40); CHECK(p.h.many && p.h.text == p.f().d.text);
    p.a.editDone("nonsense", false); CHECK(!p.f().d.ready() && !p.f().d.error.empty() && !p.h.many);
    // closing keeps it, Clear does not; a click beside the window gives the keys to the drawing and changes nothing
    p.click(3, 995); p.key(App::kEscape); CHECK(p.f().open); p.a.command(Act::NewComponent);
    p.key(App::kEscape); CHECK(!p.f().open); p.a.command(Act::NewComponent); EQ(p.f().d.text, "nonsense");
    p.form("clear"); CHECK(p.f().open && p.f().d.text.empty());
    p.h.clip = kChip; p.form("paste"); p.h.refuse = "The disk is full"; p.form("save");
    CHECK(p.f().open && p.a.ui.messageIsError && p.f().d.name == "FOLLOW");   // nothing is lost
}
TEST(ui_component_from_search) {   // not in the library: the last row makes it
    Person p;
    p.key('F', ctrl); p.a.character(6); p.type("opa9999");
    CHECK(p.a.ui.finder.rows.size() == 1 && p.a.ui.finder.rows[0].type == kNewComponentRow);
    p.key(App::kEnter);
    CHECK(p.f().open && p.f().d.name == "opa9999");
    p.h.clip = kChip; p.key('V', ctrl); CHECK(p.f().d.name == "opa9999" && p.f().d.ready());   // the name stays
}
TEST(ui_component_layout) {   // every size, many pins: nothing outside the window or over another button
    Person p; p.a.command(Act::NewComponent); p.form("spice");
    for (const int pins : { 2, 5, 14, 60 }) {
        std::string t = ".SUBCKT BIG"; for (int k = 0; k < pins; ++k) t += " P" + std::to_string(k);
        t += "\nR1 P0 P1 1k\n.ENDS\n.SUBCKT OTHER A B\nR1 A B 1\n.ENDS\n";
        p.f().d = ComponentDraft{}; p.f().d.text = t; readComponent(p.f().d);
        for (const auto& [w, h] : { std::pair{ 1600.0f, 960.0f }, { 980.0f, 590.0f }, { 780.0f, 450.0f } }) {
            p.a.resizeSurface(Surface::Component, w, h);
            const ComponentGeom g = componentGeom(p.a.ui);
            CHECK(static_cast<int>(g.rows.size()) >= std::min(pins, 2) && g.preview.h() > 40 && g.text.h() > 60);
            for (size_t i = 0; i < g.buttons.size(); ++i) {
                const Rc& r = g.buttons[i].r;
                CHECK_MSG(r.x0 >= g.box.x0 && r.x1 <= g.box.x1 && r.y0 >= g.box.y0 && r.y1 <= g.box.y1, g.buttons[i].key + " " + std::to_string(pins) + " " + std::to_string(w));
                for (size_t j = i + 1; j < g.buttons.size(); ++j) { const Rc& q = g.buttons[j].r; CHECK_MSG(r.x1 <= q.x0 || q.x1 <= r.x0 || r.y1 <= q.y0 || q.y1 <= r.y0, g.buttons[i].key + " over " + g.buttons[j].key); }
            }
        }
    }
    p.a.resizeSurface(Surface::Component, 1080, 680); p.f().top = 0;
    const ComponentGeom g = componentGeom(p.a.ui);
    p.a.wheel(g.preview.x0 + 10, g.preview.y1 + 60, -2, {}); CHECK(p.f().top == 2);
}
TEST(ui_component_files) {   // on the disk: written whole, the one before kept, a stranger's file never replaced
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "melange_own_components" / "Libraries";
    std::error_code ec;
    fs::create_directories(dir, ec);
    ComponentDraft d; d.text = kChip; readComponent(d);
    d.name = "SAVED1"; const std::string one = writeComponent(d);
    EQ(keepComponent(dir, "SAVED1", one), ""); EQ(ownComponent(dir, "SAVED1"), one);
    d.note = "Changed"; const std::string two = writeComponent(d);
    EQ(keepComponent(dir, "SAVED1", two), ""); EQ(ownComponent(dir, "SAVED1"), two); EQ(readModelText(dir / "SAVED1.lib.old"), one);
    CHECK(!fs::exists(dir / "SAVED1.lib.tmp"));
    const Library lib = readLibraryFolders({ dir.string() });   // as the program does at its start
    CHECK(lib.subckt("SAVED1") != nullptr && lib.note("SAVED1") == "Changed");
    { std::ofstream(dir / "THEIRS.lib", std::ios::binary) << "* mine\n.model X D(IS=1n)\n"; }
    CHECK(!keepComponent(dir, "THEIRS", one).empty() && ownComponent(dir, "THEIRS").empty());
    EQ(readModelText(dir / "THEIRS.lib"), "* mine\n.model X D(IS=1n)\n");
    CHECK(!keepComponent(dir, "../OUT", one).empty() && ownComponent(dir, "nothing").empty());
    { std::ofstream(dir / "wide.txt", std::ios::binary) << std::string("\xFF\xFE.\0E\0", 6); std::ofstream(dir / "old.txt", std::ios::binary) << "4.7\xB5"; }
    EQ(readModelText(dir / "wide.txt"), ".E"); EQ(readModelText(dir / "old.txt"), "4.7\xC2\xB5");
}
