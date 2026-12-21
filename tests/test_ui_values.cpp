// tests/test_ui_values.cpp - the table of values under the live scope as a person uses it: the usual numbers of every
// trace, + Add a value, a click on a row, the cursor lines' block, closing the blocks, and scrolling a full table.
#include "../src/app/app.h"
#include "../src/app/engine_channels.h"
#include "../src/app/page.h"
#include "../src/app/theme.h"
#include "../src/app/values.h"
#include "check.h"
using namespace ohm;
namespace {
struct Quiet : Host {
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc&, const std::string&) override {}
    void hideEdit() override {}
};
struct Person {
    Quiet h; App a{h};
    Person() { a.resize(1500, 900); }
    const Button* button(Act act, const std::string& key, const std::string& kind) {
        static UiLayout l;
        l = a.layout();
        for (const Button& b : l.buttons) if (b.act == act && b.key == key && b.kind == kind) return &b;
        return nullptr;
    }
    bool press(Act act, const std::string& key, const std::string& kind = "") {
        const Button* b = button(act, key, kind);
        if (b == nullptr) return false;
        const float x = (b->r.x0 + b->r.x1) / 2, y = (b->r.y0 + b->r.y1) / 2;
        a.mouseMove(x, y, {}); a.mouseDown(MouseButton::Left, x, y, {}); a.mouseUp(MouseButton::Left, x, y, {});
        return true;
    }
    std::vector<ValueBlock> blocks() { return valueBlocks(a.ui, a.ed.whole(), a.ed.probeIds(), nullptr); }
};
}  // namespace

TEST(values_table_use) {
    Person p;
    p.a.openExample("inverting-amp");
    UiLayout l = p.a.layout();
    CHECK(p.blocks().size() == 1 && p.blocks()[0].rows.size() == p.a.ed.probeIds().size());   // there without asking
    CHECK(l.plot.x1 > l.scope.x1 - 8);             // the plot has the whole width
    // A click on a trace's row opens its settings; + Add a value the list of values.
    const std::string id = p.a.ed.probeIds().front();
    CHECK(p.press(Act::Page, "page:open|ch:" + id, "row"));
    EQ(pageTopic(p.a.ui, p.a.ed), "ch:" + id);
    CHECK(p.press(Act::Page, "page:open|meas"));
    EQ(pageTopic(p.a.ui, p.a.ed), "meas");
    CHECK(p.press(Act::Page, "meas:add|freq", "item"));
    CHECK(p.a.ui.measures.size() == 1 && p.blocks().size() == 2);
    // The cursors get their own block; its cross hides the lines.
    p.a.ui.cursors.time = p.a.ui.cursors.volts = true;
    CHECK(p.blocks().size() == 3);
    CHECK(p.press(Act::Page, "cur:off"));
    CHECK(!p.a.ui.cursors.time && !p.a.ui.cursors.volts);
    // Hiding a trace keeps its row, so that the boxes stay where they are.
    const float boxes = p.button(Act::Channel, id, "") != nullptr ? p.button(Act::Channel, id, "")->r.y0 : 0;
    CHECK(p.press(Act::ChannelShow, id));
    CHECK(!channelFor(p.a.ed.whole(), id).shown && p.blocks()[0].rows[0].hidden && p.a.layout().plot.y1 < boxes);
    CHECK(p.press(Act::ChannelShow, id) && !p.blocks()[0].rows[0].hidden);
    // The usual numbers can go; without any value the plot takes the room.
    const float before = p.a.layout().plot.h();
    CHECK(p.press(Act::Page, "page:values"));
    CHECK(p.press(Act::MeasureRemove, "0"));
    CHECK(p.blocks().empty() && p.a.layout().plot.h() > before && p.a.layout().values.h() == 0);
}

TEST(values_table_scroll) {   // more rows than fit: the plot keeps its share, the wheel shows the rest
    Person p;
    p.a.openExample("inverting-amp");
    const std::string id = p.a.ed.probeIds().front();
    for (const char* k : {"max", "min", "pkpk", "top", "base", "amp", "mean", "freq"}) p.a.ui.measures.push_back({k, id, ""});
    p.a.ui.cursors.time = p.a.ui.cursors.volts = true;
    UiLayout l = p.a.layout();
    CHECK(l.valuesOver > 0 && l.plot.h() > l.values.h());
    CHECK(p.button(Act::MeasureRemove, "7", "") == nullptr);   // out of sight: nothing to press there
    for (const Button& b : l.buttons)
        if (b.kind == "row") CHECK(b.r.y0 >= l.values.y0 - 1 && b.r.y1 <= l.values.y1 + 1);
    const float x = (l.values.x0 + l.values.x1) / 2, y = (l.values.y0 + l.values.y1) / 2;
    p.a.wheel(x, y, -1, {});
    CHECK(p.a.ui.valuesScroll > 0);
    for (int i = 0; i < 9; ++i) p.a.wheel(x, y, -1, {});
    CHECK(p.a.ui.valuesScroll == p.a.layout().valuesOver && p.button(Act::MeasureRemove, "7", "") != nullptr);
    for (int i = 0; i < 9; ++i) p.a.wheel(x, y, 1, {});
    CHECK(p.a.ui.valuesScroll == 0);
    // Beside each other where there is room, below each other where there is not.
    std::vector<ValueBlock> wide = p.blocks(), narrow = p.blocks();
    CHECK(placeValues(wide, 1500) < placeValues(narrow, 500));
    CHECK(wide[1].r.x0 > wide[0].r.x1 && narrow[1].r.y0 >= narrow[0].r.y1);
}
