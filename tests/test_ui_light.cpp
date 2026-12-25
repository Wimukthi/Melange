// tests/test_ui_light.cpp - LEDs that shine: which diodes are LEDs and in which colour (lib/LED light.txt), how bright one
// is from its average current, its place in the palette, and what the right panel says about its light.
#include "../src/app/app.h"
#include "../src/app/engine.h"
#include "../src/app/overview.h"
#include "../src/app/palette.h"
#include "../src/app/picture.h"
#include "../src/core/led.h"
#include "../src/core/library.h"
#include "ai_person.h"
#include "check.h"
#include <cmath>
using namespace ohm;

namespace {
LedLight of(const std::string& model) { return ledLight(model, standardLibrary().note(model), standardLibrary().leds); }

/// `wave` through a resistor into an LED of the library.
Schematic lamp(const std::string& wave, double ohms, const std::string& model = "LED-RED", double perDiv = 2e-3, double dt = 1e-5) {
    Schematic s = loadSchematic("Melange 2\ntitle t\ndt " + std::to_string(dt) + "\ndiv " + std::to_string(perDiv) + "\npart V1 V 0 0 1 " + wave + "\npart R1 R 4 -2 0 value=" + std::to_string(ohms) +
                                "\npart D1 D 8 0 1\nground G1 0 2 0\nwire 0 -2 2 -2\nwire 6 -2 8 -2\nwire 8 2 0 2\nend\n");
    for (Part& p : s.parts)
        if (p.comp.id == "D1") applyModel(p.comp, *standardLibrary().model(model));
    return s;
}
bool says(const std::vector<OverviewRow>& rows, const std::wstring& key, const std::wstring& value) {
    for (const OverviewRow& r : rows) if (r.text == key && r.value.find(value) != std::wstring::npos) return true;
    return false;
}
}  // namespace

TEST(light_which_are_leds) {
    CHECK(of("LED-RED").led && of("LED-BLUE").led && of("LED-3W").led && !of("1N4148").led && !of("BZX55C5V1").led && !of("1N5819").led);
    int leds = 0;
    for (const LibraryModel& m : standardLibrary().models) {
        const bool named = m.name.rfind("LED", 0) == 0;
        CHECK_MSG(of(m.name).led == named, m.name);
        leds += named;
    }
    CHECK(leds >= 13);
    CHECK(of("LED-RED").rgb != of("LED-GREEN").rgb && of("LED-GREEN").rgb != of("LED-GREEN-HB").rgb && of("LED-GREEN").rgb != of("LED-YELLOW").rgb);
    CHECK(of("LED-IR").unseen && !of("LED-RED").unseen);
    NEAR(of("LED-RED").full, 0.02, 1e-12);      // the usual one
    NEAR(of("LED-LOW").full, 0.002, 1e-12);     // "1.7 V at 2 mA"
    NEAR(of("LED-1W").full, 0.35, 1e-12);
    CHECK(ledLight("BLUE-LED-9", "", standardLibrary().leds).rgb == of("LED-BLUE").rgb && !ledLight("OLEDX", "", standardLibrary().leds).led);
    CHECK(ledLight("MINE1", "LED, 2 V at 5 mA", standardLibrary().leds).led);   // one of the component editor's
}

TEST(light_file_says_what_is_wrong) {
    std::vector<std::string> w;
    const LedColours c = readLedColours("* a remark\nred = FF0000\nusual-current = 10 mA\nsky blue = 80C0FF unseen\nblue\ngreen = 12345\nusual-current = many\nred = FF0000 seen\n", w);
    CHECK(c.lines.size() == 2 && c.lines[1].words == "sky blue" && c.lines[1].unseen && c.usual == 0.01);
    CHECK(w.size() == 4 && w[0].rfind("line 5: ", 0) == 0);
    CHECK(standardLibrary().leds.lines.size() > 10);
}

