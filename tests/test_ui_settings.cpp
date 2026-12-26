// tests/test_ui_settings.cpp - the settings, their file, the colour schemes and the dialogs.
#include "../src/app/app_internal.h"
#include "../src/app/app.h"
#include "../src/app/label_place.h"
#include "../src/app/palette.h"
#include "../src/app/theme.h"
#include "check.h"
#include <cmath>
using namespace ohm;
namespace {
struct Fake : Host {
    int told = 0, looked = 0; std::string typed, scheme, schemeFile, link; Rc at;
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc& r, const std::string& t) override { at = r; typed = t; }
    void hideEdit() override {}
    void settingsChanged() override { ++told; }
    bool saveScheme(const std::string& n, const std::string& t) override { scheme = n; schemeFile = t; return true; }
    void checkUpdates() override { ++looked; }
    void openLink(const std::string& l) override { link = l; }
};
struct Person {
    Fake h; App a{h};
    Person() { a.resize(1600, 1000); }
    ~Person() { applyTheme(Settings{}); }
    void down(float x, float y) { a.mouseMove(x, y, {}); a.mouseDown(MouseButton::Left, x, y, {}); }
    void click(float x, float y) { down(x, y); a.mouseUp(MouseButton::Left, x, y, {}); }
    bool press(const std::string& kind, const std::string& key) {
        for (const Button& b : (a.ui.aboutOpen ? aboutGeom(a.ui) : settingsGeom(a.ui)).buttons)
            if (b.kind == kind && b.key == key) { click((b.r.x0 + b.r.x1) / 2, (b.r.y0 + b.r.y1) / 2); return true; }
        return false;
    }
};
}  // namespace

TEST(settings_file) {
    Settings s;
    s.scheme = "Nord"; s.colours["canvas"] = 0xFF123456u; s.wireWidth = 3.5; s.startWith = 2; s.newStep = 2e-7; s.libraries = "C:\\a b;D:\\c"; s.glow = 1; s.lastFile = "C:\\x\\y.ohm"; s.updateLast = 1765432100;
    Settings t;
    readSettings(parseIni("\xEF\xBB\xBF; a remark\r\n" + formatIni(settingsIni(s))), t);
    CHECK(s == t);
    readSettings(parseIni("[drawing]\nwireWidth=99\ngrid=Rubbish\ntraceWidth=2\n[colours]\ncanvas=nonsense\ngrid=#abc\n[nothing]\nx=1\nno line"), t);
    CHECK(t.wireWidth == 3.5 && t.grid == 0 && t.traceWidth == 2 && t.colours["canvas"] == 0xFF123456u && t.colours["grid"] == 0xFFAABBCCu);
    std::string error;
    CHECK(setSetting(t, "newStep", "5us", error) && std::abs(t.newStep - 5e-6) < 1e-12 && settingText(t, "newStep").find("5") == 0);
    CHECK(!setSetting(t, "newStep", "5", error) && !error.empty() && !setSetting(t, "wireWidth", "abc", error) && !setSetting(t, "what", "1", error));
    for (const SettingDef& d : settingDefs()) CHECK(setSetting(t, d.key, settingText(Settings{}, d.key), error) || d.hidden);
}

TEST(settings_colours) {
    for (const uint32_t c : { 0xFF000000u, 0xFFFFFFFFu, 0xFF14171Cu, 0xFFFFD24Au, 0xFF4CB4FFu, 0xFF30D158u, 0xFFFF00FFu }) EQ(colourText(fromHsv(toHsv(c))), colourText(c));
    uint32_t c = 0;
    CHECK(parseColour("#FfD24a", c) && c == 0xFFFFD24Au && colourText(c) == "FFD24A" && !parseColour("12345", c) && !parseColour("GGGGGG", c));
    std::vector<std::string> warnings;
    readSchemes(std::string(MELANGE_SOURCE) + "/schemes", warnings);
    CHECK(warnings.empty() && schemes().size() >= 17 && schemes()[0].name == "Midnight");
    for (const Scheme& s : schemes()) {   // everything on it can be read
        CHECK(s.colours.size() == colourDefs().size());
        const auto apart = [&](const char* a, const char* b, double by) { if (std::abs(theme::lightness(s.colours.at(a)) - theme::lightness(s.colours.at(b))) < by) EQ(s.name + ": " + a + " on " + b, std::string()); };
        apart("text", "panel", 0.45); apart("part", "canvas", 0.45); apart("label", "canvas", 0.45); apart("value", "canvas", 0.2); apart("wire", "canvas", 0.2);
        apart("plot-text", "plot", 0.2); apart("cursor", "plot", 0.3); apart("dim", "panel", 0.2); apart("net", "canvas", 0.2); apart("port", "canvas", 0.2);
    }
}

