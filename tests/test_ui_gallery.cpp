// tests/test_ui_gallery.cpp - the examples browser, used the way a person does.
#include "../src/app/app_internal.h"
#include "../src/app/app.h"
#include "../src/app/gallery.h"
#include "check.h"
#include <algorithm>
#include <cctype>
#include <set>
using namespace ohm;
namespace {
struct Fake : Host {
    Answer answer = Answer::Discard;
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return answer; }
    void showEdit(const Rc&, const std::string&) override {}
    void hideEdit() override {}
};
struct Person {
    Fake h; App a{h};
    Person() { a.resize(1600, 1000); a.newFile(); }
    void click(float x, float y) { a.mouseMove(x, y, {}); a.mouseDown(MouseButton::Left, x, y, {}); a.mouseUp(MouseButton::Left, x, y, {}); }
    void click(const Rc& r) { click((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2); }
    void key(int k, Mods m = {}) { a.key(k, m, false); }
    void type(const char* s) { for (; *s; ++s) { a.key(std::toupper(*s), {}, false); a.character(static_cast<unsigned char>(*s)); } }
    Gallery& v() { return a.ui.gallery; }
    std::string hot() { return v().hot < 0 ? "" : examples()[static_cast<size_t>(v().found[static_cast<size_t>(v().hot)])].key; }
};
const Mods ctrl{true, false, false}, shift{false, true, false};
bool finds(const char* text, const char* key) {
    for (const int i : galleryFind("", text)) if (examples()[static_cast<size_t>(i)].key == key) return true;
    return false;
}
}  // namespace

TEST(gallery_finds) {
    CHECK(galleryFind("", "").size() == examples().size());
    CHECK(finds("555", "siren") && finds("NE555 speaker", "siren") && finds("2n3904", "relay-driver") && finds("led", "led-colours") && !finds("led", "rc-charge"));
    CHECK(galleryFind("", "zzzz").empty());
    const std::vector<int> f = galleryFind("", "wheatstone");   // a word in the title first
    CHECK(!f.empty() && examples()[static_cast<size_t>(f[0])].key == "wheatstone-bridge");
    int sum = 0;
    const std::vector<GalleryArea> areas = galleryAreas("");
    for (size_t k = 1; k < areas.size(); ++k) { sum += areas[k].count; CHECK(areas[k].count == static_cast<int>(galleryFind(areas[k].group, "").size())); }
    CHECK(areas.size() >= 14 && sum == areas[0].count && sum == static_cast<int>(examples().size()));
}

TEST(gallery_opens_with_keys) {
    Person p;
    p.key('E', ctrl); p.a.character(5);   // what Windows sends with Ctrl+E
    CHECK(p.v().open && p.v().text.empty() && p.v().hot == 0);
    p.type("relay"); CHECK(p.v().text == "relay" && p.a.ui.mode == Mode::Select && p.a.ed.doc().parts.empty());   // letters type
    EQ(p.hot(), "relay-driver");
    p.key(App::kEnter);
    CHECK(!p.v().open && !p.a.ed.doc().parts.empty() && p.a.ui.fileName.empty() == false);
    p.key('E', ctrl); CHECK(p.v().open && p.v().text.empty());
    p.key(App::kEscape); CHECK(!p.v().open && !p.a.ed.doc().parts.empty());
}

TEST(gallery_moves) {
    Person p;
    p.a.openGallery("");
    const int columns = galleryGeom(p.a.ui).columns;
    p.key(App::kRight); CHECK(p.v().hot == 1); p.key(App::kLeft); p.key(App::kLeft); CHECK(p.v().hot == 0);
    p.key(App::kUp); CHECK(p.v().hot == 0);
    for (int k = 0; k < 100; ++k) {   // to the last card, always in view
        p.key(App::kDown);
        const GalleryGeom g = galleryGeom(p.a.ui);
        CHECK(p.v().hot >= g.first() && p.v().hot < g.first() + static_cast<int>(g.cards.size()));
    }
    CHECK(p.v().hot + columns >= static_cast<int>(p.v().found.size()));
    p.a.wheel(galleryGeom(p.a.ui).grid.x0 + 50, 300, 1000, {}); CHECK(galleryGeom(p.a.ui).top == 0);
    const Rc bar = galleryGeom(p.a.ui).bar;   // the scroll bar follows the mouse
    p.a.mouseMove(bar.x0 + 5, bar.y0 + 5, {}); p.a.mouseDown(MouseButton::Left, bar.x0 + 5, bar.y0 + 5, {}); p.a.mouseMove(bar.x0 + 5, bar.y1 + 50, {});
    const GalleryGeom end = galleryGeom(p.a.ui);
    CHECK(end.top == end.total - end.rows);
    p.a.mouseUp(MouseButton::Left, bar.x0 + 5, bar.y1 + 50, {}); CHECK(p.v().open && !p.v().drag);
    p.key(App::kTab); CHECK(p.v().group == p.v().areas[1].group && p.v().hot == 0);
    p.key(App::kTab, shift); CHECK(p.v().group.empty());
    p.type("555"); for (int k = 0; k < 3; ++k) { p.key(App::kTab); CHECK(!p.v().found.empty()); }   // never an empty area
}

TEST(gallery_with_the_mouse) {
    Person p;
    p.a.openGallery("");
    size_t at = 0;
    while (at < p.v().areas.size() && p.v().areas[at].group != "Filters") ++at;
    p.click(galleryGeom(p.a.ui).areas.at(at));
    EQ(p.v().group, "Filters");
    p.click(galleryGeom(p.a.ui).cards.at(2));
    CHECK(!p.v().open && p.a.ui.fileName == "LC low-pass for a transmitter");
    p.a.openGallery("*"); EQ(p.v().group, "Filters"); CHECK(p.v().hot == 2);   // where one was
    p.click(galleryGeom(p.a.ui).open); CHECK(!p.v().open);
    p.a.openGallery("*"); p.click(5, 5); CHECK(p.v().open);   // it stays beside the drawing
    FrameDesk::closeDialog(p.a, Surface::Examples); CHECK(!p.v().open && p.a.ui.dialogs.active == Surface::Main);
}

TEST(gallery_asks_before_it_replaces) {
    Person p;
    p.key('R'); p.click(700, 300);
    CHECK(p.a.ed.doc().parts.size() == 1);
    p.h.answer = Host::Answer::Cancel;
    p.a.openGallery(""); p.key(App::kEnter);
    CHECK(p.a.ed.doc().parts.size() == 1);
    p.h.answer = Host::Answer::Discard;
    p.a.openGallery(""); p.key(App::kEnter);
    CHECK(p.a.ed.doc().parts.size() > 1);
}

TEST(gallery_fits_every_window) {
    Person p;
    for (const auto& [w, h] : { std::pair{ 1600.0f, 1000.0f }, { 2560.0f, 1440.0f }, { 1024.0f, 700.0f }, { 640.0f, 430.0f } }) {
        p.a.openGallery("");
        p.a.resizeSurface(Surface::Examples, w, h);
        const GalleryGeom g = galleryGeom(p.a.ui);
        CHECK(g.box.w() == w && g.box.h() == h && !g.cards.empty());
        CHECK(g.input.x1 < g.box.x1 && g.areas.back().y1 <= g.foot.y0 + 1 && g.list.x1 < g.grid.x0);
        for (const Rc& c : g.cards) CHECK(c.x1 <= g.grid.x1 + 1 && c.y1 <= g.foot.y0 && c.w() > 150);
    }
}
