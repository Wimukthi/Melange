// tests/test_layouts.cpp - the named layouts of the View menu: their files, their windows on the monitors, the panels.
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "../src/app/app_internal.h"
#include "../src/app/layouts.h"
#include "check.h"

using namespace ohm;

namespace {

struct Fake : Host {
    std::string saved, wrong;
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc&, const std::string&) override {}
    void hideEdit() override {}
    std::string saveLayout(const std::string& n) override {
        saved = n;
        return wrong;
    }
};

std::vector<NamedLayout> shipped() {
    std::vector<NamedLayout> l;
    std::vector<std::string> warnings;
    readLayouts(MELANGE_SOURCE "/layouts", l, warnings);
    CHECK(warnings.empty());
    return l;
}

const std::vector<ScreenRect> kTwo = {{0, 0, 2560, 1400}, {2560, 0, 1920, 1040}};

}  // namespace

TEST(layout_files) {   // those of the program: every one readable, in order, each with its few words
    const std::vector<NamedLayout> l = shipped();
    CHECK(l.size() == 5 && l[0].name == "Standard" && l.back().name == "Two monitors");
    const Docks d = l[0].layout.docks, fresh;
    for (const Surface p : kPanels) CHECK(d.of(p).side == fresh.of(p).side && d.of(p).width == fresh.of(p).width);
    for (const NamedLayout& n : l) {
        CHECK(!n.own() && !n.about.empty());
        NamedLayout back;
        CHECK(parseNamed(formatNamed(n), back));
        EQ(formatNamed(back), formatNamed(n));
    }
    NamedLayout bad;
    CHECK(!parseNamed("Melange layout 2\non scope 0 0 0 100 50\n", bad) && !parseNamed("Melange layout 2\non sofa 1 0 0 50 50\n", bad) &&
          !parseNamed("Melange layout 2\non scope 2 60 0 60 50\n", bad) && !parseNamed("hello\n", bad));
}

TEST(layout_two_monitors) {   // the scope and the analyses fill the other screen; without one they dock
    const NamedLayout n = shipped().back();
    int missing = 9;
    SavedLayout l = placedOn(n, kTwo, missing);
    CHECK(missing == 0 && l.docks.floating(Surface::Scope) && l.docks.floating(Surface::Tabs) && !l.docks.floating(Surface::Props));
    CHECK(l.places[1].x == 2560 && l.places[1].y == 0 && l.places[1].w == 1920 && l.places[1].h == 520);
    CHECK(l.places[3].x == 2560 && l.places[3].y == 520 && l.places[3].w == 1920 && l.places[3].h == 520);
    l = placedOn(n, {kTwo[0]}, missing);
    CHECK(missing == 2 && l.docks.scope.side == Dock::Bottom && l.docks.tabs.side == Dock::Beside && l.docks.moved == tabBit(Tab::Results));
}

TEST(layout_window_kept) {   // a window's place is kept as a part of its monitor, and comes back there
    const ScreenRect w = {2660, 104, 960, 520};
    const NamedLayout::On o = placeAsOn(Surface::Props, w, kTwo);
    CHECK(o.monitor == 2);
    NamedLayout n;
    n.layout.docks.props.side = Dock::Float;
    n.on = {o};
    NamedLayout back;
    CHECK(parseNamed(formatNamed(n), back));
    int missing = 0;
    const ScreenRect r = placedOn(back, kTwo, missing).places[2];
    CHECK(std::abs(r.x - w.x) <= 1 && std::abs(r.y - w.y) <= 1 && std::abs(r.w - w.w) <= 1 && std::abs(r.h - w.h) <= 1);
    // Half off the screen: kept, wholly on it.
    const NamedLayout::On edge = placeAsOn(Surface::Props, {-300, 1300, 600, 700}, {kTwo[0]});
    CHECK(edge.x == 0 && edge.y + edge.h <= 100.001 && edge.w > 20);
}

TEST(layout_arranged) {   // applied: the panels move, the circuit is shown whole, the shown tab stays reachable
    Fake h;
    App a(h);
    a.resize(1600, 1000);
    a.command(Act::TabResults);
    for (const NamedLayout& n : shipped()) {
        int missing = 0;
        const SavedLayout l = placedOn(n, kTwo, missing);
        FrameDesk::arrange(a, l.docks, l.scopeShare);
        const UiLayout u = a.layout();
        CHECK(u.canvas.w() > 300 && u.canvas.h() > 200);
        CHECK(tabShown(a.ui, Tab::Scope) || a.ui.docks.moved == 0);
        for (const Part& p : a.ed.doc().parts) CHECK(u.canvas.has(a.ui.sx(p.pos.x), a.ui.sy(p.pos.y)));
    }
    CHECK(a.ui.docks.moved == tabBit(Tab::Results) && a.ui.tab == Tab::Scope);
}

TEST(layout_named) {   // the box takes a name; one that cannot be stays, with the reason
    Fake h;
    App a(h);
    a.resize(1600, 1000);
    FrameDesk::nameLayout(a);
    CHECK(a.ui.editPart == kSettingEdit && !a.ui.edit.hint.empty());
    h.wrong = "no";
    a.editDone(" Bench ", true);
    CHECK(h.saved == "Bench" && a.ui.editPart == kSettingEdit && a.ui.edit.error == "no");
    h.wrong.clear();
    a.editDone("Bench", true);
    CHECK(a.ui.editPart < 0 && !a.ui.messageIsError);
    const std::vector<NamedLayout> l = shipped();
    CHECK(layoutNameError("Bench", l).empty() && !layoutNameError("Standard", l).empty() && !layoutNameError("a/b", l).empty());
}

TEST(layout_own_files) {   // the person's own come after the program's, and replace one of the same name
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "melange-layout-test";
    std::filesystem::create_directories(dir);
    NamedLayout n;
    n.layout.scopeShare = 0.5f;
    std::ofstream(dir / "Bench.ini", std::ios::binary) << formatNamed(n);
    std::ofstream(dir / "Broken.ini", std::ios::binary) << "nothing\n";
    std::vector<NamedLayout> l = shipped();
    std::vector<std::string> warnings;
    readLayouts(dir.string(), l, warnings);
    readLayouts(dir.string(), l, warnings);
    CHECK(l.size() == 6 && l.back().name == "Bench" && l.back().own() && l.back().layout.scopeShare == 0.5f && warnings.size() == 2);
    std::filesystem::remove(dir / "Bench.ini");
    std::filesystem::remove(dir / "Broken.ini");
    std::filesystem::remove(dir);
}