TEST(ui_settings_dialog) {
    Person p;
    p.a.command(Act::Settings);
    CHECK(p.a.ui.settings.open);
    for (size_t k = 0; k < settingPages().size(); ++k) {   // nothing lies outside the box, at any size
        CHECK(p.press("page", std::to_string(k)));
        for (const auto& [w, hh] : { std::pair{ 1600.0f, 1000.0f }, { 720.0f, 500.0f } }) {
            p.a.resizeSurface(Surface::Settings, w, hh);
            const SettingsGeom g = settingsGeom(p.a.ui);
            for (const Button& b : g.buttons) CHECK(b.r.x0 >= g.box.x0 && b.r.x1 <= g.box.x1 && b.r.y0 >= g.box.y0 && b.r.y1 <= g.box.y1 && b.r.w() > 10);
        }
        p.a.resizeSurface(Surface::Settings, 880, 570);
    }
    // A scheme colours everything; a colour dragged or typed is one's own; the scheme's comes back.
    Scheme s; s.name = "Test"; s.colours["canvas"] = 0xFF102030u; addScheme(s);
    p.press("page", "0");
    CHECK(p.press("scheme", "Test") && theme::kCanvas == 0xFF102030u && p.h.told == 1);
    p.press("page", "1");
    CHECK(p.press("colour", "canvas"));
    const SettingsGeom g = settingsGeom(p.a.ui);
    p.down((g.square.x0 + g.square.x1) / 2, g.square.y0 + 1);
    p.a.mouseMove(g.square.x1 + 500, g.square.y0 - 500, {});
    CHECK(p.h.told == 1 && toHsv(theme::kCanvas).s > 0.99f && toHsv(theme::kCanvas).v > 0.99f);
    p.a.mouseUp(MouseButton::Left, 0, 0, {});
    CHECK(p.h.told == 2 && p.a.ui.prefs.colours.size() == 1);
    p.click(g.hue.x0 + g.hue.w() / 3, g.hue.y0 + 5);
    CHECK(((theme::kCanvas >> 8) & 255) > 250 && ((theme::kCanvas >> 16) & 255) < 10);
    CHECK(p.press("set", "hex") && p.a.ui.editPart == kSettingEdit && p.h.typed.size() == 6);
    p.a.editDone("#336699"); CHECK(theme::kCanvas == 0xFF336699u);
    p.press("set", "hex"); p.a.editDone("blue"); CHECK(theme::kCanvas == 0xFF336699u && p.a.ui.messageIsError);
    p.press("set", "savescheme"); p.a.editDone("My scheme");
    CHECK(p.h.scheme == "My scheme" && p.h.schemeFile.find("canvas=336699") != std::string::npos && p.a.ui.prefs.scheme == "My scheme" && p.a.ui.prefs.colours.empty() && theme::kCanvas == 0xFF336699u);
    p.press("set", "savescheme"); p.a.editDone("..\\bad"); CHECK(p.h.scheme == "My scheme");
    p.press("set", "hex"); p.a.editDone("000000"); CHECK(p.press("act", "resetcolour") && theme::kCanvas == 0xFF336699u);
    // Rows: a toggle flips, a choice goes round, a number is typed or turned with the wheel.
    p.press("page", "2");
    CHECK(p.press("set", "dots") && p.a.ui.prefs.dots == 0 && p.press("set", "grid") && p.a.ui.menu.open && p.a.ui.prefs.grid == 0 && p.a.ui.menu.items[0].checked);
    { const Rc r = menuGeom(p.a.ui).rows[1]; p.click(r.x0 + 30, r.y0 + 8); }
    CHECK(!p.a.ui.menu.open && p.a.ui.settings.open && p.a.ui.prefs.grid == 1);
    CHECK(p.press("set", "wireWidth")); p.a.editDone("4"); CHECK(p.a.ui.prefs.wireWidth == 4);
    p.press("set", "wireWidth"); p.a.editDone("400"); CHECK(p.a.ui.prefs.wireWidth == 4);
    for (const Button& b : settingsGeom(p.a.ui).buttons) if (b.key == "wireWidth") p.a.wheel(b.r.x0 + 20, b.r.y0 + 10, -1, {});
    CHECK(p.a.ui.prefs.wireWidth == 3.5);
    p.press("page", "6"); CHECK(p.press("act", "check") && p.h.looked == 1);
    // Keys stay in the dialog; Escape and Done close it, a click beside it does not.
    const size_t parts = p.a.ed.doc().parts.size();
    p.a.ed.selectAll(); p.a.key(App::kDelete, {}, false); p.a.key('Z', { true, false, false }, false); CHECK(p.a.ed.doc().parts.size() == parts);
    p.a.key(App::kEscape, {}, false); CHECK(!p.a.ui.settings.open);
    p.a.command(Act::Settings); CHECK(p.a.ui.settings.page == 6 && p.press("close", "") && !p.a.ui.settings.open);
    p.a.command(Act::Settings); p.click(3, 3); CHECK(p.a.ui.settings.open); FrameDesk::closeDialog(p.a, Surface::Settings);
    p.a.command(Act::About); CHECK(p.a.ui.aboutOpen && p.press("act", "github") && p.h.link == "https://github.com/Wimukthi/Melange");
    CHECK(p.press("act", "updates") && p.a.ui.settings.open && !p.a.ui.aboutOpen);
}

