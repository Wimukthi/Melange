// src/app/screenshot_code.cpp - the program editor as --screenshot --code shows it: a real App without a window opens it
// on the chip and does the steps, as keys and the mouse would.
#include "app_internal.h"
#include "render_internal.h"
#include "screenshot_component.h"

#include <cstdio>
#include <fstream>
#include <sstream>

namespace ohm {

namespace {

struct NoHost final : Host {
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc&, const std::string&) override {}
    void hideEdit() override {}
};

}  // namespace

int showCode(const Schematic& circuit, const std::string& id, const std::vector<std::string>& steps, double seconds, int mouseX, int mouseY, int w, int h, double scale, const std::wstring& path) {
    NoHost host;
    App a(host);
    a.resize(1600, 1000);
    FrameDesk::load(a, circuit);
    FrameDesk::follow(a);
    int part = -1;
    for (size_t k = 0; k < circuit.parts.size(); ++k)
        if (circuit.parts[k].comp.id == id) part = static_cast<int>(k);
    if (part < 0 || !CodeDesk::open(a, part)) {
        std::fprintf(stderr, "Melange: %s is not a microcontroller of this circuit\n", id.c_str());
        return 1;
    }
    CodeDesk::resize(a, static_cast<float>(w), static_cast<float>(h));
    CodeEditor& e = a.ui.code;
    for (const std::string& step : steps) {
        const size_t colon = step.find(':');
        const std::string what = step.substr(0, colon), rest = colon == std::string::npos ? "" : step.substr(colon + 1);
        if (what == "go") {
            int line = 1, column = 1;
            (void)sscanf_s(rest.c_str(), "%d:%d", &line, &column);
            e.text.go({ line - 1, column - 1 }, false);
            CodeDesk::show(e);
        } else if (what == "type") {
            for (const char c : rest) CodeDesk::character(a, static_cast<unsigned char>(c));
        } else if (what == "key") {
            CodeDesk::key(a, rest == "tab" ? App::kTab : rest == "down" ? App::kDown : rest == "enter" ? App::kEnter : App::kEscape, {}, false);
        } else if (what == "act") {
            CodeDesk::act(a, rest);
        } else if (what == "with") {
            std::ifstream in(fromUtf8(rest));
            std::ostringstream text;
            text << in.rdbuf();
            e.text.setText(text.str());
            e.checked = -1;
        } else {
            std::fprintf(stderr, "Melange: --code-do does not know %s\n", what.c_str());
            return 1;
        }
    }
    for (double t = 0; t < std::max(seconds, 0.4); t += 0.03) a.tick(0.03), CodeDesk::tick(a, 0.03);
    e.says.clear();
    e.blink = 0;
    if (mouseX >= 0) CodeDesk::move(a, static_cast<float>(mouseX), static_cast<float>(mouseY)), e.still = 1;
    StyleCache sc;
    return savePicture(w, h, scale, path, [&](ID2D1RenderTarget& rt) {
        rt.BeginDraw();
        drawCode(rt, sc, e);
        return SUCCEEDED(rt.EndDraw());
    });
}

}  // namespace ohm
