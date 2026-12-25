// tests/ai_try.cpp - tries a feature of the menu AI as a person would, without a window: with an answer from a file, or with
// the AI set up in an installed Melange.  Not a test and not part of the program.
//   ai_try CIRCUIT STEP STEP ...
//   CIRCUIT  an example's key, a .ohm file, or - for an empty sheet
//   open:KEY        opens a feature's page            type:ai:KEY|what=TEXT   types into a box of the page
//   press:CMD       presses the button with CMD       select:R1               selects a part (before open)
//   answer:FILE     the next questions get this file  live:MELANGE.INI        ... go to the AI set up there
//   ask:TEXT        asks just this, for no feature
//   mouse:X,Y       moves to a place on the sheet     click:X,Y              ... and presses there
//   rest:ID         rests on a part                   bulb:ID                clicks a mark's light bulb
//   pull:X,Y,X,Y    draws a wire from there to there  key:N                  a key (App::kTab ... or a letter's code)
//   find:TEXT       types into the part search         rows                   prints what it found
//   box:TEXT        types into the box that is open   card                   prints the drawing assistant's card
//   run:SECONDS     of the frames a person waits      size:WxH                the window
//   page            prints the page                   sent                    prints the last question
//   save:FILE       the circuit as a file             png:FILE                a picture of the window
// A question to a real AI costs money: each build folder may ask kMost of them (ai_try.count beside the program).
#include "ai_person.h"
#include "../src/app/render_internal.h"
#include "../src/app/screenshot_component.h"
#include "../src/app/settings.h"
#include "../src/app/window.h"
#include <cstdio>
#include <filesystem>
using namespace aitest;

std::string ohm::toUtf8(const std::wstring& s) { return narrow(s); }   // window.cpp's

