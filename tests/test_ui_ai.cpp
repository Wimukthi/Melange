// tests/test_ui_ai.cpp - the component editor with an AI service: chosen, the datasheet, the key, the question before
// anything is sent, the answer taken, stopped, corrected; the layout of the page.
#include "../src/app/app.h"
#include "../src/app/app_internal.h"
#include "../src/app/component_geom.h"
#include "check.h"
#include <fstream>
#include <sstream>
using namespace ohm;
namespace {
struct Fake : Host {
    std::string box; Datasheet pdf; std::map<std::string, std::string> keys; std::vector<AiAsk> asked; int stops = 0, saved = 0;
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc&, const std::string& t) override { box = t; }
    void hideEdit() override {}
    void settingsChanged() override { ++saved; }
    std::string modelText(ModelFrom from, const std::string&) override {
        if (from != ModelFrom::Question && from != ModelFrom::Services) return {};
        std::ifstream in(std::string(MELANGE_SOURCE) + (from == ModelFrom::Question ? "/lib/AI question.txt" : "/lib/AI services.txt"), std::ios::binary); std::ostringstream s; s << in.rdbuf(); return s.str();
    }
    Datasheet askDatasheet() override { return pdf; }
    bool keyKept(const std::string& host) override { return keys.count(host) != 0; }
    std::string keepKey(const std::string& host, const std::string& key) override { if (key.empty()) keys.erase(host); else keys[host] = key; return {}; }
    int askAi(const AiAsk& q) override { asked.push_back(q); return static_cast<int>(asked.size()); }
    void stopAi() override { ++stops; }
};
struct Person {
    Fake h; App a{h};
    Person() { h.pdf.name = "opa.pdf"; h.pdf.bytes = "%PDF-1.4 x"; h.pdf.pages.assign(30, "GBW 53 MHz typical and much more text"); a.resize(1600, 1000); a.newFile(); a.command(Act::NewComponent); form("ask"); }
    ComponentForm& f() { return a.ui.component; }
    AiDesk& t() { return a.ui.component.ai; }
    const Button* button(const std::string& k) { static std::vector<Button> all; all = componentGeom(a.ui).buttons; for (const Button& b : all) if (b.key == k) return &b; return nullptr; }
    bool form(const std::string& k) { const Button* b = button(k); if (b == nullptr) return false; const float x = (b->r.x0 + b->r.x1) / 2, y = (b->r.y0 + b->r.y1) / 2; a.mouseMove(x, y, {}); a.mouseDown(MouseButton::Left, x, y, {}); a.mouseUp(MouseButton::Left, x, y, {}); return true; }
    void who(int k) { FrameDesk::formDo(a, "who:" + std::to_string(k)); }
    void type(const std::string& k, const std::string& text) { CHECK_MSG(form(k), k); a.editDone(text, false); }
    void answer(const std::string& text, const std::string& error = "") { AiNews n; n.run = t().run; n.done = true; n.text = text; n.error = error; n.tokensIn = 60000; n.tokensOut = 5000; FrameDesk::aiNews(a, n); a.waitForJobs(); }
};
bool has(const std::string& s, const std::string& t) { return s.find(t) != std::string::npos; }
const char kGood[] = "MELANGE COMPONENT\nkind = Op-amp\nname = OPA1656\ngbw = 53 ; page 5\nsr = 24 ; page 5\niq = 3.9 ; guess\nvs = 36 ; page 5\nEND\n";
}  // namespace