TEST(ui_settings_work) {
    Person p;
    p.a.ui.prefs.placeOnce = 1; p.a.ui.prefs.runOnOpen = 0; p.a.ui.prefs.newStep = 2e-6; p.a.ui.prefs.newDiv = 5e-3;
    p.a.newFile();
    CHECK(!p.a.eng.running() && p.a.ed.doc().dt == 2e-6 && p.a.eng.secondsPerDiv() == 5e-3 && !p.a.ed.dirty());
    p.a.key('R', {}, false); p.click(p.a.ui.sx(0), p.a.ui.sy(0));
    CHECK(p.a.ed.doc().parts.size() == 1 && p.a.ui.mode == Mode::Select);
}

TEST(ui_palette_groups) {   // headings fold their groups, Advanced starts folded, the wheel scrolls, the file keeps it
    Person p;
    const auto find = [&](Act act, const std::string& key, const std::string& kind = "") -> const Button* {
        static UiLayout l;
        l = p.a.layout();
        for (const Button& b : l.buttons)
            if (b.act == act && (key.empty() || b.key == key) && (kind.empty() || b.kind == kind)) return &b;
        return nullptr;
    };
    CHECK(paletteFolded(p.a.ui.prefs, "Advanced") && find(Act::PlaceKind, "", "E") == nullptr);   // folded
    CHECK(find(Act::PlaceKind, "", "R") != nullptr);
    Rc head = find(Act::PaletteGroup, "Passive")->r;
    p.click((head.x0 + head.x1) / 2, (head.y0 + head.y1) / 2);
    CHECK(find(Act::PlaceKind, "", "R") == nullptr && paletteFolded(p.a.ui.prefs, "Passive"));
    p.click((head.x0 + head.x1) / 2, (head.y0 + head.y1) / 2);
    CHECK(find(Act::PlaceKind, "", "R") != nullptr && !paletteFolded(p.a.ui.prefs, "Passive"));
    Settings back;
    readSettings(parseIni(formatIni(settingsIni(p.a.ui.prefs))), back);
    EQ(back.paletteFolded, "Advanced");
    p.a.resize(1600, 600);   // too short for it all: the wheel scrolls it, and not past its end
    const float y0 = find(Act::PaletteGroup, "Draw")->r.y0;
    const Rc pal = p.a.layout().palette;
    p.a.wheel(40, pal.y0 + 100, -3, {});
    CHECK(find(Act::PaletteGroup, "Draw") == nullptr || find(Act::PaletteGroup, "Draw")->r.y0 < y0);
    p.a.wheel(40, pal.y0 + 100, -100, {});
    const Button* adv = find(Act::PaletteGroup, "Advanced");
    CHECK(adv != nullptr && adv->r.y1 <= pal.y1 + 1);
    // every palette type is in one group
    size_t n = 0;
    for (const PaletteGroup& g : paletteGroups()) for (const PaletteEntry& e : g.entries) n += e.act == Act::PlaceKind;
    size_t want = 0;
    for (const TypeInfo& t : partTypes()) want += t.palette;
    CHECK(n == want + 2);   // and the LED and the Arduino, each a type with its model
    p.a.resize(1600, 1400);
    p.a.wheel(40, pal.y0 + 100, 100, {});
    const auto cell = [&](const char* label) { const UiLayout l = p.a.layout(); for (const Button& b : l.buttons) if (b.label.rfind(label, 0) == 0) return b; return Button{}; };
    const Button uno = cell("Arduino"), more = cell("More micros");
    p.click(uno.r.x0 + 5, uno.r.y0 + 5);
    CHECK(cell("Arduino").on && !cell("Subcircuit").on);
    const Rc c = p.a.layout().canvas;
    p.click((c.x0 + c.x1) / 2, (c.y0 + c.y1) / 2);
    EQ(p.a.ui.prefs.recentParts, "X:Arduino_Uno");
    CHECK(!p.a.ed.programOf(static_cast<int>(p.a.ed.doc().parts.size()) - 1).empty());
    p.click(more.r.x0 + 5, more.r.y0 + 5 + (cell("More micros").r.y0 - more.r.y0));   // every chip, and nothing else
    CHECK(p.a.ui.finder.open && p.a.ui.finder.rows.size() > 30);
    for (const FinderRow& row : p.a.ui.finder.rows) CHECK_MSG(row.type == kNewComponentRow || row.type == "X", row.label);
}

