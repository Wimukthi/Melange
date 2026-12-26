// tests/test_ui_ai.cpp - the page AI of the settings; the component editor with the AI set up there: the datasheet, the question before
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
    const Button* row(const std::string& k) { static std::vector<Button> all; all = settingsGeom(a.ui).buttons; for (const Button& b : all) if (b.key == k) return &b; return nullptr; }
    bool set(const std::string& k) { const Button* b = row(k); if (b == nullptr) return false; click(b->r); return true; }
    void click(const Rc& r) { const float x = (r.x0 + r.x1) / 2, y = (r.y0 + r.y1) / 2; a.mouseMove(x, y, {}); a.mouseDown(MouseButton::Left, x, y, {}); a.mouseUp(MouseButton::Left, x, y, {}); }
    void typeSet(const std::string& k, const std::string& text) { CHECK_MSG(set(k), k); a.editDone(text, false); }
    void menu(const std::string& label) {
        for (float y = a.ui.menu.y - 700; y < a.ui.menu.y + 700; y += 5)   // as the mouse finds it
            if (const int k = menuItemAt(a.ui, a.ui.menu.x + 30, y); k >= 0 && a.ui.menu.items[static_cast<size_t>(k)].label == label) return click({ a.ui.menu.x + 29, y - 1, a.ui.menu.x + 31, y + 1 });
        CHECK_MSG(false, "no entry " + label);
    }
    void provider(const std::string& name) { a.openSettings("AI"); set("aiProvider"); menu(name); }
    void back() { set(""); a.command(Act::NewComponent); form("ask"); }
    AiSetup& ai() { return a.ui.ai; }
    void type(const std::string& k, const std::string& text) { CHECK_MSG(form(k), k); a.editDone(text, false); }
    void answer(const std::string& text, const std::string& error = "") { AiNews n; n.run = t().run; n.done = true; n.text = text; n.error = error; n.tokensIn = 60000; n.tokensOut = 5000; FrameDesk::aiNews(a, n); a.waitForJobs(); }
};
bool has(const std::string& s, const std::string& t) { return s.find(t) != std::string::npos; }
const char kGood[] = "MELANGE COMPONENT\nkind = Op-amp\nname = OPA1656\ngbw = 53 ; page 5\nsr = 24 ; page 5\niq = 3.9 ; guess\nvs = 36 ; page 5\nEND\n";
}  // namespace

const char kClaude[] = "Anthropic (Claude)";

