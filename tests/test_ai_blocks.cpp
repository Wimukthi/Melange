// tests/test_ai_blocks.cpp - the ready-made blocks (lib/Blocks.txt): found by words and numbers, drawn without a
// mistake, and doing what their line says, measured in a run.  No AI takes part.
#include <algorithm>
#include <cmath>
#include "ai_person.h"

using namespace ohm;
using aitest::has;

namespace {

const BlockBook& book() {
    static const BlockBook b = [] { BlockBook k; readBlocks(k, aitest::fileText(std::string(MELANGE_SOURCE) + "/lib/Blocks.txt"), "Blocks.txt"); return k; }();
    return b;
}
std::string first(const std::string& text) { const auto f = findBlocks(book(), text); return f.empty() ? "" : f[0].rule->key + (f[0].error.empty() ? "" : "!"); }

/// The block of this search with its sources, as on an empty sheet.
Schematic whole(const std::string& text) {
    const auto f = findBlocks(book(), text);
    if (f.empty() || !f[0].error.empty()) return {};
    std::vector<std::string> l = f[0].draw;
    l.insert(l.end(), f[0].demo.begin(), f[0].demo.end());
    std::string error;
    Schematic s = assistBlock(l, false, standardLibrary(), error);
    CHECK_MSG(error.empty(), text + ": " + error);
    s.dt = 1e-6;
    s.secondsPerDiv = 1e-3;
    return s;
}
struct Seen { double lo = 1e300, hi = -1e300, sum = 0; int n = 0, rises = 0; double mean() const { return sum / n; } };
/// The probe's voltage over `span` seconds after `settle`.
Seen probe(const Schematic& s, double settle, double span, double middle = 0) {
    Engine g;
    g.restart(s);
    g.setRunning(true);
    CHECK_MSG(g.error().empty(), g.error());
    Seen r;
    std::string id;
    for (const Part& p : s.parts) if (p.type == Part::Type::Probe) id = p.comp.id;
    g.simulate(settle);
    double last = 1e9;
    for (int k = 0; k < 2000 && g.error().empty(); ++k) {
        g.simulate(span / 2000);
        const double v = g.pinVoltage(id, 0);
        r.lo = std::min(r.lo, v); r.hi = std::max(r.hi, v); r.sum += v; ++r.n;
        if (last < middle && v >= middle) ++r.rises;
        last = v;
    }
    CHECK_MSG(g.error().empty(), g.error());
    return r;
}

}  // namespace

TEST(blocks_file_reads_whole) {
    for (const std::string& w : book().warnings) CHECK_MSG(false, w);
    CHECK(book().rules.size() >= 25);
}

TEST(blocks_found_by_words_and_numbers) {
    EQ(first("divider"), "divider"); EQ(first("divider 12V 5V"), "divider"); EQ(first("divider 12V to 5V"), "divider");
    EQ(first("divider 5V 12V"), "divider!"); EQ(first("low-pass 1 kHz"), "low-pass"); EQ(first("lowpass 1khz"), "low-pass");
    EQ(first("555 blinker"), "555-blinker"); EQ(first("555 blinker 5Hz"), "555-blinker"); EQ(first("led 12v 20mA"), "led");
    EQ(first("amplifier x10"), "inverting"); EQ(first("non-inverting 5"), "non-inverting"); EQ(first("7805"), "7805"); EQ(first("lm317 9V"), "lm317");
    EQ(first("divider 1 kHz"), ""); EQ(first("bicycle"), "");
    EQ(first("delay"), "delay"); EQ(first("delay 20 ms"), "delay"); EQ(first("555 timer 5 s"), "555-timer"); EQ(first("relay"), "coil-driver");
    CHECK_MSG(has(findBlocks(book(), "divider 12V 5V")[0].title, "12 V to 5 V"), findBlocks(book(), "divider 12V 5V")[0].title);
    CHECK_MSG(has(findBlocks(book(), "divider 3V")[0].title, "9 V to 3 V"), findBlocks(book(), "divider 3V")[0].title);
    CHECK_MSG(has(findBlocks(book(), "led 24v 5 mA")[0].title, "24 V, 5 mA"), findBlocks(book(), "led 24v 5 mA")[0].title);
}

TEST(blocks_all_run_without_a_mark) {
    HintBook hints;
    readHints(hints, aitest::fileText(std::string(MELANGE_SOURCE) + "/lib/Hints.txt"), "Hints.txt");
    for (const BlockRule& r : book().rules) {
        std::vector<BlockFound> f = findBlocks(book(), "");
        const auto it = std::find_if(f.begin(), f.end(), [&](const BlockFound& q) { return q.rule->key == r.key; });
        CHECK_MSG(it != f.end() && it->error.empty() && !it->about.empty(), r.key + (it == f.end() ? " missing" : ": " + it->error));
        if (it == f.end()) continue;
        for (const bool demo : { false, true }) {
            std::vector<std::string> l = it->draw;
            if (demo) l.insert(l.end(), it->demo.begin(), it->demo.end());
            std::string error;
            Schematic s = assistBlock(l, false, standardLibrary(), error);
            CHECK_MSG(error.empty(), r.key + ": " + error);
            if (!demo) continue;
            for (const HintFound& h : findHints(hints, standardLibrary(), s)) CHECK_MSG(h.mark.empty(), r.key + " is marked: " + h.mark);
            s.dt = 1e-6; s.secondsPerDiv = 1e-3;
            Engine g;
            g.restart(s);
            g.setRunning(true);
            g.simulate(2e-3);
            CHECK_MSG(g.error().empty(), r.key + ": " + g.error());
            for (const std::string& w : g.warnings()) CHECK_MSG(false, r.key + ": " + w);
            for (size_t i = 0; i < s.parts.size(); ++i)
                for (size_t k = i + 1; k < s.parts.size(); ++k) {   // nothing drawn over something else
                    const Box p = partBox(s.parts[i]), q = partBox(s.parts[k]);
                    const double w = std::min(p.x1, q.x1) - std::max(p.x0, q.x0), h = std::min(p.y1, q.y1) - std::max(p.y0, q.y0);
                    CHECK_MSG(w < 1.1 || h < 1.1 || s.parts[i].type == Part::Type::Ground || s.parts[k].type == Part::Type::Ground, r.key + ": " + s.parts[i].comp.id + " lies on " + s.parts[k].comp.id);
                }
        }
    }
}

