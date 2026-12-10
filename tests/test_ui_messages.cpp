// tests/test_ui_messages.cpp - the Messages tab used the way a person does: the checks of the circuit kept in step
// with it, the log of files that could not be read, a row that names a part selecting it and bringing it into view,
// clearing, scrolling.
#include "../src/app/app.h"
#include "check.h"
#include <cmath>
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
    Person() { a.resize(1600, 1000); }
    void click(float x, float y, MouseButton b = MouseButton::Left) { a.mouseMove(x, y, {}); a.mouseDown(b, x, y, {}); a.mouseUp(b, x, y, {}); }
    const Button* find(Act act, const std::string& k = "") { static UiLayout l; l = a.layout(); for (auto& b : l.buttons) if (b.act == act && (k.empty() || b.key == k)) return &b; return nullptr; }
    bool press(Act act, const std::string& k = "") { const Button* b = find(act, k); if (b == nullptr || !b->enabled) return false; click((b->r.x0 + b->r.x1) / 2, (b->r.y0 + b->r.y1) / 2); return true; }
    int index(const std::string& id) { const auto& ps = a.ed.doc().parts; for (size_t k = 0; k < ps.size(); ++k) if (ps[k].comp.id == id) return static_cast<int>(k); return -1; }
};
}  // namespace

TEST(ui_messages_checks_and_parts) {
    Person p; p.a.openExample("rc-charge");
    CHECK(p.a.ui.checks.empty());
    const Button* tab = p.find(Act::TabMessages);
    CHECK(tab != nullptr && tab->label == "Messages");
    // a resistor dropped on its own: the check names it
    const Rc c = p.a.layout().canvas;
    p.a.key('R', {}, false);
    p.click(c.x0 + 60, c.y0 + 60);
    p.a.key(App::kEscape, {}, false);
    CHECK(p.a.ui.checks.size() == 1 && p.a.ui.checks[0].kind == LogEntry::Kind::Warning);
    const std::string id = partNamed(p.a.ui.checks[0].text, p.a.ed.doc());
    CHECK(!id.empty() && p.index(id) >= 0);
    CHECK(p.find(Act::TabMessages)->label == "Messages 1");
    CHECK(p.press(Act::TabMessages) && p.a.ui.tab == Tab::Messages);
    // pan far away, then the row brings the part back into the middle, selected
    p.a.ui.originX += 3000; p.a.ui.originY -= 2000;
    p.a.ed.clearSelection();
    const Button* row = p.find(Act::PickMessage, "0");
    CHECK(row != nullptr && row->kind == "warning" && row->tip.rfind("Click", 0) == 0);
    CHECK(p.press(Act::PickMessage, "0"));
    CHECK(p.a.ed.selectedParts().size() == 1 && p.a.ed.selectedParts()[0] == p.index(id));
    const Part& part = p.a.ed.doc().parts[static_cast<size_t>(p.index(id))];
    const Rc c2 = p.a.layout().canvas;
    NEAR(p.a.ui.sx(part.pos.x), (c2.x0 + c2.x1) / 2, 1.0); NEAR(p.a.ui.sy(part.pos.y), (c2.y0 + c2.y1) / 2, 1.0);
    // deleting it: the check goes away by itself
    p.a.key(App::kDelete, {}, false);
    CHECK(p.a.ui.checks.empty() && p.find(Act::PickMessage) == nullptr);
}

TEST(ui_messages_log_clear_scroll) {
    Person p; p.a.openExample("rc-charge");
    CHECK(!p.a.load("C:/no/such/folder/missing.ohm"));
    CHECK(!p.a.load("C:/no/such/folder/missing.ohm"));
    CHECK(p.a.ui.log.size() == 1 && p.a.ui.log[0].source == "File" && p.a.ui.messageIsError);   // the same line twice is kept once
    p.press(Act::TabMessages);
    const Button* row = p.find(Act::PickMessage, "0");
    CHECK(row != nullptr && row->kind == "error" && row->shortcut == "File" && row->tip.rfind("Click", 0) != 0);
    for (int k = 0; k < 60; ++k) p.a.note(LogEntry::Kind::Warning, "Library", "line " + std::to_string(k));
    CHECK(p.a.ui.log.size() == 61);
    const Button* first = p.find(Act::PickMessage);
    CHECK(first != nullptr && first->label == "line 59");   // newest first
    const Rc sc = p.a.layout().scope;
    p.a.wheel((sc.x0 + sc.x1) / 2, (sc.y0 + sc.y1) / 2, -2, {});
    CHECK(p.a.ui.logScroll == 6 && p.find(Act::PickMessage)->label == "line 53");
    CHECK(p.press(Act::ClearMessages) && p.a.ui.log.empty() && p.a.ui.logScroll == 0);
    CHECK(p.find(Act::ClearMessages) != nullptr && !p.find(Act::ClearMessages)->enabled);
}

TEST(part_named_in_text) {
    Schematic s;
    for (const char* id : {"R1", "R10", "C1"}) { Part p; p.comp.id = id; s.parts.push_back(p); }
    CHECK(partNamed("R10 has an unconnected pin", s) == "R10");
    CHECK(partNamed("cannot plot v(R1)", s) == "R1");
    CHECK(partNamed("R100 is not here", s).empty() && partNamed("", s).empty());
}
