// tests/test_ai_assist.cpp - the drawing assistant at work (assist.h): marks and their tested fixes, the next part at a
// wire's end, its card and keys.  The name begins with test_ai_ so that CMake finds it; no AI takes part.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <map>
#include "../src/app/ai_work.h"
#include "ai_person.h"

using namespace ohm;
using aitest::has;

namespace {

struct Drawer : aitest::Person {
    Drawer() : Person("dc-divider") {}
    void draw(const std::string& lines) {
        aiAdopt(a, loadSchematic("Melange 2\ntitle t\ndt 1e-05\ndiv 0.002\n" + lines + "end\n"), "drawn");
        a.ui.zoom = 20;
        const Rc c = a.layout().canvas;
        a.ui.originX = (c.x0 + c.x1) / 2, a.ui.originY = (c.y0 + c.y1) / 2;
        FrameDesk::assistFresh(a);
        a.tick(0.01);
    }
    AssistState& st() { return a.ui.assist; }
    void at(double gx, double gy) { a.mouseMove(a.ui.sx(gx), a.ui.sy(gy), {}); }
    void press(double gx, double gy) { at(gx, gy); a.mouseDown(MouseButton::Left, a.ui.sx(gx), a.ui.sy(gy), {}); }
    void release(double gx, double gy) { at(gx, gy); a.mouseUp(MouseButton::Left, a.ui.sx(gx), a.ui.sy(gy), {}); }
    /// Presses on the pin, draws a wire to there and lets go.
    void pull(Pt from, Pt to) { a.key('W', {}, false); press(from.x, from.y); at((from.x + to.x) / 2.0, (from.y + to.y) / 2.0); release(to.x, to.y); }
    void click(const Rc& r) { const float x = (r.x0 + r.x1) / 2, y = (r.y0 + r.y1) / 2; a.mouseMove(x, y, {}); a.mouseDown(MouseButton::Left, x, y, {}); a.mouseUp(MouseButton::Left, x, y, {}); }
    /// Clicks the card's row whose label has this text.
    bool row(const std::string& label) { for (const auto& [r, w] : assistGeom(a.ui, a.ed).rows) if (has(w.label, label)) { click(r); return true; } return false; }
    std::string rows() { std::string s; for (const auto& [r, w] : assistGeom(a.ui, a.ed).rows) s += w.label + (w.note.empty() ? "" : " (" + w.note + ")") + "\n"; return s; }
    bool bulb(const std::string& id) { const Part* p = part(id); if (p == nullptr || st().markOf(id) == nullptr) return false; click(assistBulb(a.ui, *p)); return st().card.open(); }
};

const std::string kLed = "part V1 V 0 0 1 offset=9 wave=0\nground GND1 0 2 0\nwire 0 -2 10 -2\npart D1 D 10 0 1 is=7.01e-18 n=2 rs=3 model=LED-RED\nground GND2 10 2 0\n";

}  // namespace

TEST(assist_mark_and_tested_fix) {
    Drawer p;
    p.draw(kLed);
    CHECK(p.st().marks.empty());                // not at once: the person may be drawing
    p.a.waitForJobs();
    CHECK(p.st().markOf("D1") != nullptr && p.st().markOf("D1")->level == HintLevel::Mistake);
    p.a.waitForJobs();
    CHECK(p.bulb("D1"));
    CHECK_MSG(has(p.rows(), "tested: ") && has(p.rows(), "\xE2\x86\x92"), p.rows());
    const size_t before = p.a.ed.doc().parts.size();
    const auto g = assistGeom(p.a.ui, p.a.ed);
    if (g.rows.empty()) return;
    p.a.mouseMove(g.rows[0].first.x0 + 5, g.rows[0].first.y0 + 5, {});
    CHECK(p.st().ghost.there());                // the fix is shown before it is done
    CHECK(p.a.ed.doc().parts.size() == before);
    p.click(g.rows[0].first);
    CHECK(p.part("R1") != nullptr && !p.st().card.open());
    CHECK(!p.a.ui.messageIsError);
    CHECK(assistTimes(p.a.ui, "led-no-resistor") == 1);
    p.a.waitForJobs();
    CHECK(p.st().markOf("D1") == nullptr);
    p.a.key('Z', { true, false, false }, false);
    CHECK(p.part("R1") == nullptr);
    CHECK(p.a.ed.doc().parts.size() == before);
}