TEST(blocks_do_what_they_say) {
    NEAR(probe(whole("divider 12V 5V"), 1e-4, 1e-4).mean(), 5, 0.1);
    NEAR(probe(whole("divider 9V 3V"), 1e-4, 1e-4).mean(), 3, 0.1);
    Seen r = probe(whole("low-pass 1 kHz"), 0.01, 0.002);          // at its limit the signal is 1/sqrt 2 (parts one can buy: 6 %)
    NEAR((r.hi - r.lo) / 2, 0.7071, 0.03);
    r = probe(whole("high-pass 5 kHz"), 0.01, 0.002);
    NEAR((r.hi - r.lo) / 2, 0.7071, 0.03);
    r = probe(whole("sallen-key 1 kHz"), 0.01, 0.002);
    NEAR((r.hi - r.lo) / 2, 0.72, 0.09);
    r = probe(whole("inverting 10"), 0.003, 0.002);
    NEAR((r.hi - r.lo) / 2, 5, 0.1);
    r = probe(whole("non-inverting 11"), 0.003, 0.002);
    NEAR((r.hi - r.lo) / 2, 5, 0.15);
    NEAR(probe(whole("7805"), 0.005, 0.001).mean(), 5, 0.1);
    NEAR(probe(whole("lm317 9V"), 0.005, 0.001).mean(), 9, 0.25);
    NEAR(probe(whole("zener"), 0.001, 0.001).mean(), 5.1, 0.2);
    r = probe(whole("bridge 12V"), 0.2, 0.02);
    NEAR(r.mean(), 15, 1);
    CHECK_MSG(r.hi - r.lo < 1.6, std::to_string(r.hi - r.lo));
    r = probe(whole("doubler"), 0.5, 0.02);
    CHECK_MSG(r.mean() > 8 && r.mean() < 10, std::to_string(r.mean()));
    r = probe(whole("555 blinker 1 kHz"), 0.01, 0.05, 4);
    NEAR(r.rises, 50, 6);
    r = probe(whole("transistor blinker 500 Hz"), 0.02, 0.1, 2.5);
    NEAR(r.rises, 50, 8);
    r = probe(whole("npn switch"), 0.002, 0.002);
    CHECK_MSG(r.lo < 0.3 && r.hi > 11.5, std::to_string(r.lo));
    r = probe(whole("mosfet switch"), 0.002, 0.002);
    CHECK_MSG(r.lo < 0.1 && r.hi > 11.5, std::to_string(r.lo));
    r = probe(whole("relay"), 0.02, 0.02);
    CHECK_MSG(r.hi < 13.5 && r.hi > 12, std::to_string(r.hi));   // the diode holds the jump
    r = probe(whole("transistor amplifier"), 0.5, 0.002);
    CHECK_MSG((r.hi - r.lo) / 2 > 0.4 && (r.hi - r.lo) / 2 < 1.6, std::to_string((r.hi - r.lo) / 2));
}

TEST(blocks_placed_from_the_search) {
    aitest::Person p;
    p.a.key('F', { true, false, false }, false);
    for (const char c : std::string("divider 12V 5V")) p.a.character(static_cast<unsigned>(c));
    CHECK(!p.a.ui.finder.rows.empty() && p.a.ui.finder.rows[0].type == kBlockRow);
    p.a.key(App::kEnter, {}, false);
    CHECK(p.a.ui.mode == Mode::Place && p.a.ui.placeModel == kPlaceBlock);
    const Rc c = p.a.layout().canvas;
    p.a.mouseMove(c.x0 + 300, c.y0 + 150, {});
    p.a.mouseDown(MouseButton::Left, c.x0 + 300, c.y0 + 150, {});
    p.a.mouseUp(MouseButton::Left, c.x0 + 300, c.y0 + 150, {});
    CHECK(p.a.ui.mode == Mode::Select);
    CHECK(p.part("R1") != nullptr && p.part("R2") != nullptr && p.part("V1") != nullptr);   // with its source: the sheet was empty
    CHECK(p.a.eng.error().empty());
    p.ticks(5);
    FrameDesk::run(p.a, "find", 0, 0);
    for (const char k : std::string("led 12v")) p.a.character(static_cast<unsigned>(k));
    p.a.key(App::kEnter, {}, false);
    p.a.mouseDown(MouseButton::Left, c.x0 + 700, c.y0 + 150, {});
    p.a.mouseUp(MouseButton::Left, c.x0 + 700, c.y0 + 150, {});
    CHECK(p.part("D1") != nullptr && p.part("V2") == nullptr);   // no second source
    p.a.key('Z', { true, false, false }, false);
    CHECK(p.part("D1") == nullptr && p.part("R2") != nullptr);   // one step
}