TEST(ui_label_place) {   // the first free spot, with a margin; else the one that covers least
    const Rc part{100, 100, 160, 140};
    LabelSpot s = placeLabel(part, 30, 12, true, {});
    CHECK(s.side == LabelSide::Above && s.r.y1 <= part.y0 && std::abs((s.r.x0 + s.r.x1) / 2 - 130) < 0.01f);
    s = placeLabel(part, 30, 12, true, { Rc{115, 70, 145, 95} });   // something just above the middle: flush left above, or below
    CHECK(s.r.x1 <= 115 - 3 || s.r.y0 >= part.y1 || s.r.x0 >= 145 + 3);
    s = placeLabel(part, 30, 12, true, { Rc{0, 0, 400, 99}, Rc{0, 141, 400, 400} });   // above and below taken: a side
    CHECK(s.side == LabelSide::Left || s.side == LabelSide::Right);
    s = placeLabel(part, 30, 12, false, {});   // a vertical part: on its right
    CHECK(s.side == LabelSide::Right && s.r.x0 >= part.x1);
    std::vector<Rc> wall = { Rc{0, 0, 400, 400} };   // nowhere free: still a spot, by the part
    s = placeLabel(part, 30, 12, true, wall);
    CHECK(s.r.x1 > s.r.x0 && s.r.y1 > s.r.y0);
}