TEST(assist_every_fix_offered_for_a_mistake_helps) {
    Drawer p;
    const std::vector<std::string> wrong = {
        kLed,
        "part V1 V 0 0 1 offset=9 wave=0\nwire 0 -2 10 -2\npart R1 R 10 0 1 value=1000\nwire 0 2 10 2\n",
        "part V1 V 0 0 1 offset=9 wave=0\nground GND1 0 2 0\nwire 0 -2 10 -2\npart R1 R 10 0 1 value=1e6\npart D1 D 10 4 1 is=7.01e-18 n=2 rs=3 model=LED-RED\nground GND2 10 6 0\n",
    };
    for (const std::string& w : wrong) {
        p.draw(w);
        p.a.waitForJobs();
        CHECK_MSG(!p.st().marks.empty(), w);
        for (const AssistState::Trying& t : p.st().trials) CHECK_MSG(t.job.done() && t.trial->good, t.mark + ": " + t.trial->says + " " + t.trial->error);
        CHECK(!p.st().trials.empty());
    }
}

TEST(assist_hide_never_and_quiet) {
    Drawer p;
    p.draw(kLed);
    p.a.waitForJobs();
    CHECK(p.bulb("D1") && p.row("Leave it as it is"));
    p.a.waitForJobs();
    CHECK(p.st().markOf("D1") == nullptr);
    FrameDesk::run(p.a, "hint:all", 0, 0);
    p.a.waitForJobs();
    CHECK(p.bulb("D1") && p.row("Never show this tip"));
    p.a.waitForJobs();
    CHECK(p.st().markOf("D1") == nullptr && assistOff(p.a.ui, "led-no-resistor"));
    FrameDesk::run(p.a, "hint:all", 0, 0);
    p.a.ui.prefs.helpLevel = 2;                 // Quiet: a real mistake is still marked, a wire asks nothing
    p.a.waitForJobs();
    CHECK(p.st().markOf("D1") != nullptr);
    p.pull({ 0, -2 }, { 0, -6 });
    CHECK(!p.st().card.open());
}

TEST(assist_pulled_wire_offers_the_next_part) {
    Drawer p;
    p.draw("part V1 V 0 0 1 offset=9 wave=0\nground GND1 0 2 0\n");
    p.pull({ 0, -2 }, { 4, -2 });
    CHECK_MSG(p.st().card.what == AssistCard::What::Next, "no list");
    if (!p.st().card.open()) return;
    CHECK(p.st().ghost.there());
    CHECK_MSG(has(p.rows(), "LED") && has(p.rows(), "Search all parts"), p.rows());
    const size_t before = p.a.ed.doc().parts.size();
    p.a.key(App::kEscape, {}, false);           // Esc: only the card goes
    CHECK(!p.st().card.open() && !p.st().ghost.there());
    CHECK(p.a.ed.doc().parts.size() == before);
    p.pull({ 4, -2 }, { 8, -2 });
    CHECK(p.st().card.open());
    p.a.key(App::kDown, {}, false);
    CHECK(p.st().card.hot == 1);
    p.a.key(App::kUp, {}, false);
    p.a.key(App::kTab, {}, false);
    CHECK(p.a.ed.doc().parts.size() > before && !p.st().card.open());
    p.a.key('Z', { true, false, false }, false);
    CHECK(p.a.ed.doc().parts.size() == before);
}

TEST(assist_a_wire_to_a_pin_asks_nothing) {
    Drawer p;
    p.draw("part V1 V 0 0 1 offset=9 wave=0\nground GND1 0 2 0\npart R1 R 10 0 1 value=1000\nground GND2 10 2 0\n");
    p.pull({ 0, -2 }, { 10, -2 });
    CHECK(!p.st().card.open());
    CHECK(p.a.eng.error().empty());
}