TEST(ui_ai_settings_page) {
    Person p; p.a.openSettings("AI"); CHECK(p.row("aiProvider") != nullptr && p.row("aiKey") == nullptr && p.row("aitest") == nullptr);
    CHECK(p.set("aiProvider") && p.a.ui.menu.open && p.a.ui.menu.items.size() == 13 && p.a.ui.menu.items.back().checked); p.menu(kClaude);
    EQ(p.a.ui.prefs.aiProvider, kClaude); EQ(p.a.ui.prefs.aiModel, "claude-opus-5-6"); EQ(p.a.ui.prefs.aiAddress, "https://api.anthropic.com/v1/messages"); CHECK(p.h.saved == 1 && p.a.ui.settings.open);
    p.set("aitest"); CHECK(p.h.asked.empty() && p.ai().bad && has(p.ai().says, "key"));
    p.typeSet("aiKey", "two words"); CHECK(p.a.ui.messageIsError && !p.ai().keyKept); p.typeSet("aiKey", " sk-test-1234 \n"); EQ(p.h.keys["api.anthropic.com"], "sk-test-1234"); CHECK(p.ai().keyKept);
    CHECK(formatIni(settingsIni(p.a.ui.prefs)).find("sk-test") == std::string::npos);
    p.set("aiKey"); EQ(p.h.box, ""); p.a.editDone("", false); CHECK(p.ai().keyKept);   // nothing typed: as it was, and never shown
    p.set("aitest"); CHECK(p.h.asked.size() == 1 && p.ai().run == 1 && p.row("aistop") != nullptr && p.row("aitest") == nullptr && has(p.h.asked[0].rest, "one word OK"));
    AiNews n; n.run = 1; n.done = true; n.text = "OK"; n.seconds = 1.23; FrameDesk::aiNews(p.a, n); CHECK(!p.ai().bad && has(p.ai().says, "It works: claude-opus-5-6 answered in 1.2 s"));
    p.set("aitest"); n.run = 2; n.error = "The key was not accepted."; FrameDesk::aiNews(p.a, n); CHECK(p.ai().bad && has(p.ai().says, "not accepted"));
    p.set("aitest"); p.set("aistop"); CHECK(p.h.stops == 1 && p.ai().run == 0); n.run = 3; n.error.clear(); FrameDesk::aiNews(p.a, n); CHECK(p.ai().says.empty());   // came too late
    p.set("aiforget"); CHECK(!p.ai().keyKept && p.h.keys.empty());
}
TEST(ui_ai_models_of_any_provider) {
    Person p; p.provider("OpenAI"); p.typeSet("aiKey", "sk-other-key"); CHECK(p.a.ui.prefs.aiModel.empty()); p.set("aitest"); CHECK(p.ai().bad && has(p.ai().says, "model"));
    p.set("aimodels"); CHECK(p.h.asked.size() == 1 && p.h.asked[0].list); std::string list = "{\"data\":["; for (int k = 0; k < 60; ++k) list += std::string(k > 0 ? "," : "") + "{\"id\":\"model-" + std::to_string(k) + "\"}"; list += "]}";
    AiNews n; n.run = 1; n.done = true; n.text = list; FrameDesk::aiNews(p.a, n); CHECK(p.ai().models.size() == 60 && has(p.ai().says, "60 models") && p.row("aiFind") != nullptr);
    const SettingsGeom g = settingsGeom(p.a.ui); CHECK(g.total == 60 && g.capacity > 4 && g.capacity < 20); p.a.wheel(g.list.x0 + 20, g.list.y0 + 20, -1, {}); CHECK(settingsGeom(p.a.ui).top == 3);
    p.typeSet("aiFind", "EL-5"); CHECK(settingsGeom(p.a.ui).total == 11); CHECK(p.set("model-52")); EQ(p.a.ui.prefs.aiModel, "model-52"); CHECK(p.ai().models.size() == 60);
    p.set("aitest"); CHECK(p.h.asked.size() == 2 && p.h.asked[1].model == "model-52" && p.h.asked[1].keyHost == "api.openai.com"); p.set("aistop");
    p.provider("Another provider"); CHECK(!p.ai().keyKept && p.ai().models.empty()); p.set("aiKey"); CHECK(p.ai().bad && has(p.ai().says, "address"));
    p.typeSet("aiAddress", "http://my-server:8080"); CHECK(p.a.ui.messageIsError && has(p.a.ui.message, "https") && p.a.ui.prefs.aiAddress.empty());
    p.typeSet("aiAddress", "api.example.com"); EQ(p.a.ui.prefs.aiAddress, "https://api.example.com/v1/chat/completions"); p.typeSet("aiKey", "key-of-it"); p.typeSet("aiModel", "big"); EQ(p.h.keys["api.example.com"], "key-of-it");
    p.typeSet("aiAddress", "https://elsewhere.example.com/v1"); CHECK(!p.ai().keyKept);   // the key does not go along
    p.provider("OpenAI"); CHECK(p.ai().keyKept); p.provider("None"); CHECK(p.a.ui.prefs.aiProvider.empty() && chosenAi(p.a.ui).name.empty());
}
TEST(ui_ai_service_asked) {
    Person p; CHECK(p.button("question") != nullptr && p.button("aiask") == nullptr); p.form("who"); CHECK(p.a.ui.menu.items.size() == 2); p.menu("Set up an AI that Melange asks\xE2\x80\xA6");
    CHECK(p.a.ui.settings.open && p.f().open && p.a.ui.dialogs.active == Surface::Settings); p.set("aiProvider"); p.menu(kClaude); p.a.key(App::kEscape, {}, false); CHECK(p.f().open && p.f().ask && !p.a.ui.settings.open && p.a.ui.dialogs.active == Surface::Component);   // back again
    CHECK(p.button("question") == nullptr && p.button("aisettings") != nullptr && p.button("aiask") == nullptr); p.form("aisettings"); p.typeSet("aiKey", "sk-test-1234"); p.set(""); CHECK(p.f().open && p.button("aiask") != nullptr);
    p.form("aiask"); CHECK(p.a.ui.messageIsError && has(p.a.ui.message, "datasheet first") && p.t().confirm == 0); p.form("pdf"); CHECK(p.t().sheet != nullptr && p.h.asked.empty());
    p.type("part", "OPA1656"); p.form("aiask"); CHECK(p.t().confirm == 1 && p.h.asked.empty() && p.button("aisend") != nullptr && p.button("aiask") == nullptr);
    p.form("aino"); CHECK(p.t().confirm == 0 && p.h.asked.empty()); p.form("aiask"); p.form("aisend");
    CHECK(p.h.asked.size() == 1 && p.t().run == 1 && p.button("aistop") != nullptr && p.button("aisend") == nullptr);
    CHECK(has(p.h.asked[0].rest, "the OPA1656") && has(p.h.asked[0].rest, "application/pdf") && !has(p.h.asked[0].rest, "sk-test")); EQ(p.h.asked[0].url, "https://api.anthropic.com/v1/messages");
    p.a.openSettings("AI"); p.set("aitest"); CHECK(p.h.asked.size() == 1 && has(p.ai().says, "still reading")); p.back(); CHECK(p.t().run == 1);
    AiNews n; n.run = 1; n.letters = 120; n.seconds = 9; FrameDesk::aiNews(p.a, n); CHECK(p.t().letters == 120 && p.t().run == 1);
    p.answer(kGood); CHECK(!p.f().ask && p.f().d.ready() && p.f().d.kind == "Op-amp" && p.t().run == 0 && has(p.f().told, "about $0.34") && has(p.f().told, "1 guessed"));
    p.form("ask"); p.form("who"); p.menu("Any AI chat, by copy and paste"); CHECK(p.button("question") != nullptr && p.a.ui.prefs.aiByHand == 1); p.form("who"); p.menu("Anthropic (Claude): claude-opus-5-6"); CHECK(p.button("question") == nullptr);
}
TEST(ui_ai_errors_stop_and_correction) {
    Person p; p.h.keys["api.anthropic.com"] = "k123"; p.provider(kClaude); p.back(); p.form("pdf"); p.form("aiask"); p.form("aisend");
    p.answer("", "The key was not accepted."); CHECK(p.f().ask && has(p.t().error, "not accepted") && has(p.t().error, "$") && p.f().d.kind.empty());
    p.form("aiask"); CHECK(p.t().confirm == 1); p.form("aisend"); p.answer("Sorry, I see no datasheet \xC2\xB5"); CHECK(has(p.t().error, "Sorry, I see no datasheet") && p.f().ask);
    p.form("aiask"); p.form("aisend"); const int run = p.t().run; p.form("aistop"); CHECK(p.h.stops == 1 && p.t().run == 0 && has(p.t().error, "Stopped"));
    AiNews late; late.run = run; late.done = true; late.text = kGood; FrameDesk::aiNews(p.a, late); CHECK(p.f().d.kind.empty());   // came too late
    p.form("aiask"); p.form("aisend"); p.answer("MELANGE COMPONENT\nkind = Diode\nname = D77\nvfb = 0.3 ; page 2\ntrr = quick\nEND"); CHECK(p.f().ask && p.button("aicorrect") != nullptr);
    p.form("aicorrect"); CHECK(p.t().confirm == 2); p.form("aisend"); CHECK(has(p.h.asked.back().rest, "\"assistant\"") && has(p.h.asked.back().rest, "- trr = quick") && has(p.h.asked.back().rest, "kind = Diode"));
    p.form("close"); p.answer("MELANGE COMPONENT\nkind = Diode\nvfa = 0.22 ; page 2\nvfb = 0.3 ; page 2\ntrr = not given\nEND"); CHECK(!p.f().open && p.f().d.ready() && has(p.a.ui.message, "D77") && !p.a.ui.messageIsError);
    p.a.command(Act::NewComponent); p.form("ask"); p.form("aiask"); p.form("aisend"); p.form("clear"); const int stops = p.h.stops; CHECK(p.t().run == 0 && p.t().sheet == nullptr);
    late.run = static_cast<int>(p.h.asked.size()); late.done = false; FrameDesk::aiNews(p.a, late); CHECK(p.h.stops == stops + 1);   // nobody waits for it any more
}
TEST(ui_ai_on_this_computer) {
    Person p; p.provider("This PC: LM Studio"); EQ(p.a.ui.prefs.aiAddress, "http://127.0.0.1:1234/v1/chat/completions"); p.typeSet("aiAddress", "localhost:5555"); p.back();
    p.form("pdf"); p.form("aiask"); CHECK(p.t().confirm == 0 && p.h.asked.size() == 1 && has(p.h.asked[0].rest, "=== page 30 ===") && !has(p.h.asked[0].rest, "application/pdf"));   // asks at once
    EQ(p.h.asked[0].url, "http://localhost:5555/v1/chat/completions"); p.answer(kGood); CHECK(p.f().d.ready() && !has(p.f().told, "cost"));
    p.a.openSettings("AI"); p.typeSet("aiAddress", ""); CHECK(has(p.a.ui.prefs.aiAddress, "127.0.0.1:1234")); p.back(); p.h.pdf.pages.assign(3, ""); p.form("pdf"); CHECK(p.a.ui.messageIsError && has(p.a.ui.message, "no text"));
    p.h.pdf.error = "x is not a PDF"; const auto before = p.t().sheet; p.form("pdf"); CHECK(p.a.ui.messageIsError && p.t().sheet == before);
}
template <class G> void apart(const G& g, const std::string& what) {
    for (size_t i = 0; i < g.buttons.size(); ++i) {
        const Rc& r = g.buttons[i].r;
        CHECK_MSG(r.w() > 20 && r.h() > 16 && r.x0 >= g.box.x0 && r.x1 <= g.box.x1 && r.y0 >= g.box.y0 && r.y1 <= g.box.y1, g.buttons[i].key + " " + what);
        for (size_t j = i + 1; j < g.buttons.size(); ++j) { const Rc& q = g.buttons[j].r; CHECK_MSG(r.x1 <= q.x0 || q.x1 <= r.x0 || r.y1 <= q.y0 || q.y1 <= r.y0, g.buttons[i].key + " over " + g.buttons[j].key + " " + what); }
    }
}
TEST(ui_ai_layout) {
    Person p; p.form("pdf");
    for (const char* who : { kClaude, "This PC: Ollama" }) for (int state = 0; state < 5; ++state) for (const auto& [w, h] : { std::pair{ 1600.0f, 960.0f }, { 980.0f, 590.0f }, { 780.0f, 450.0f } }) {
        p.a.resizeSurface(Surface::Component, w, h); p.a.resizeSurface(Surface::Settings, std::max(w - 140, 720.0f), std::max(h - 60, 500.0f)); FrameDesk::aiProvider(p.a, who); p.ai().keyKept = state > 0; p.t().confirm = state == 2; p.t().run = state == 3; p.f().answered = state == 4; p.f().problems = { "x" };
        const ComponentGeom g = componentGeom(p.a.ui); CHECK_MSG(g.help.h() >= 36, std::to_string(h) + " " + std::to_string(g.help.h())); apart(g, std::to_string(w));
        p.t().run = 0; p.ai().run = state == 3; if (state > 1) p.ai().models.assign(state == 2 ? 2 : 100, "m");
        for (size_t k = 0; k < settingPages().size(); ++k) if (settingPages()[k] == "AI") p.a.ui.settings.page = static_cast<int>(k);
        const SettingsGeom s = settingsGeom(p.a.ui); apart(s, "settings " + std::to_string(w)); CHECK(s.text.h() >= 50 && (state < 2 || s.capacity >= 2)); p.ai().run = 0;
    }
}