namespace {
constexpr int kMost = 25;
std::filesystem::path gCount;

struct Tool : Fake {
    bool live = false; std::string canned; std::vector<AiNews> news;
    int askAi(const AiAsk& q) override {
        const int run = Fake::askAi(q);
        AiNews n;
        if (live) {
            int used = 0;
            std::ifstream(gCount) >> used;
            if (used >= kMost) {
                n.error = "ai_try has asked its " + std::to_string(kMost) + " questions";
            } else {
                std::ofstream(gCount) << used + 1;
                n = askAiHere(q);
                std::printf("--- asked (%d of %d), %.1f s, %g tokens in, %g out\n%s\n---\n", used + 1, kMost, n.seconds, n.tokensIn, n.tokensOut, n.error.empty() ? n.text.c_str() : n.error.c_str());
            }
        } else {
            n.text = canned;
        }
        n.run = run;
        n.done = true;
        news.push_back(n);
        return run;
    }
};

void settle(App& a, Tool& h) {   // the answers, what they start, and what that asks
    for (int k = 0; k < 20; ++k) {
        while (!h.news.empty()) {
            const AiNews n = h.news.front();
            h.news.erase(h.news.begin());
            FrameDesk::aiNews(a, n);
        }
        a.waitForJobs();
        a.tick(0.03);
        if (h.news.empty() && k > 2) break;
    }
}

bool pointer(App& a, const std::string& step, const std::string& what) {
    double p[4] = {};
    const int n = sscanf_s(what.c_str(), "%lf,%lf,%lf,%lf", &p[0], &p[1], &p[2], &p[3]);
    float x = a.ui.sx(p[0]), y = a.ui.sy(p[1]);
    if (step == "rest" || step == "bulb") {
        const Part* part = nullptr;
        for (const Part& q : a.ed.doc().parts) if (q.comp.id == what) part = &q;
        if (part == nullptr) return false;
        const Rc r = assistBulb(a.ui, *part);
        x = step == "bulb" ? (r.x0 + r.x1) / 2 : a.ui.sx(part->pos.x), y = step == "bulb" ? (r.y0 + r.y1) / 2 : a.ui.sy(part->pos.y);
    } else if (n != (step == "pull" ? 4 : 2)) {
        return false;
    }
    if (step == "pull") a.key('W', {}, false);
    a.mouseMove(x, y, {});
    if (step == "rest") for (int k = 0; k < 40; ++k) a.tick(0.03);
    if (step == "mouse" || step == "rest") return true;
    a.mouseDown(MouseButton::Left, x, y, {});
    if (step == "pull") {
        const float x1 = a.ui.sx(p[2]), y1 = a.ui.sy(p[3]);
        a.mouseMove((x + x1) / 2, (y + y1) / 2, {});
        a.mouseMove(x1, y1, {});
        x = x1, y = y1;
    }
    a.mouseUp(MouseButton::Left, x, y, {});
    return true;
}
}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) return 2;
    (void)CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    gCount = std::filesystem::path(argv[0]).replace_filename("ai_try.count");
    Tool h;
    App a(h);
    a.ui.prefs.aiProvider = "DeepSeek"; a.ui.prefs.aiModel = "deepseek-flash";
    a.resize(1600, 1000);
    std::vector<std::string> arg;
    for (int k = 1; k < argc; ++k) { const std::u8string u = std::filesystem::path(argv[k]).u8string(); arg.emplace_back(u.begin(), u.end()); }
    if (arg[0] == "-") a.newFile();
    else if (arg[0].size() > 4 && arg[0].substr(arg[0].size() - 4) == ".ohm") { if (!a.load(arg[0])) return std::printf("%s\n", a.ui.message.c_str()), 1; }
    else a.openExample(arg[0]);
    for (int k = 0; k < 60; ++k) a.tick(0.03);
    for (size_t k = 1; k < arg.size(); ++k) {
        const size_t colon = arg[k].find(':');
        const std::string step = arg[k].substr(0, colon), what = colon == std::string::npos ? "" : arg[k].substr(colon + 1);
        if (step == "live") {
            h.live = true;
            Settings s;
            std::istringstream in(fileText(what));
            for (std::string line; std::getline(in, line);) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.rfind("ai", 0) == 0) (void)setSettingLine(s, std::u8string(line.begin(), line.end()));   // no key is in it: Windows has that
            }
            a.ui.prefs.aiProvider = s.aiProvider; a.ui.prefs.aiAddress = s.aiAddress; a.ui.prefs.aiModel = s.aiModel;
        } else if (step == "answer") { h.live = false; h.canned = fileText(what); if (h.canned.empty()) return std::printf("no file %s\n", what.c_str()), 1; }
        else if (step == "select") { for (size_t n = 0; n < a.ed.doc().parts.size(); ++n) if (a.ed.doc().parts[n].comp.id == what) a.ed.selectPart(static_cast<int>(n)); }
        else if (step == "open") FrameDesk::run(a, "ai:open|" + what, 0, 0);
        else if (step == "press") FrameDesk::run(a, what, 0, 0);
        else if (step == "mouse" || step == "click" || step == "pull" || step == "rest" || step == "bulb") {
            if (!pointer(a, step, what)) return std::printf("no place %s\n", what.c_str()), 1;
        } else if (step == "key") (void)a.key(std::atoi(what.c_str()), {}, false);
        else if (step == "box") FrameDesk::assistTyping(a, what);
        else if (step == "find") {
            a.key('F', { true, false, false }, false);
            for (const char c : what) a.character(static_cast<unsigned char>(c));
        } else if (step == "rows") {
            for (const FinderRow& r : a.ui.finder.rows) std::printf("%s | %s\n", r.label.c_str(), r.detail.c_str());
        } else if (step == "card") {
            const AssistGeom g = a.ui.assist.card.open() ? assistGeom(a.ui, a.ed) : assistHover(a.ui, a.ed);
            std::printf("== %s\n", g.title.c_str());
            for (const AssistGeom::Line& l : g.lines) std::printf("%s\n", l.text.c_str());
            for (const auto& [r, w] : g.rows) std::printf("[%s] %s (%s)\n", w.cmd.c_str(), w.label.c_str(), w.note.c_str());
        }
        else if (step == "ask") (void)aiStart(a, "ask", { what });
        else if (step == "type") {
            const size_t eq = what.find('=');
            FrameDesk::run(a, "page:edit|" + what.substr(0, eq), 0, 0);
            if (!h.editing) return std::printf("no box %s on the page\n", what.c_str()), 1;
            a.editDone(what.substr(eq + 1), true);
        } else if (step == "run") for (double t = 0; t < std::atof(what.c_str()); t += 0.03) a.tick(0.03);
        else if (step == "size") { int w = 0, y = 0; if (sscanf_s(what.c_str(), "%dx%d", &w, &y) == 2) a.resize(static_cast<float>(w), static_cast<float>(y)); }
        else if (step == "page") for (const PageItem& it : pageOf(a.ui, a.ed, a.eng, { 0, 0, 300, 20000 }, true).items) std::printf("%s%s%s\n", it.cmd.empty() ? "" : ("[" + it.cmd + "] ").c_str(), it.text.c_str(), it.note.empty() ? "" : (" (" + it.note + ")").c_str());
        else if (step == "sent") std::printf("%s\n", h.asked.empty() ? "nothing" : h.asked.back().rest.c_str());
        else if (step == "save") std::ofstream(std::filesystem::path(std::u8string(what.begin(), what.end())), std::ios::binary) << saveSchematic(a.ed.whole());
        else if (step == "png") { if (savePng(a.ui, a.layout(), a.ed, a.eng, a.runs, static_cast<int>(a.ui.w), static_cast<int>(a.ui.h), 1.0, std::filesystem::path(std::u8string(what.begin(), what.end())).wstring()) != 0) return 1; }
        else return std::printf("unknown step %s\n", arg[k].c_str()), 2;
        settle(a, h);
        if (a.ui.messageIsError) std::printf("message: %s\n", a.ui.message.c_str());
    }
    return 0;
}