TEST(assist_what_comes_next_fits_everywhere) {
    // At every pin of every example: whatever is offered joins what it says and nothing else, and the circuit still reads.
    int offered = 0, refused = 0, broken = 0;
    std::map<std::string, int> why;
    HintBook book;
    readHints(book, aitest::fileText(std::string(MELANGE_SOURCE) + "/lib/Hints.txt"), "Hints.txt");
    for (const Example& x : examples()) {
        if (x.schematic.parts.size() > 24) continue;
        for (const Part& q : x.schematic.parts) {
            if (q.type != Part::Type::Component) continue;
            const std::vector<Pt> pins = pinPositions(q);
            for (size_t k = 0; k < pins.size() && k < 8; ++k) {
                AssistEnd end;
                end.from = { q.comp.id, static_cast<int>(k) };
                end.at = pins[k];
                end.before = x.schematic;
                std::vector<std::string> seen;
                for (const HintFound& f : findHints(book, standardLibrary(), x.schematic, "", &end.from))
                    for (const HintFix& fix : f.fixes) {
                        if (std::find(seen.begin(), seen.end(), fix.title) != seen.end()) continue;
                        seen.push_back(fix.title);
                        std::string error;
                        const Schematic after = assistPut(x.schematic, standardLibrary(), "", end, fix.lines, error);
                        ++offered;
                        if (!error.empty()) { ++refused; ++why[error]; continue; }
                        const AssistGhost g = assistNew(x.schematic, after, "");
                        if (!g.there()) { ++broken; CHECK_MSG(false, x.key + " " + q.comp.id + ": " + fix.title + " adds nothing"); }
                        try { (void)buildNetlist(after); } catch (const std::exception& e) { if (++broken < 6) CHECK_MSG(false, x.key + " " + q.comp.id + ": " + fix.title + ": " + e.what()); }
                    }
            }
        }
    }
    std::string s = std::to_string(offered) + " offered, " + std::to_string(refused) + " refused";
    for (const auto& [w, n] : why) s += "; " + std::to_string(n) + " " + w;
    CHECK_MSG(offered > 200 && refused * 4 < offered && broken == 0, s);
}

TEST(assist_says_what_a_typed_value_does) {
    Drawer p;
    p.draw("part V1 V 0 0 1 offset=9 wave=0\nground GND1 0 2 0\nwire 0 -2 10 -2\npart R1 R 10 0 1 value=1000\npart D1 D 10 4 1 is=7.01e-18 n=2 rs=3 model=LED-RED\nground GND2 10 6 0\n");
    p.a.waitForJobs();
    int r = -1;
    for (size_t k = 0; k < p.a.ed.doc().parts.size(); ++k) if (p.a.ed.doc().parts[k].comp.id == "R1") r = static_cast<int>(k);
    bool wrong = false;
    const std::string good = assistTyped(p.a.ui, p.a.ed, r, "value", "820", wrong);
    CHECK_MSG(!wrong && has(good, "mA"), good);
    const std::string bad = assistTyped(p.a.ui, p.a.ed, r, "value", "10", wrong);
    CHECK_MSG(wrong && !bad.empty(), bad);
    EQ(assistTyped(p.a.ui, p.a.ed, r, "value", "abc", wrong), "");
}

TEST(assist_rules_are_quick) {
    // Twenty copies of an amplifier on one sheet, 220 parts: a change must not be felt.
    Schematic big;
    for (const Example& x : examples()) {
        if (x.key != "ce-amp") continue;
        for (int n = 0; n < 20; ++n) {
            for (Part q : x.schematic.parts) { q.comp.id += "x" + std::to_string(n); q.pos.y += n * 60; big.parts.push_back(q); }
            for (Wire w : x.schematic.wires) { w.a.y += n * 60; w.b.y += n * 60; big.wires.push_back(w); }
        }
    }
    HintBook book;
    readHints(book, aitest::fileText(std::string(MELANGE_SOURCE) + "/lib/Hints.txt"), "Hints.txt");
    const auto began = std::chrono::steady_clock::now();
    const std::vector<HintFound> f = findHints(book, standardLibrary(), big);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
    CHECK_MSG(f.size() > 40 && ms < 150, std::to_string(ms) + " ms, " + std::to_string(f.size()) + " found");
    std::printf("  %.1f ms for %zu parts\n", ms, big.parts.size());
}

TEST(assist_keys_and_menu) {
    Drawer p;
    p.draw(kLed);
    p.a.waitForJobs();
    p.a.key(App::kDot, { true, false, false }, false);
    CHECK(p.st().card.what == AssistCard::What::Mark && p.st().card.hot == 0);
    p.a.key(App::kTab, {}, false);              // the first fix
    CHECK(p.part("R1") != nullptr);
    p.a.waitForJobs();
    p.a.key(App::kEscape, {}, false);
    FrameDesk::run(p.a, "hint:about|R1", 0, 0);
    CHECK_MSG(has(assistGeom(p.a.ui, p.a.ed).title, "LED"), assistGeom(p.a.ui, p.a.ed).title);
    p.a.key(App::kEscape, {}, false);
    p.draw("part V1 V 0 0 1 offset=9 wave=0\nground GND1 0 2 0\n");
    p.at(0, -2);                                // on the pin, no wire
    p.a.key(App::kSpace, { true, false, false }, false);
    CHECK(p.st().card.what == AssistCard::What::Next && !p.st().card.next.empty());
    const size_t before = p.a.ed.doc().parts.size();
    p.a.key(App::kEnter, {}, false);
    CHECK(p.a.ed.doc().parts.size() > before);
}