TEST(ui_palette_recent) {   // the parts placed last, the latest first, at most four, above the other groups
    Person p;
    const auto headings = [&] {
        std::vector<std::string> out;
        for (const Button& b : p.a.layout().buttons) if (b.act == Act::PaletteGroup) out.push_back(b.key);
        return out;
    };
    CHECK(headings().front() == "Draw");   // nothing placed yet: no Recent
    const Rc c = p.a.layout().canvas;
    float x = c.x0 + 100;
    for (const char* k : { "R", "C", "D", "OpAmp", "R", "NPN" }) {
        p.a.command(Act::Select);
        p.a.ui.placeKind = k;
        p.a.command(Act::PlaceKind);
        p.click(x, (c.y0 + c.y1) / 2);
        x += 90;
    }
    EQ(p.a.ui.prefs.recentParts, "NPN;R;OpAmp;D");
    CHECK(headings().front() == "Recent");
    const PaletteGroup g = recentGroup(p.a.ui.prefs);
    CHECK(g.entries.size() == 4 && g.entries[0].kind == "NPN" && std::string(g.entries[1].name) == "Resistor");
    Settings back;
    readSettings(parseIni(formatIni(settingsIni(p.a.ui.prefs))), back);
    EQ(back.recentParts, "NPN;R;OpAmp;D");
}

TEST(ui_palette_density) {   // compact cells are shorter, icons only puts three in a row with no names
    Person p;
    const auto cells = [&] {
        std::vector<Button> out;
        for (const Button& b : p.a.layout().buttons) if (b.act == Act::PlaceKind) out.push_back(b);
        return out;
    };
    const std::vector<Button> normal = cells();
    CHECK(!normal.empty() && normal[0].r.h() == 44 && !normal[0].label.empty());
    std::string error;
    CHECK(setSetting(p.a.ui.prefs, "paletteSize", "Compact", error));
    const std::vector<Button> compact = cells();
    CHECK(compact[0].r.h() < 40 && !compact[0].label.empty() && compact.size() >= normal.size());
    CHECK(setSetting(p.a.ui.prefs, "paletteSize", "Icons only", error));
    const std::vector<Button> icons = cells();
    CHECK(icons[0].label.empty() && icons[0].r.w() < compact[0].r.w() * 0.75f);
    CHECK(icons[0].tip.rfind("Resistor", 0) == 0);   // the status bar still names it
    CHECK(setSettingLine(p.a.ui.prefs, u8"paletteSize=Normal") && p.a.ui.prefs.paletteSize == 0);
    CHECK(!setSettingLine(p.a.ui.prefs, u8"paletteSize") && !setSettingLine(p.a.ui.prefs, u8"nothing=1"));
}

TEST(ui_pin_titles) {   // the tag over a pin says plainly what it is and which net it is on
    Part q;
    q.type = Part::Type::Component;
    q.comp.type = "NPN";
    EQ(pinTitle(q, 1), "base");
    q.comp.type = "R";
    EQ(pinTitle(q, 0), "pin 1");
    q.comp.type = "V";
    EQ(pinTitle(q, 1), "-");
    q.comp.type = "DFF";
    EQ(pinTitle(q, 3), "clock");
    EQ(pinTitle(q, 6), "vdd (+ supply)");
    EQ(pinTitle(q, 9), "");
    q.comp.type = "X";
    q.comp.nodes = { "trig", "out" };
    EQ(pinTitle(q, 1), "out");
    q.type = Part::Type::Ground;
    EQ(pinTitle(q, 0), "");
    EQ(pinTagText("base", "n3", ""), "base  \xC2\xB7  n3");
    EQ(pinTagText("pin 1", "0", "0 V"), "pin 1  \xC2\xB7  ground  0 V");
    EQ(pinTagText("out", "", "2 V"), "out");
    Schematic sch;
    Part u;
    u.type = Part::Type::Component;
    u.comp.type = "Inverter";
    u.comp.id = "U2";
    sch.parts.push_back(u);
    EQ(netTitle(sch, "U2.0"), "U2 out");
    EQ(netTitle(sch, "clk"), "clk");
    EQ(netTitle(sch, "U9.0"), "U9.0");
    EQ(netTitle(sch, "U2.x"), "U2.x");
}
