// src/app/screenshot_component.cpp - screenshot_component.h.
#include "screenshot_component.h"

#include "beside.h"
#include "component_geom.h"
#include "own_component.h"
#include "render_internal.h"  // wide()

#include <filesystem>
#include <fstream>
#include <sstream>

namespace ohm {

namespace {

void showService(ComponentForm& f, const std::wstring& what) {
    AiDesk& t = f.ai;
    std::vector<std::string> ignored;
    t.looked = true;
    t.services = readServices(readModelText(std::filesystem::path(wide(besideProgram("lib"))) / L"AI services.txt"), ignored);
    if (what == L"ask") return;
    for (size_t k = 0; k < t.services.size(); ++k)
        if (serviceLocal(t.services[k].url) == (what == L"ask-local") && t.which < 0) t.which = static_cast<int>(k);
    if (t.service() == nullptr) return;
    t.url = t.service()->url;
    f.d.name = "NE5532";
    if (what == L"ask-claude") return;
    Datasheet d;   // as long as the real one
    d.name = "ne5532.pdf";
    d.bytes.assign(1031225, ' ');
    d.pages.assign(23, std::string(1690, ' '));
    t.sheet = std::make_shared<const Datasheet>(std::move(d));
    t.keyKept = what != L"ask-local";
    t.confirm = what == L"ask-send" ? 1 : 0;
    if (what == L"ask-busy") t.run = 1, t.seconds = 24;
    if (what == L"ask-failed") t.error = statusText(401, "", false, true);
}

}  // namespace

void showComponent(UiState& ui, const Editor& ed, const std::wstring& what) {
    ComponentForm& f = ui.component;
    std::ifstream in(std::filesystem::path(what), std::ios::binary);
    if (in) {
        std::ostringstream text;
        text << in.rdbuf();
        f.d.text = tidySpiceText(text.str());
        f.values = false;
        readComponent(f.d);
        recognizeValues(f);
        checkValues(f, nullptr);
    }
    f.open = true;
    f.ask = !in && what.rfind(L"ask", 0) == 0;
    if (f.ask) showService(f, what);
    if (what != L"drawing") return;
    f.values = false;
    drawnSheets(f, ed.whole());
    for (int i = 0; i < static_cast<int>(f.sheets.size()); ++i)
        if (!f.sheets[static_cast<size_t>(i)].name.empty()) useSheet(f, i, ed.whole().title);
    f.drawing = true;
}

}  // namespace ohm
