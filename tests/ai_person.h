// tests/ai_person.h - a person at Melange with an AI set up, for the tests of the menu AI's features: a pretended window
// that keeps what would be sent, and the person's clicks and typing on the page in the right panel.  Nothing is sent.
#pragma once
#include "../src/app/app.h"
#include "../src/app/app_internal.h"
#include "../src/app/page.h"
#include "check.h"
#include <fstream>
#include <sstream>

namespace aitest {
using namespace ohm;

inline std::string fileText(const std::string& path) { std::ifstream in(path, std::ios::binary); std::ostringstream s; s << in.rdbuf(); return s.str(); }
inline bool has(const std::string& s, const std::string& t) { return s.find(t) != std::string::npos; }

struct Fake : Host {
    std::vector<AiAsk> asked;                   ///< every question sent, oldest first
    std::string box, copied, tips; bool editing = false, key = true; int stops = 0;
    std::string sketch, sketchTo;               ///< what the dialogs for sketches answer
    std::string askSketch() override { return sketch; }
    std::string askSaveSketch(const std::string& s) override { suggested = s; return sketchTo; }
    std::string suggested;
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc&, const std::string& t) override { editing = true; box = t; }
    void hideEdit() override { editing = false; }
    std::string saveTip(const std::string&, const std::string& t) override { tips += t + "\n"; return {}; }
    bool copyText(const std::string& t) override { copied = t; return true; }
    std::string modelText(ModelFrom from, const std::string& name) override {
        const std::string lib = std::string(MELANGE_SOURCE) + "/lib/";
        if (from == ModelFrom::Hints) return name == "own" ? tips : name == "own blocks" ? std::string() : fileText(lib + (name == "blocks" ? "Blocks.txt" : "Hints.txt"));
        return from == ModelFrom::Words ? fileText(lib + "AI " + name + ".txt") : from == ModelFrom::Services ? fileText(lib + "AI services.txt") : std::string();
    }
    bool keyKept(const std::string&) override { return key; }
    int askAi(const AiAsk& q) override { asked.push_back(q); return static_cast<int>(asked.size()); }
    void stopAi() override { ++stops; }
};

struct Person {
    Fake h; App a{h};
    /// The example (its key; "" an empty sheet), run for a moment, and a remote AI set up with its key.
    explicit Person(const std::string& example = "") {
        a.ui.prefs.aiProvider = "DeepSeek"; a.ui.prefs.aiModel = "test-model";
        a.resize(1600, 1000);
        if (example.empty()) a.newFile(); else a.openExample(example);
        FrameDesk::aiReady(a);
        ticks(40);
    }
    void ticks(int n) { for (int i = 0; i < n; ++i) a.tick(0.03); }
    AiWork& work() { return a.ui.room.work; }
    /// The whole page, also what is scrolled away.
    std::vector<PageItem> items() const { return pageOf(a.ui, a.ed, a.eng, { 0, 0, 300, 20000 }, true).items; }
    std::string page() const { std::string s; for (const PageItem& it : items()) s += it.text + (it.note.empty() ? "" : " (" + it.note + ")") + "\n"; return s; }
    const PageItem* item(const std::string& cmd) const { static std::vector<PageItem> all; all = items(); for (const PageItem& it : all) if (it.cmd == cmd) return &it; return nullptr; }
    void open(const std::string& feature) { FrameDesk::run(a, "ai:open|" + feature, 0, 0); }
    /// A button or chip of the page with this command, pressed as the mouse would; false: it is not there or is dim.
    bool press(const std::string& cmd) { const PageItem* it = item(cmd); if (it == nullptr || !it->enabled) return false; FrameDesk::run(a, cmd, 0, 0); return true; }
    /// Clicks the box "ai:KEY|what", types into it and presses Enter (or clicks elsewhere).  False: there is no such box.
    bool type(const std::string& what, const std::string& text, bool enter = true) { a.ui.pageScroll = 0; FrameDesk::run(a, "page:edit|" + what, 0, 0); if (!h.editing) return false; a.editDone(text, enter); return true; }
    /// Agrees to send when asked; the last question's request ("" when nothing was sent).
    std::string send() { const size_t before = h.asked.size(); if (work().confirm) (void)press("ai:send"); return work().run != 0 ? h.asked.back().rest : h.asked.size() > before ? h.asked.back().rest : std::string(); }
    /// The AI's answer (or why there is none) to the question under way.
    void answer(const std::string& text, const std::string& error = "") { AiNews n; n.run = work().run; n.done = true; n.text = text; n.error = error; n.seconds = 3; FrameDesk::aiNews(a, n); a.waitForJobs(); a.tick(0.03); }
    const Part* part(const std::string& id) const { for (const Part& p : a.ed.doc().parts) if (p.comp.id == id) return &p; return nullptr; }
};
}  // namespace aitest