TEST(ui_ai_service_asked) {
    Person p; CHECK(p.t().services.size() == 3 && p.t().service() == nullptr && p.button("question") != nullptr && p.button("aiask") == nullptr);
    CHECK(p.form("who") && p.a.ui.menu.open && p.a.ui.menu.items.size() == 4 && p.a.ui.menu.items[0].checked); p.a.ui.menu.open = false;
    p.who(0); CHECK(p.t().service() != nullptr && p.button("question") == nullptr); EQ(p.a.ui.prefs.aiService, "Claude Opus 5.6"); CHECK(p.h.saved == 1);
    p.form("aiask"); CHECK(p.a.ui.messageIsError && has(p.a.ui.message, "datasheet first") && p.t().confirm == 0);
    p.form("pdf"); CHECK(p.t().sheet != nullptr && p.h.asked.empty()); p.form("aiask"); CHECK(p.a.ui.messageIsError && has(p.a.ui.message, "key for api.anthropic.com"));
    p.type("aikey", "two words"); CHECK(p.a.ui.messageIsError && !p.t().keyKept); p.type("aikey", " sk-test-1234 \n"); EQ(p.h.keys["api.anthropic.com"], "sk-test-1234"); CHECK(p.t().keyKept);
    p.form("aikey"); EQ(p.h.box, ""); p.a.editDone("", false); CHECK(p.t().keyKept);   // nothing typed: as it was, and never shown
    p.type("part", "OPA1656"); p.form("aiask"); CHECK(p.t().confirm == 1 && p.h.asked.empty() && p.button("aisend") != nullptr && p.button("aiask") == nullptr);
    p.form("aino"); CHECK(p.t().confirm == 0 && p.h.asked.empty()); p.form("aiask"); p.form("aisend");
    CHECK(p.h.asked.size() == 1 && p.t().run == 1 && p.button("aistop") != nullptr && p.button("aisend") == nullptr);
    CHECK(has(p.h.asked[0].rest, "the OPA1656") && has(p.h.asked[0].rest, "application/pdf") && !has(p.h.asked[0].rest, "sk-test")); EQ(p.h.asked[0].url, "https://api.anthropic.com/v1/messages");
    AiNews n; n.run = 1; n.letters = 120; n.seconds = 9; FrameDesk::aiNews(p.a, n); CHECK(p.t().letters == 120 && p.t().run == 1);
    p.answer(kGood); CHECK(!p.f().ask && p.f().d.ready() && p.f().d.kind == "Op-amp" && p.t().run == 0 && has(p.f().told, "about $0.34") && has(p.f().told, "1 guessed"));
}
TEST(ui_ai_errors_stop_and_correction) {
    Person p; p.h.keys["api.anthropic.com"] = "k123"; p.who(1); CHECK(p.t().keyKept && has(p.t().service()->model, "sonnet")); p.form("pdf"); p.form("aiask"); p.form("aisend");
    p.answer("", "The key was not accepted."); CHECK(p.f().ask && has(p.t().error, "not accepted") && has(p.t().error, "$") && p.f().d.kind.empty());
    p.form("aiask"); CHECK(p.t().confirm == 1); p.form("aisend"); p.answer("Sorry, I see no datasheet \xC2\xB5"); CHECK(has(p.t().error, "Sorry, I see no datasheet") && p.f().ask);
    p.form("aiask"); p.form("aisend"); const int run = p.t().run; p.form("aistop"); CHECK(p.h.stops == 1 && p.t().run == 0 && has(p.t().error, "Stopped"));
    AiNews late; late.run = run; late.done = true; late.text = kGood; FrameDesk::aiNews(p.a, late); CHECK(p.f().d.kind.empty());   // came too late
    p.form("aiask"); p.form("aisend"); p.answer("MELANGE COMPONENT\nkind = Diode\nname = D77\nvfb = 0.3 ; page 2\ntrr = quick\nEND"); CHECK(p.f().ask && p.button("aicorrect") != nullptr);
    p.form("aicorrect"); CHECK(p.t().confirm == 2); p.form("aisend"); CHECK(has(p.h.asked.back().rest, "\"assistant\"") && has(p.h.asked.back().rest, "- trr = quick") && has(p.h.asked.back().rest, "kind = Diode"));
    p.form("close"); p.answer("MELANGE COMPONENT\nkind = Diode\nvfa = 0.22 ; page 2\nvfb = 0.3 ; page 2\ntrr = not given\nEND"); CHECK(!p.f().open && p.f().d.ready() && has(p.a.ui.message, "D77") && !p.a.ui.messageIsError);
    p.a.command(Act::NewComponent); p.form("ask"); p.form("aiask"); p.form("aisend"); p.form("clear"); const int stops = p.h.stops; CHECK(p.t().run == 0 && p.t().sheet == nullptr);
    late.run = static_cast<int>(p.h.asked.size()); late.done = false; FrameDesk::aiNews(p.a, late); CHECK(p.h.stops == stops + 1);   // nobody waits for it any more
    p.a.tick(0.02); CHECK(p.t().service() != nullptr && p.t().keyKept); p.form("aiforget"); CHECK(!p.t().keyKept && p.h.keys.empty());
}
TEST(ui_ai_on_this_computer) {
    Person p; p.who(2); p.type("aiurl", "http://my-server:8080"); CHECK(p.a.ui.messageIsError && has(p.a.ui.message, "https")); p.type("aiurl", "localhost:1234");
    EQ(p.t().url, "http://localhost:1234/v1/chat/completions"); EQ(p.a.ui.prefs.aiAddress, p.t().url);
    p.form("pdf"); p.form("aiask"); CHECK(p.t().confirm == 0 && p.h.asked.size() == 1 && has(p.h.asked[0].rest, "=== page 30 ===") && !has(p.h.asked[0].rest, "application/pdf"));   // asks at once
    p.answer(kGood); CHECK(p.f().d.ready() && !has(p.f().told, "cost"));
    p.form("ask"); p.type("aiurl", ""); CHECK(has(p.t().url, "127.0.0.1:8080")); p.h.pdf.pages.assign(3, ""); p.form("pdf"); CHECK(p.a.ui.messageIsError && has(p.a.ui.message, "no text"));
    p.h.pdf.error = "x is not a PDF"; const auto before = p.t().sheet; p.form("pdf"); CHECK(p.a.ui.messageIsError && p.t().sheet == before);
}
TEST(ui_ai_layout) {
    Person p; p.form("pdf");
    for (const int who : { 0, 2 }) for (int state = 0; state < 5; ++state) for (const auto& [w, h] : { std::pair{ 1600.0f, 1000.0f }, { 1000.0f, 640.0f }, { 800.0f, 500.0f } }) {
        p.a.resize(w, h); p.who(who); p.t().keyKept = state > 0; p.t().confirm = state == 2; p.t().run = state == 3; p.f().answered = state == 4; p.f().problems = { "x" };
        const ComponentGeom g = componentGeom(p.a.ui); CHECK_MSG(g.help.h() >= 36, std::to_string(h) + " " + std::to_string(g.help.h()));
        for (size_t i = 0; i < g.buttons.size(); ++i) {
            const Rc& r = g.buttons[i].r;
            CHECK_MSG(r.w() > 20 && r.h() > 16 && r.x0 >= g.box.x0 && r.x1 <= g.box.x1 && r.y0 >= g.box.y0 && r.y1 <= g.box.y1, g.buttons[i].key + " " + std::to_string(w));
            for (size_t j = i + 1; j < g.buttons.size(); ++j) { const Rc& q = g.buttons[j].r; CHECK_MSG(r.x1 <= q.x0 || q.x1 <= r.x0 || r.y1 <= q.y0 || q.y1 <= r.y0, g.buttons[i].key + " over " + g.buttons[j].key); }
        }
        p.t().run = 0;
    }
}