TEST(light_follows_the_average_current) {
    Engine g;
    g.restart(lamp("offset=5 wave=0", 150));   // (5 V - about 1.93 V) / 150 ohm
    g.simulate(0.3);
    CHECK(g.error().empty());
    NEAR(g.averageCurrent("D1"), g.current("D1"), 1e-6);
    NEAR(g.averageCurrent("D1"), 0.0205, 0.0005);
    CHECK(g.averageCurrent("R1") == 0 && g.averageCurrent("nothing") == 0);
    const double full = g.averageCurrent("D1");
    for (const double duty : { 0.1, 0.5, 0.9 }) {   // a 1 kHz PWM dims it by its duty, also at a time base that shows none of it
        g.restart(lamp("offset=2.5 amplitude=2.5 freq=1000 wave=2 duty=" + std::to_string(duty), 150, "LED-RED", 0.05, 1e-5));
        g.simulate(0.4);
        NEAR(g.averageCurrent("D1") / full, duty, 0.03);
    }
    g.restart(lamp("offset=-4 wave=0", 150));   // backwards: dark
    g.simulate(0.1);
    CHECK(of("LED-RED").at(g.averageCurrent("D1")) == 0 && ledLooks(0) == 0 && ledLooks(1) == 1 && ledLooks(3) == 1 && ledLooks(0.1) > 0.3);
    g.restart(lamp("offset=2.5 amplitude=2.5 freq=1 wave=2 duty=0.5", 150, "LED-RED", 0.2, 1e-4));   // once a second: it blinks
    g.simulate(0.45);
    CHECK(g.averageCurrent("D1") > 0.95 * full);
    g.simulate(0.5);
    CHECK(g.averageCurrent("D1") < 0.05 * full);
}

TEST(light_on_the_drawing) {   // the glow is there with current, larger with more, and in the LED's colour
    aitest::Person p;
    const auto glow = [&](const Schematic& s, double seconds, uint32_t rgb) {
        p.a.ed.load(s);
        p.a.ui.prefs.exportColours = 1;
        p.a.eng.restart(s);
        p.a.eng.simulate(seconds);
        const Picture q = circuitPicture(p.a.ui, p.a.ed, p.a.eng);
        int n = 0;
        for (const PicShape& x : q.shapes) n += (x.colour & 0xFFFFFFu) == rgb && (x.colour >> 24) < 0x80;
        return n;
    };
    CHECK(glow(lamp("offset=5 wave=0", 150), 0.1, of("LED-RED").rgb) == 12);
    CHECK(glow(lamp("offset=5 wave=0", 150, "LED-BLUE"), 0.1, of("LED-BLUE").rgb) == 12);
    CHECK(glow(lamp("offset=-3 wave=0", 150), 0.1, of("LED-RED").rgb) == 0);
    CHECK(glow(lamp("offset=5 wave=0", 1500, "1N4148"), 0.1, of("LED-RED").rgb) == 0);
}

TEST(light_palette_and_panel) {
    aitest::Person p;
    const Button* led = nullptr;
    const UiLayout l = p.a.layout();
    for (const Button& b : l.buttons) if (b.act == Act::PlaceKind && b.label == "LED") led = &b;
    CHECK(led != nullptr && led->tip.rfind("LED", 0) == 0);
    if (led == nullptr) return;
    const auto click = [&](float x, float y) { p.a.mouseMove(x, y, {}); p.a.mouseDown(MouseButton::Left, x, y, {}); p.a.mouseUp(MouseButton::Left, x, y, {}); };
    click(led->r.x0 + 5, led->r.y0 + 5);
    int lit = 0;
    const UiLayout after = p.a.layout();
    for (const Button& b : after.buttons) if (b.act == Act::PlaceKind && b.on) { ++lit; EQ(b.label, "LED"); }
    CHECK(lit == 1);
    click((l.canvas.x0 + l.canvas.x1) / 2, (l.canvas.y0 + l.canvas.y1) / 2);
    CHECK(p.a.ed.doc().parts.size() == 1 && p.a.ed.doc().parts[0].comp.model == "LED-RED");
    EQ(p.a.ui.prefs.recentParts, "D:LED-RED");
    CHECK(recentGroup(p.a.ui.prefs).entries.size() == 1 && std::string(recentGroup(p.a.ui.prefs).entries[0].name) == "LED");

    Schematic s = lamp("offset=5 wave=0", 150);
    p.a.ed.load(s);
    p.a.eng.restart(s);
    p.a.eng.simulate(0.3);
    p.a.ed.selectPart(2);
    const std::vector<OverviewRow> rows = overviewRows(p.a.ui, p.a.ed, p.a.eng, { 0, 0, 320, 3000 });
    std::wstring light;
    for (const OverviewRow& r : rows) if (r.text == L"Light") light = r.value;
    std::string plain;
    for (const wchar_t c : light) plain += c < 128 ? static_cast<char>(c) : ' ';
    EQ(plain, "103 % of that at 20 mA");
}
